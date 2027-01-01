"""Headless campaign menu and profile driver for a private local game folder."""
from __future__ import annotations

import argparse
from dataclasses import dataclass
import hashlib
import os
from pathlib import Path
import re
import struct
import subprocess
import sys
import zipfile

import sweep

CHAPTER = re.compile(rb'\bcreateMission\s*\(\s*(\d+)\s*,\s*"([a-z0-9_-]+)"', re.I)
LEVEL = re.compile(rb'\baddLevel\s*\(\s*"([a-z0-9_-]+)"', re.I)
REQUIRES = re.compile(rb'\baddPreReq\s*\(\s*(\d+)\s*\)', re.I)
INCLUDES = re.compile(rb'(?mi)^\s*#include\s+"([a-zA-Z0-9_./-]+)"')
SKILLS = ('easy', 'medium', 'hard', 'fu')


@dataclass(frozen=True)
class Stage:
    name: str
    chapter: int
    level: int
    requires: int
    page: int


def order(script, maps):
    """Read only declarations, never evaluate a script or its command text."""
    script = re.sub(rb'//[^\n]*|/\*.*?\*/', b'', script, flags=re.S)
    groups = list(CHAPTER.finditer(script))
    if len(groups) != 10 or sorted(int(g[1]) for g in groups) != list(range(10)):
        raise ValueError('Unrecognized campaign chapters.')
    stages = []
    for i, group in enumerate(groups):
        block = script[group.end():groups[i+1].start() if i+1 < len(groups) else len(script)]
        prereqs = {int(n) for n in REQUIRES.findall(block)}
        if any(j >= i for j in prereqs):
            raise ValueError('Invalid chapter prerequisite.')
        mask = sum(1 << j for j in prereqs)
        names = [group[2], *LEVEL.findall(block)]
        if len(names) < 2:
            raise ValueError('Empty campaign chapter.')
        for level, name in enumerate(names):
            stages.append(Stage(name.decode().lower(), i, level, mask, int(group[1])+1))
    stages.extend([Stage('movie_victory', 10, 0, 0, 0), Stage('credits', 10, 0, 0, 0)])
    if len(stages) != 39 or {s.name for s in stages} != set(maps) or len(maps) != 39:
        raise ValueError('Campaign order does not match the installed maps.')
    return stages


def stock(game):
    archives = sweep.require_archives(game/'main')
    members = sweep.catalogue(archives)
    maps = {m[1]: item for path, item in members.items() if (m := sweep.MAP.fullmatch(path))}
    identity = hashlib.sha256()
    menus = {}
    for path in sorted(archives):
        if not re.fullmatch(r'iw_\d\d\.iwd', path.name.lower()):
            continue
        identity.update(path.name.lower().encode('ascii'))
        with zipfile.ZipFile(path) as archive:
            for info in archive.infolist():
                key = info.filename.lower().replace('\\', '/')
                identity.update(key.encode('utf8') + b'\0' + struct.pack('<IQ', info.CRC, info.file_size))
                if key.startswith('materials/'):
                    members[key] = path, info
                if key.startswith('ui/') and key.endswith(('.menu', '.h')):
                    menus[key] = path, info
    script = sweep.read_member(members['maps/_endmission.gsc'], sweep.MIB)
    return members, menus, maps, order(script, maps), identity.digest()


def menu(build, files, name):
    """Give the engine its original file names, includes, macros and actions."""
    entries = {}
    def add(key):
        if key in entries or key not in files:
            return
        if len(entries) >= 8:
            raise ValueError('Too many campaign menu includes.')
        entries[key] = sweep.read_member(files[key], sweep.MIB)
        for child in INCLUDES.findall(entries[key]):
            add(child.decode().lower())
    add(name)
    if not entries:
        raise ValueError('Campaign menu is missing.')
    data = b''.join(f'{key} {len(text)}\n'.encode() + text for key, text in entries.items())
    result = subprocess.run([build/'campaign_menu'], input=data+b'end\n', capture_output=True, timeout=15)
    if result.returncode:
        raise ValueError(f'{name} could not be loaded ({result.returncode}): {result.stderr[:400]!r}')
    records = {}
    for line in result.stdout.decode('latin1').splitlines():
        fields = line.split('\t')
        if fields[0] == 'menu' and len(fields) == 3:
            items = records[fields[1].lower()] = []
        elif fields[0] == 'item' and len(fields) == 4:
            items.append(tuple(fields[1:]))
    return records


def profile(build, home, stages, identity, action='status', name='-', skill=None, target='-'):
    if skill is None:
        skill = '-' if action == 'complete' else 1
    table = ''.join(f'{s.name} {s.chapter} {s.level} {s.requires}\n' for s in stages)
    result = subprocess.run([build/'campaign_progress', action, name, str(skill), target],
                            env=dict(os.environ, COD2_CAMPAIGN_HOME=str(home.resolve())),
                            input=table.encode('ascii')+identity, capture_output=True, timeout=10)
    if result.returncode:
        raise ValueError(result.stderr.decode('ascii', 'replace').strip() or 'Invalid campaign profile.')
    return result.stdout.decode('ascii').splitlines()


