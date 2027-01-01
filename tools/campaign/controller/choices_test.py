"""Walk all unlock states and compare every menu row and setting byte."""
from pathlib import Path
import subprocess
import sys
import tempfile
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import progress
import window
import stages_test


def fixture(main):
    stages_test.fixture(main)

    def definition(name, rows):
        content = 'menuDef { name "' + name + '"\n'
        for key, label, action in rows:
            content += f'itemDef {{ name "{key}" text "@MENU_{label}" action {{ {action} ; }} }}\n'
        return content + '}\n'

    with zipfile.ZipFile(main / 'iw_01.iwd', 'w') as z:
        def menu(path, *blocks):
            z.writestr(f'ui/{path}.menu', '{\n' + ''.join(blocks) + '}\n')

        menu('main', definition('main_text', [
            ('resume', 'RESUME', 'open resume_popmenu'), ('newgame', 'NEW', 'exec "map movie_0"'),
            ('campaign', 'PLAY', 'open mission_select'), ('credit', 'CREDITS', 'exec "map credits"'),
            ('quit', 'QUIT', 'close main'), ('backtogame', 'BACK', 'close main'),
            ('restart', 'RESTART', 'open restart_popmenu')]),
            definition('resume_popmenu', [('yes', 'YES', 'exec loadgame_continue')]),
            definition('restart_popmenu', [('yes', 'YES', 'exec fast_restart'), ('no', 'NO', 'close main')]))
        menu('victoryscreen', definition('victoryscreen', [(k, k, 'nextlevel') for k in ('continue', 'next_mission')]))
        menu('difficulty', definition('popmenu_ingame_difficulty_warning', [
            ('yes', 'YES', 'exec fast_restart ; open popmenu_difficulty'),
            ('no', 'NO', 'close popmenu_ingame_difficulty_warning')]),
            definition('popmenu_difficulty', [(k, k, f'exec difficulty{k} ; exec "vstr ui_selected_map"')
                                               for k in progress.SKILLS]))
        menu('mission_select/mission_select', definition('mission_select', [
            (f'page{i}', f'CHAPTER_{i}', f'open mission_select_{i:02}') for i in range(1, 11)]))
        for page in range(1, 11):
            n = 10 - page
            names = [f'movie_{n}', f'field_{n}_1']
            if n < 7:
                names.append(f'field_{n}_2')
            if n == 1:
                names[0] = 'field_1_0'
            rows = [(f'button{i:02}', k, f'setdvar ui_selected_map "map {k}" ; open popmenu_difficulty')
                    for i, k in enumerate(names, 1)]
            name = f'mission_select_{page:02}'
            menu(f'mission_select/{name}', definition(name, rows))
        z.writestr('ui/mission_select/missiondefs.menu', '#define MISSION_02_IMAGE "picture"\n')
        z.writestr('materials/picture', 'test')
        for prompt in ('invert_axis1', 'invert_axis2', 'moscow_skill', 'moscow_difficulty'):
            replies = [('yes', 'yes', ''), ('no', 'no', '')]
            if prompt.startswith('invert'):
                replies = [('yes', 'try_invert', 'execnow "toggle ui_mousepitch" ;'), ('no', 'accept_normal', '')]
            if prompt == 'moscow_difficulty':
                replies = [(k, 'choose_skill', f'exec difficulty{k} ;') for k in progress.SKILLS]
            menu('scriptmenus/' + prompt, definition(prompt, [
                (k, k.upper(), f'{cmd} scriptmenuresponse {r} ; close {prompt}') for k, r, cmd in replies]))


def compare(exe, game, home):
    stock = progress.stock(game)
    campaign = window.Campaign(Path(exe).resolve().parent, home, stock)
    expected = bytearray()
    for i in range(40):
        status = campaign.profile()
        expected += campaign.manifest()
        expected += progress.settings(campaign.stages, status, campaign.prompts)
        if i < 39:
            if not i:
                campaign.choose('new 1')
            campaign.profile('complete', campaign.profile()[0].split()[1], 1)
    actual = subprocess.check_output([exe, game / 'main'])
    if actual != expected:
        pos = next((i for i, (a, b) in enumerate(zip(expected, actual)) if a != b),
                   min(len(expected), len(actual)))
        raise AssertionError(f'First difference at {pos} of {len(expected)}, got {len(actual)} bytes')
    print('All choices, settings and menu previews match in 40 states.', len(actual))


if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as root:
        game = Path(root)
        fixture(game / 'main')
        compare(sys.argv[1], game, game / 'test')
        with zipfile.ZipFile(game / 'main/iw_02.iwd', 'w') as archive:
            archive.writestr('ui/main.menu', '{ menuDef { name "unexpected" } }')
        assert subprocess.run([sys.argv[1], game / 'main']).returncode == 2
        if len(sys.argv) > 2:
            compare(sys.argv[1], Path(sys.argv[2]), game / 'stock')
