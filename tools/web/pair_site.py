"""Assemble one local launcher for two completed browser builds, without game data."""
import argparse
import filecmp
import os
from pathlib import Path
import shutil
import tempfile

if __package__:
    from .check_release_input import check_report_files
else:
    from check_release_input import check_report_files


SHARED = ('game_launch.js', 'game_config.js', 'game_transport.js', 'hosted_assets.js', 'cod2_fs.js', 'player_key.js')
# The home files are the launcher's screens, built ahead of time from src/web/launcher. Configs reads the three lists,
# and Library reads recordings with demofacts and draws their maps with mapplan.
SCREENS = Path(__file__).resolve().parents[2] / 'src/web/launcher' / ('dist147' if os.environ.get('COD2_CODX_147') == '1' else 'dist')
HOME = SHARED + tuple(sorted(file.name for file in SCREENS.glob('home*'))) + (
    'ConfigCatalog.json', 'ConfigRulesets.json', 'ConfigOptimizer.json', 'demofacts.js', 'demofacts.wasm',
    'mapplan.js', 'mapplan.wasm',
    'launcher-revision.txt', 'launcher_servers.js', 'mark.svg', 'wordmark.svg', 'wordmark-ink.svg',
    'BigShouldersStencilDisplay.ttf', 'OFL-BigShouldersStencilDisplay.txt',
    'CourierPrime-Regular.ttf', 'CourierPrime-Bold.ttf', 'OFL-CourierPrime.txt',
)
GAME = SHARED + (
    'mark.svg', 'wordmark.svg', 'wordmark-ink.svg',
    'cod2.html', 'cod2.js', 'cod2.wasm', 'cod2-build.txt', 'game_page.js', 'game_start.js', 'archive_writer.js',
    'host_clock.js', 'game_host.js', 'touch_controls.js', 'voice_input.js', 'launcher.css',
)


def pair(stock, cod2x, output):
    if output.exists() or output.is_symlink():
        raise FileExistsError(f'Choose a new site directory: {output}')
    builds = {'stock': stock, 'cod2x': cod2x}
    pages = []
    for src, label in ((stock, 'Original 1.3'), (cod2x, 'CoD2x')):
        html = (src / 'index.html').read_text(encoding='utf-8')
        marker = f'data-edition="{label}"'
        if html.count(marker) != 1 or html.count('data-layout="single"') != 1:
            raise ValueError(f'Expected the standalone {label} launcher in {src}')
        pages.append(html.replace(marker, 'data-edition=""'))
        for name in GAME:
            if not (src / name).is_file() or not (src / name).stat().st_size:
                raise ValueError(f'Missing {label} runtime file: {name}')
    if pages[0] != pages[1] or any(not filecmp.cmp(stock / name, cod2x / name, shallow=False) for name in HOME):
        raise ValueError('Build both editions from the same launcher sources.')
    if filecmp.cmp(stock / 'cod2.wasm', cod2x / 'cod2.wasm', shallow=False):
        raise ValueError('Both editions have the same game binary.')

    # Copy only the files served by the site. Build trees may also contain source,
    # diagnostics, test profiles and separately provisioned archives.
    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output.parent) as tmp:
        site = Path(tmp) / 'site'
        site.mkdir()
        for name in HOME:
            shutil.copyfile(stock / name, site / name)
        (site / 'index.html').write_text(pages[0].replace('data-layout="single"', 'data-layout="paired"'),
                                         encoding='utf-8')
        for edition, src in builds.items():
            dest = site / edition
            dest.mkdir()
            for name in GAME:
                shutil.copyfile(src / name, dest / name)
            worker = src / 'cod2.worker.js'
            if worker.is_file():
                shutil.copyfile(worker, dest / worker.name)
        check_report_files(site.rglob('*'))
        site.rename(output)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('stock', type=Path)
    parser.add_argument('cod2x', type=Path)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    pair(args.stock, args.cod2x, args.output)