@dataclass(frozen=True)
class Reply:
    label: str
    response: str
    toggle_pitch: bool
    skill: int | None


def replies(build, files):
    """Read script replies as data. No menu action is sent to a console."""
    result = {}
    for name in ('invert_axis1', 'invert_axis2', 'moscow_skill', 'moscow_difficulty'):
        items = menu(build, files, 'ui/scriptmenus/'+name+'.menu')[name]
        buttons = result[name] = {}
        for _, label, action in items:
            text = action.lower()
            answers = re.findall(r'"scriptmenuresponse" "([a-z_]+)"', text)
            if not answers:
                continue
            if len(answers) != 1 or f'"close" "{name}"' not in text:
                raise ValueError('Unrecognized training menu response.')
            toggle = '"execnow" "toggle ui_mousepitch"' in text
            difficulty = re.findall(r'"exec" "difficulty(easy|medium|hard|fu)"', text)
            response = answers[0]
            skill = None
            if name == 'moscow_difficulty':
                if len(difficulty) != 1 or response != 'choose_skill' or toggle:
                    raise ValueError('Unrecognized training difficulty.')
                skill = SKILLS.index(difficulty[0])
                key = str(skill)
            else:
                key = label.removeprefix('@MENU_').lower()
                allowed = ('accept_normal', 'try_invert') if name.startswith('invert_') else ('yes', 'no')
                if (key not in ('yes', 'no') or response not in allowed or
                        toggle != (response == 'try_invert') or difficulty):
                    raise ValueError('Unrecognized training choice.')
            if key in buttons:
                raise ValueError('Duplicate training choice.')
            buttons[key] = Reply(label, response, toggle, skill)
        if len(buttons) != (4 if name == 'moscow_difficulty' else 2):
            raise ValueError('Incomplete training menu.')
    return result


def actions(build, files, stages):
    """Interpret only campaign choices produced by the engine's menu parser."""
    main = menu(build, files, 'ui/main.menu')
    victory = menu(build, files, 'ui/victoryscreen.menu')
    difficulty = menu(build, files, 'ui/difficulty.menu')
    listing = menu(build, files, 'ui/mission_select/mission_select.menu')
    def require(items, item, command):
        if not any(key == item and command in action.lower() for key, _, action in items):
            raise ValueError(f'Unsupported campaign action for {item}.')
    require(main['main_text'], 'newgame', f'map {stages[0].name}"')
    require(main['main_text'], 'campaign', '"open" "mission_select"')
    require(main['main_text'], 'resume', '"open" "resume_popmenu"')
    require(main['main_text'], 'restart', '"open" "restart_popmenu"')
    require(main['main_text'], 'credit', '"exec" "map credits"')
    require(main['resume_popmenu'], 'yes', '"exec" "loadgame_continue"')
    require(main['restart_popmenu'], 'yes', '"exec" "fast_restart"')
    warning = difficulty['popmenu_ingame_difficulty_warning']
    require(warning, 'yes', 'fast_restart"')
    require(warning, 'yes', '"open" "popmenu_difficulty"')
    require(warning, 'no', '"close" "popmenu_ingame_difficulty_warning"')
    for item in ('continue', 'next_mission'):
        require(victory['victoryscreen'], item, '"nextlevel"')
    skills = {}
    for _, label, command in difficulty['popmenu_difficulty']:
        match = re.search(r'"exec" "difficulty(easy|medium|hard|fu)"', command.lower())
        if match and '"exec" "vstr ui_selected_map"' in command.lower():
            skills[SKILLS.index(match[1])] = label
    if len(skills) != 4:
        raise ValueError('Missing difficulty choice.')
    choices = {}
    for page in range(1, 11):
        name = f'mission_select_{page:02}'
        if not any(f'"open" "{name}"' in cmd.lower() for _, _, cmd in listing['mission_select']):
            raise ValueError('Missing chapter link.')
        section = menu(build, files, 'ui/mission_select/'+name+'.menu')
        for button, label, cmd in section[name]:
            match = re.search(r'"setdvar" "ui_selected_map" "map ([a-z0-9_-]+)"', cmd.lower())
            if not match or '"open" "popmenu_difficulty"' not in cmd.lower():
                continue
            target = match[1]
            stage = next((s for s in stages if s.name == target and s.page == page), None)
            if not stage or button != f'button{max(1, stage.level):02}' or target in choices:
                raise ValueError('Mission menu and campaign order disagree.')
            choices[target] = label
    if len(choices) != sum(bool(s.level) for s in stages):
        raise ValueError('Incomplete mission menu.')
    return choices, skills


def prompt_codes(prompts):
    """Only these ten choices may cross into the simulation worker."""
    codes = {'try_invert': 1, 'accept_normal': 2, 'yes': 3, 'no': 4}
    pairs = [codes[prompts[name][key].response]
             for name in ('invert_axis1', 'invert_axis2', 'moscow_skill') for key in ('yes', 'no')]
    skills = [5 + prompts['moscow_difficulty'][str(n)].skill for n in range(4)]
    return bytes(pairs + skills)


