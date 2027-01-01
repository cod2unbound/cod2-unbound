"""Campaign window controller. Only typed choices cross the process boundary."""
import re
import stat
import zipfile

import progress
import sweep


def labels(build, menus, stages):
    choices, skills = progress.actions(build, menus, stages)
    main = progress.menu(build, menus, 'ui/main.menu')
    chapters = progress.menu(build, menus, 'ui/mission_select/mission_select.menu')['mission_select']
    buttons = {key: label for key, label, _ in main['main_text']}
    if not any(key == 'backtogame' and '"close" "main"' in action.lower()
               for key, _, action in main['main_text']):
        raise ValueError('Missing Back to Game action.')
    fields = [buttons[k] for k in ('resume', 'newgame', 'campaign', 'credit', 'quit', 'backtogame', 'restart')]
    for key in ('yes', 'no'):
        fields.append(next(label for name, label, _ in main['restart_popmenu'] if name == key))
    fields += [skills[i] for i in range(4)]
    for page in range(1, 11):
        title = next((label for _, label, action in chapters
                      if label and f'"open" "mission_select_{page:02}"' in action.lower()), None)
        fields.append(title)
    if any(not label or not re.fullmatch('@[A-Za-z0-9_]{1,95}', label)
           for label in [*fields, *choices.values()]):
        raise ValueError('Invalid campaign menu label.')
    return fields, choices


def artwork(members, menus):
    """Use only the stock material names referenced by the chapter definitions."""
    definitions = menus.get('ui/mission_select/missiondefs.menu')
    if not definitions:
        return {}
    text = sweep.read_member(definitions, sweep.MIB).decode('latin1')
    pairs = re.findall(r'(?m)^[ \t]*#define[ \t]+(MISSION_\d\d_(?:BACKGROUND_(?:TOP|BOTTOM)|(?:LEVEL_\d\d_)?IMAGE))'
                       r'[ \t]+"?([A-Za-z0-9_]{1,63})"?(?=\s|$)', text)
    return {key: value.lower() for key, value in pairs if 'materials/'+value.lower() in members}


def menu_words(game):
    """Use only the installed menu strings. Localized text is display data."""
    archives = sorted((game/'main').glob('localized_english_iw[0-9][0-9].iwd'))
    words = {}
    for path in archives:
        with zipfile.ZipFile(path) as archive:
            for info in archive.infolist():
                if info.filename.lower().replace('\\', '/') != 'localizedstrings/menu.str':
                    continue
                if info.file_size > 4*sweep.MIB:
                    raise ValueError('The menu language file is too large.')
                data = archive.read(info).decode('cp1252', 'replace')
                for key, text in re.findall(r'(?im)^\s*REFERENCE\s+(\w+)\s+LANG_ENGLISH[ \t]+"([^\r\n]+)"', data):
                    words['@MENU_'+key] = ' '.join(text.split())[:128]
    return words


class CheckpointChanged(ValueError):
    """The launcher confirmed an earlier revision of this checkpoint."""


