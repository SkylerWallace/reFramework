"""Run signed update rehearsals with disposable offline host builds. Never opens Steam."""
from pathlib import Path
import hashlib
import json
import os
import shutil
import subprocess
import sys
import time
import zipfile

root = Path(__file__).resolve().parents[1]
build = root / 'build'
lab = build / sys.argv[1]
files = ['D3DCompiler_43.dll']
sys.path.insert(0, str(root))
from tools.package_release import write_player


def package(version, source):
    dest = lab / 'feed' / ('v'+version)
    dest.mkdir(parents=True)
    write_player(dest / 'reFramework.zip', {name: source/name for name in files})
    subprocess.run(['node',root/'tools/update.cjs','sign',lab/'lab.pem',version,dest],check=True)

def fixture():
    for version in ('1.0.0', '1.0.1'):
        package(version, lab/version)
    (lab/'feed/latest').mkdir()
    shutil.copyfile(lab/'feed/v1.0.1/reFramework.update',lab/'feed/latest/reFramework.update')

def setup(base,mode):
    game=base/'End/Binaries/Win64'
    game.mkdir(parents=True)
    (base/'End/Content/Paks').mkdir(parents=True)
    shutil.copyfile(lab/'ff7rebirth_.exe',game/'ff7rebirth_.exe')
    if mode!='absent':
        shutil.copyfile(lab/'reFrameworkUpdater.exe',game/'reFrameworkUpdater.exe')
    (game/'reFramework.portable').touch()
    feed=game/'UpdateFixture'
    shutil.copytree(lab/'feed',feed)
    with zipfile.ZipFile(feed/'v1.0.0/reFramework.zip') as z:
        z.extractall(base)
    (game/'ThirdPartyNotices.txt').write_bytes(b'another mod')
    if mode=='rollback':
        (feed/'fail-after-dll').touch()
    if mode=='conflict':
        os.link(game/files[0],base/'other.dll')
    if mode=='silent':
        (feed/'latest/reFramework.update').write_bytes(b'bad signature')
    if mode=='damaged':
        (feed/'v1.0.1/reFramework.zip').write_bytes(b'tampered')
    if mode=='offline' or mode=='managed':
        staging=base/'staging'
        relative=Path('End/Binaries/Win64')
        (staging/'old'/relative).mkdir(parents=True)
        for name in files:
            os.link(game/name,staging/'old'/relative/name)
        claims=dict(version=1,gameId='finalfantasy7rebirth',deploymentMethod='hardlink_activator',stagingPath=str(staging),targetPath=str(base),
                    files=[dict(source='old',target='',relPath=str(relative/name)) for name in files])
        (base/'vortex.deployment.test.json').write_text(json.dumps(claims))
    return game

def run(base,mode):
    game=setup(base,mode)
    result=subprocess.run([game/'ff7rebirth_.exe',mode],cwd=game,timeout=12)
    assert result.returncode==(42 if mode=='crash' else 0), (mode,result.returncode)
    updated=mode in ('install','immediate')
    target='1.0.1' if updated else '1.0.0'
    expected=(lab/f'feed/v{target}/reFramework.update').read_text().splitlines()[3:4]
    for attempt in range(40):
        time.sleep(.1)
        if all((game/name).is_file() and hashlib.sha256((game/name).read_bytes()).hexdigest()==line[:64]
               for name,line in zip(files,expected)):
            if mode=='rollback' and not (game/'UpdateFixture/apply-failed').exists():
                continue
            if updated or attempt>=6:
                if mode=='rollback':
                    assert list((game/'reFramework/Updates').glob('*/D3DCompiler_43.dll'))
                if mode in ('decline','crash','silent','conflict','offline','damaged'):
                    assert not (game/'reFramework/Updates').exists()
                if mode!='absent':
                    assert (lab/'reFrameworkUpdater.exe').read_bytes()==(game/'reFrameworkUpdater.exe').read_bytes()
                if updated:
                    # A retained updater must use the new DLL version, even on a second launch.
                    subprocess.run([game/'ff7rebirth_.exe','silent'],cwd=game,timeout=12,check=True)
                assert (game/'ThirdPartyNotices.txt').read_bytes()==b'another mod'
                print(mode,'passed',flush=True)
                return
    raise AssertionError(mode+' DLL mismatch')

if __name__=='__main__':
    if not (lab/'feed').exists():
        fixture()
    directory=lab/('run-'+str(time.time_ns()))
    for mode in sys.argv[2:] or ['absent','install','immediate','decline','crash','silent','conflict','offline','damaged','rollback']:
        run(directory/mode,mode)