def settings(stages, status, prompts=None):
    """Build the mission-local settings in the menu's page order."""
    scores = {n: (int(a), int(b)) for _, n, a, b in (line.split() for line in status[1:])}
    levels = bytearray(b'0'*50)
    chapters = bytearray(10)
    for page in range(1, 11):
        playable = [s for s in stages if s.page == page and s.level]
        best = min(scores[s.name][1] for s in playable)
        for stage in playable:
            unlocked, rank = scores[stage.name]
            levels[5*(page-1)+stage.level-1] += rank
            if unlocked:
                chapters[page-1] = stage.level
        if best:
            chapters[page-1] = best+9
    return bytes(chapters + levels) + (prompt_codes(prompts) if prompts else bytes(10))


def play(build, home, stock_data, action, selected, skill, route, checkpoint):
    members, files, maps, stages, identity = stock_data
    if action == 'prompts':
        for prompt, buttons in replies(build, files).items():
            for key, reply in buttons.items():
                print(prompt, key, reply.label, reply.response, int(reply.toggle_pitch))
        return
    choices, skills = actions(build, files, stages)
    def update(*args, **kwargs):
        return profile(build, home, stages, identity, *args, **kwargs)
    if action == 'select' and selected not in choices:
        raise ValueError('Choose a mission from the list.')
    if action in ('new', 'select'):
        update(action, selected or '-', skill)
    request = {'status': 'status', 'credits': 'status', 'restart': 'restart', 'recover': 'recover'}
    status = update(request.get(action, 'continue'))
    _, name, _, _, _ = status[0].split()
    if action == 'status':
        print(status[0])
        for number in sorted(skills):
            print('difficulty', number, skills[number])
        for target, label in choices.items():
            row = next(line for line in status if line.startswith(f'stage {target} '))
            print(row, label)
        return
    if action == 'credits':
        name = 'credits'
    data = sweep.read_member(maps[name], 192*sweep.MIB)
    payload = sweep.entity_input(data)+sweep.load_scripts(members)
    # Watching the credits from the main menu never overwrites Continue.
    mode = 'run' if action == 'credits' else 'profile'
    if action == 'recover':
        mode = 'recover'
    if mode != 'run':
        payload = settings(stages, status, replies(build, files))+payload
    import save_sweep  # Only the standalone headless probe needs this fixture.
    result = save_sweep.worker(build, home, name, payload, mode, route,
                               checkpoint, skill, data, identity)
    if result.returncode:
        reason = result.stderr.decode('ascii', 'replace').strip().split('\n')[-1]
        raise ValueError(reason if reason and len(reason) <= 120 else 'Could not load this mission.')
    output = save_sweep.lines(result)
    for line in output:
        if line.startswith(('restored ', 'saved ', 'frame ', 'stopped ', 'outcome ', 'prompt ')):
            print(line)
    if action == 'recover':
        print('Previous checkpoint restored.')
    outcomes = [line.split() for line in output if line.startswith('outcome ')]
    if outcomes and action != 'credits':
        _, event, target = outcomes[-1]
        if event == 'failure':
            print('Mission failed. Restart from the last checkpoint.')
        elif event == 'success':
            current = next(int(s.split()[1]) for s in output if s.startswith('difficulty '))
            print(update('complete', name, skill=current, target=target)[0])
        elif event == 'transition' and name.startswith(('movie_', 'slideshow_')):
            index = next(i for i, stage in enumerate(stages) if stage.name == name)
            if target != stages[index+1].name and not (name == 'movie_victory' and target == '-'):
                raise ValueError('The briefing requested a different mission.')
            print(update('complete', name)[0])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('build', type=Path)
    parser.add_argument('game', type=Path)
    parser.add_argument('home', type=Path, help='Private campaign test home')
    parser.add_argument('action', choices=['status', 'prompts', 'new', 'select', 'continue', 'restart', 'credits', 'recover'])
    parser.add_argument('--mission')
    parser.add_argument('--skill', type=int, choices=range(4), default=1)
    parser.add_argument('--route', default='')
    parser.add_argument('--checkpoint', type=int, default=0, help='Absolute tick, or zero for script requests')
    args = parser.parse_args()
    if not re.fullmatch('[.wasdjlcpxekyn1234|]{0,72000}', args.route) or not 0 <= args.checkpoint <= 72000:
        parser.error('Invalid route or checkpoint time.')
    if args.action == 'recover' and (args.route or args.checkpoint):
        parser.error('Recover the checkpoint before playing.')
    if args.home.is_symlink() or args.home.resolve().is_relative_to(args.game.resolve()):
        parser.error('Choose a separate private folder.')
    args.home.mkdir(parents=True, exist_ok=True)
    try:
        play(args.build, args.home, stock(args.game), args.action, args.mission,
             args.skill, args.route, args.checkpoint)
    except (OSError, KeyError, ValueError, subprocess.TimeoutExpired, zipfile.BadZipFile) as exc:
        print(str(exc), file=sys.stderr)
        return 2
    return 0


if __name__ == '__main__':
    sys.exit(main())