class Campaign:
    def __init__(self, build, home, stock):
        self.build, self.home = build, home
        self.members, menus, self.maps, self.stages, self.identity = stock
        self.fields, self.choices = labels(build, menus, self.stages)
        self.prompts = progress.replies(build, menus)
        self.art = artwork(self.members, menus)
        self.home.mkdir(parents=True, exist_ok=True)
        self.scripts = None
        self.credits = False
        self.loading = None

    def profile(self, *args, **kwargs):
        return progress.profile(self.build, self.home, self.stages, self.identity, *args, **kwargs)

    def level_index(self, name):
        # Prefer a direct level choice. Most first levels use a film button.
        for i, stage in enumerate(self.stages):
            if stage.name == name and stage.level:
                button = self.stages[i-1].name if stage.level == 1 and name not in self.choices else name
                return list(self.choices).index(button)
        return -1

    def launcher_status(self, words):
        """Describe progress in installed button order without changing Continue."""
        status = self.profile('menu')
        if status[0].startswith('unreadable '):
            return dict(version=1, state=status[0].split()[1])
        _, name, skill, finished, tick = status[0].split()
        ranks = {stage: (opened == '1', int(rank))
                 for _, stage, opened, rank in (row.split() for row in status[1:])}
        titles = list(self.choices.values())
        missions = [None]*len(titles)
        for stage in self.stages:
            if not stage.level:
                continue
            index = self.level_index(stage.name)
            unlocked, rank = ranks[stage.name]
            chapter = self.fields[13 + stage.page-1]
            missions[index] = dict(title=words.get(titles[index]) or f'Mission {index+1}',
                                   chapter=words.get(chapter) or f'Chapter {stage.page}',
                                   unlocked=unlocked, rank=rank)
        if len(missions) != 27 or None in missions:
            raise ValueError('The campaign mission list is incomplete.')
        saved, resume, revision = 0, None, None
        if name != '-' and finished == '0':
            # Keep the display time separate. A second save can land in the
            # same second while the replacement warning is on screen.
            stamp = (self.home/'campaign-local/current.sp').stat().st_mtime_ns
            saved = stamp // 1_000_000_000
            if int(tick) > 0:
                revision = stamp
            if name in self.choices:
                resume = list(self.choices).index(name)
            else:
                resume = self.level_index(name)
                if resume < 0:  # Final presentation or credits.
                    resume = len(missions)
        return dict(version=1, state='ready', resume=resume, skill=int(skill), saved=saved,
                    checkpoint=revision is not None, revision=revision, missions=missions)

    def launcher_choice(self, action, skill, index, replace=None):
        """Pass only recognized actions to the same worker as the game menu."""
        if action == 'continue' and skill is None and index is None:
            return self.choose('continue')
        if skill in range(4):
            status = self.launcher_status({})
            if replace != status.get('revision'):
                raise CheckpointChanged('The checkpoint changed. Check your campaign before starting over.')
            if action == 'new' and index is None:
                return self.choose(f'new {skill}')
            if action == 'select' and index in range(len(self.choices)):
                return self.choose(f'select {index} {skill}')
        raise ValueError('Invalid campaign choice.')

    def slot(self, number):
        if number not in range(1, 5):
            raise ValueError('Unknown campaign save.')
        folder = self.home/f'slot-{number}'
        folder.mkdir(mode=0o700, exist_ok=True)
        if not stat.S_ISDIR(folder.lstat().st_mode):
            raise ValueError('Choose a private save folder.')
        status = progress.profile(self.build, folder, self.stages, self.identity)
        _, name, skill, finished, tick = status[0].split()
        if name == '-':
            return None
        index = self.level_index(name)
        if index < 0 or int(finished) or not int(tick):
            raise ValueError('No playable checkpoint in this save.')
        stamp = int((folder/'campaign-local/current.sp').stat().st_mtime)
        return folder, name, skill, f'saved {index} {skill} {stamp}'

    def selected_profile(self):
        if self.loading:
            return progress.profile(self.build, self.loading, self.stages, self.identity, 'continue')
        return self.profile()

    def manifest(self, slots=False):
        status = self.selected_profile() if self.loading else self.profile('menu')
        if status[0].startswith('unreadable '):
            status = status[1:]
        _, name, skill, finished, _ = status[0].split()
        unlocked = {line.split()[1] for line in status[1:] if line.split()[2] == '1'}
        rows = [f'{int(name != "-" and finished == "0")} {skill} {len(self.choices)}']
        rows += [label[1:] for label in self.fields]
        for page in range(1, 11):
            rows.append(' '.join(self.art.get(f'MISSION_{page:02}_{k}', '-') for k in
                                 ('BACKGROUND_TOP', 'BACKGROUND_BOTTOM', 'IMAGE')))
        for target, label in self.choices.items():
            stage = next(s for s in self.stages if s.name == target)
            key = f'MISSION_{stage.page:02}_LEVEL_{max(1, stage.level):02}_IMAGE'
            preview = self.art.get(key, self.art.get(f'MISSION_{stage.page:02}_IMAGE', '-'))
            rows.append(f'{stage.page} {int(target in unlocked)} {label[1:]} {preview}')
        if slots:
            rows.append(f'slots {self.level_index(name)} {int(status[0].split()[-1])}')
            for number in range(1, 5):
                try:
                    entry = self.slot(number)
                    rows.append(entry[3] if entry else 'empty')
                except (OSError, ValueError):
                    rows.append('damaged')
        return ('\n'.join(rows)+'\n').encode('ascii')

    def choose(self, selection):
        self.loading = None
        self.credits = selection == 'credits'
        if match := re.fullmatch(r'load ([1-4])', selection):
            entry = self.slot(int(match[1]))
            if not entry:
                raise ValueError('This save is empty.')
            self.profile('prepare_load')
            self.loading, name, skill, _ = entry
            return name, skill
        if self.credits:
            return 'credits', '1'
        if selection == 'continue':
            pass
        elif selection == 'restart':
            self.profile('restart_level')
        elif match := re.fullmatch(r'difficulty ([0-3])', selection):
            # Select the actual stage, not its chapter's introductory film.
            # The progress worker keeps earned ranks and drops the old inputs.
            current = self.profile('continue')[0].split()[1]
            if not any(stage.name == current and stage.level for stage in self.stages):
                raise ValueError('Choose a difficulty during a mission.')
            self.profile('select', current, int(match[1]))
        elif match := re.fullmatch(r'new ([0-3])', selection):
            self.profile('new', skill=int(match[1]))
        elif match := re.fullmatch(r'select ([0-9]{1,2}) ([0-3])', selection):
            index = int(match[1])
            if index >= len(self.choices):
                raise ValueError('Unknown mission.')
            self.profile('select', list(self.choices)[index], int(match[2]))
        else:
            raise ValueError('Unknown campaign choice.')
        _, name, skill, _, _ = self.profile('continue')[0].split()
        return name, skill

    def payload(self, name):
        if self.scripts is None:
            self.scripts = sweep.load_scripts(self.members, combat=True)
        bsp = sweep.read_member(self.maps[name], 192*sweep.MIB)
        prefix = b''
        if not name.startswith(('movie_', 'slideshow_')):
            prefix = self.identity
            if not self.credits:
                status = self.selected_profile()
                if status[0].split()[1] != name:
                    raise ValueError('The selected mission changed.')
                prefix += progress.settings(self.stages, status, self.prompts)
        return prefix + sweep.entity_input(bsp) + self.scripts

    def advance(self, name, target, skill):
        if self.credits:
            return None
        self.profile('complete', name, skill=int(skill), target=target)
        if name == 'credits':
            return None
        return self.choose('continue')


