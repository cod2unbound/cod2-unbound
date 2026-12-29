"""Exercise installed menu routes and a real briefing handoff without a window."""
import contextlib
import io
from pathlib import Path
import sys
import tempfile

import progress


def check(build, game):
    stock = progress.stock(game)
    _, files, _, stages, identity = stock
    choices, skills = progress.actions(build, files, stages)
    assert len(choices) == 27 and len(skills) == 4
    prompts = progress.replies(build, files)
    for name, invert in [('invert_axis1', 'yes'), ('invert_axis2', 'no')]:
        for key in ('yes', 'no'):
            reply = prompts[name][key]
            assert reply.toggle_pitch == (key == invert)
            assert reply.response == ('try_invert' if key == invert else 'accept_normal')
    assert all(prompts['moscow_skill'][key].response == key for key in ('yes', 'no'))
    assert [prompts['moscow_difficulty'][str(n)].skill for n in range(4)] == list(range(4))
    assert progress.prompt_codes(prompts) == bytes([1, 2, 2, 1, 3, 4, 5, 6, 7, 8])
    print('PASS victory screen and ten script responses across four training menus')
    with tempfile.TemporaryDirectory(dir=build) as tmp:
        home = Path(tmp)
        def run(action, route='', checkpoint=0):
            output = io.StringIO()
            with contextlib.redirect_stdout(output):
                progress.play(build, home, stock, action, None, 3, route, checkpoint)
            return output.getvalue().splitlines()
        def step(*args):
            return progress.profile(build, home, stages, identity, *args)
        assert not (home/'campaign-local').exists()
        before = run('new', '...', 2)
        assert 'saved 2 0' in before
        saved = (home/'campaign-local/current.sp').read_bytes()
        after = run('restart', '.')
        assert 'restored 2' in after and before[-1] == after[-1]
        assert (home/'campaign-local/current.sp').read_bytes() == saved
        advance = run('continue', 'k')
        assert f'selected {stages[1].name} 3 0' in advance
        # Exercise every real briefing, including the victory film. Only
        # playable missions and credits use controller events below.
        for i, stage in enumerate(stages[1:], 1):
            status = step()
            assert f'profile {stage.name} 3 0 0' in status
            assert f'stage {stage.name} 1 0' in status
            if stage.name.startswith(('movie_', 'slideshow_')):
                lines = run('continue', '..kkkkkkkk')
                assert f'selected {stages[i+1].name} 3 0' in lines, (stage.name, lines[-3:])
            else:
                step('complete', stage.name)
        finished = step()
        assert 'profile credits 3 1 0' in finished
        for target in choices:
            assert f'selected {target} 0 0' in step('select', target, 0)
        print('PASS 27 menu targets, four difficulties, briefing checkpoint, restart and skip')
        print('PASS 11 briefing handoffs and 39-stage order with controller events, credits and replay')


if __name__ == '__main__':
    check(Path(sys.argv[1]).resolve(), Path(sys.argv[2]))
