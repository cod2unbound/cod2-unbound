#!/usr/bin/env python3
"""Build a local campaign Setup from the fixture launcher in the offline package container."""
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent/'windows/package'))
import release
import package_installer as installer
import stage


def main():
    if os.environ.get('COD2_UNBOUND_CAMPAIGN') != '1':
        raise ValueError('Enable the local campaign test first.')
    bundle = Path('/launcher-win-x64.zip')
    if not release.has_fixture_identity(bundle):
        raise ValueError('Use the separate x64 fixture launcher.')
    release.check_release_content(bundle, fixture=True)
    version = (release.ROOT/'RELEASE_VERSION').read_text().strip()
    if not re.fullmatch(r'[0-9]+\.[0-9]+\.[0-9]+', version):
        raise ValueError('Invalid test version.')
    for folder in ('curl', 'sdl2'):
        if not (release.DEPS/folder).is_dir():
            raise ValueError('Mount the prepared Windows dependencies at /deps.')
    compiler = installer.TOOLS/installer.CACHED[installer.INNO_URL]
    if release.sha256(compiler) != installer.INNO_SHA256:
        raise ValueError('Unexpected Inno Setup compiler.')
    work, tree = release.OUT/'work', release.OUT/'layout'
    if work.exists() or tree.exists():
        raise ValueError('Choose a fresh package output directory.')
    company = 'CoD2 Unbound Test'
    expected = release.stage(tree, work, version, company, '3', bundle)
    build = work/'original-client'
    release.checked(['cmake', '-S', release.ROOT, '-B', build, '-DCOD2_CAMPAIGN=ON',
                     '-DCMAKE_PROJECT_INCLUDE=/src/tools/campaign/native.cmake'], work/'campaign-configure.log')
    release.checked(['cmake', '--build', build, '--target', 'campaign_client', '--parallel', '3'],
                    work/'campaign-build.log')
    names = stage.install(build, tree/'launcher/Campaign', 'windows')
    expected.update('launcher/Campaign/'+name for name in names)
    payload = release.files(tree)
    release.write_checksums(tree, [path for path in payload if path != tree/'SHA256SUMS'])
    if {path.relative_to(tree).as_posix() for path in payload} != expected:
        raise ValueError('Unexpected file in test package.')
    script, output = work/'inno-script', release.OUT/'artifacts'
    script.mkdir()
    output.mkdir()
    shutil.copyfile(installer.HERE/'unbound.iss', script/'unbound.iss')
    defines = dict(Payload=installer.windows_path(tree), Artifacts=installer.windows_path(output),
                   ReleaseVersion=version, Company=company, FixtureIdentity='1', CampaignFixture='1')
    (script/'release.iss').write_text(''.join(f'#define {k} "{v}"\n' for k, v in defines.items()))
    with installer.compiler_env(work) as env:
        subprocess.run(['wine', compiler, '/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART',
                        '/SP-', r'/DIR=C:\Inno'], env=env, timeout=600, check=True)
        iscc = r'C:\Inno\ISCC.exe'
        actual = subprocess.check_output(['wine', iscc, '--version'], env=env, text=True, timeout=30)
        if actual.strip() != installer.INNO_VERSION:
            raise ValueError('Wrong Inno Setup version.')
        subprocess.run(['wine', iscc, installer.windows_path(script/'unbound.iss')], env=env,
                       timeout=600, check=True)
    package = output/f'CoD2-Unbound-Test-{version}-campaign-setup.exe'
    print('Unsigned test package', package.name, release.sha256(package))


if __name__ == '__main__':
    main()