def check_profile(campaign, launch):
    """Observe the actual briefing handoff and a fresh, saved and restored level."""
    intro, skill = campaign.choose('new 1')
    text = launch(intro, skill)
    end = re.search(r'^Briefing ended at tick \d+, \d+ rendered, next ([a-z0-9_]+)\s*$', text, re.M)
    if not end:
        raise ValueError('The opening briefing did not finish.')
    stage, skill = campaign.advance(intro, end[1], skill)
    if stage != 'moscow':
        raise ValueError('Expected Moscow after the opening briefing.')
    opening = launch(stage, skill)
    if 'Campaign pause and resume checked at tick 0' not in opening:
        raise ValueError('Pause did not return to the opening frame.')
    if not re.search(r'^Subtitle tick \d+ until \d+ localized 1$', opening, re.M):
        raise ValueError('No localized dialogue caption during Moscow training.')
    tick = int(campaign.profile()[0].split()[-1])
    if not tick:
        raise ValueError('The Moscow route did not save a checkpoint.')
    text = launch(*campaign.choose('continue'))
    if (f'Checkpoint tick {tick} verified' not in text or
            f'Campaign pause and resume checked at tick {tick}' not in text):
        raise ValueError('Continue did not return to the saved frame.')
    save = campaign.home/'campaign-local/current.sp'
    entry = campaign.slot(1)
    if not entry or entry[1:3] != (stage, skill):
        raise ValueError('Pause did not save the selected checkpoint.')
    checkpoint = (entry[0]/'campaign-local/current.sp').read_bytes()
    if checkpoint != save.read_bytes():
        raise ValueError('The slot did not keep the published checkpoint.')
    if campaign.choose('difficulty 2') != (stage, '2') or int(campaign.profile()[0].split()[-1]):
        raise ValueError('The difficulty change did not restart the mission.')
    text = launch(*campaign.choose('load 1'))
    if (f'Checkpoint tick {tick} verified' not in text or
            'Campaign saved controls checked' not in text or save.read_bytes() != checkpoint):
        raise ValueError('The slot did not restore the campaign with the new controls.')
    print(f'PASS saved checkpoint {tick}, changed difficulty, restored slot and controls')
    before = save.read_bytes()
    text = launch(*campaign.choose('credits'))
    if 'Drive end 150' not in text or save.read_bytes() != before:
        raise ValueError('Credits did not run independently of the campaign.')
    if campaign.choose('restart') != (stage, skill) or int(campaign.profile()[0].split()[-1]):
        raise ValueError('Restart did not return to the beginning of the selected level.')
    print(f'PASS campaign profile, pause, continue at tick {tick}, credits and restart')
