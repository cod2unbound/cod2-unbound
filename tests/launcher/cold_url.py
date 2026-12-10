#!/usr/bin/env python3
"""Exercise actual LaunchServices URL launch in a new scratch home."""
import os, pathlib, re, subprocess, time
root=pathlib.Path(__file__).resolve().parents[2]
out=pathlib.Path(os.environ.get('COD2_LAUNCHER_TEST_OUTPUT',str(root/'output/ws25')))/'lifecycle.noindex';app=out/'Lifecycle.app';fixture=out/'fixture'
home=out/'cold-home';home.mkdir(exist_ok=True)
game=home/'Games/CoD2/main';game.mkdir(parents=True,exist_ok=True)
for i in range(16):(game/f'iw_{i:02}.iwd').touch()
apphome=home/'Library/Application Support/CoD2 Unbound'
apphome.mkdir(parents=True,exist_ok=True)
(apphome/'launcher-settings.json').write_text('{"advanced":"net_port 29973"}')
exitfile=apphome/'exit-fixture';exitfile.unlink(missing_ok=True)
log=out/'cold-console.log';log.write_text('')
# MARK: - ship-play: the fixture receipt survives loss of the launcher log reader.
fixture_events = apphome / 'fixture-events.log'
fixture_events.unlink(missing_ok=True)
def output_text():
    return (log.read_text(errors='replace') if log.exists() else '') + (fixture_events.read_text(errors='replace') if fixture_events.exists() else '')

environment={'CFFIXED_USER_HOME':str(home),'HOME':str(home),'COD2_SETUP_NONINTERACTIVE':'1','COD2_SETUP_CD_KEY':'000000000000000086D3','WS25_FIXTURE_HOME':str(apphome)}
# LaunchServices passes only the --env values on: CoD2x's services point at a port nothing listens on.
for key,value in [('COD2X_TEST_SERVICE_URL','http://127.0.0.1:9'),('COD2X_TEST_UPDATER_ADDRESS','127.0.0.1:9'),
                  ('COD2X_TEST_UPDATER_URL','http://127.0.0.1:9/api/updater/check')]:
    environment[key]=os.environ.get(key,value)
command=['open','-n','-a',str(app),'--stdout',str(log),'--stderr',str(log)]
for key,value in environment.items():command += ['--env',key+'='+value]
command += ['cod2x://connect%20localhost%3A28966%20password%20%22p%2Bquit%20%22']
launcher=None;child=None
try:
    subprocess.run(command,check=True)
    def wait(predicate):
        deadline=time.monotonic()+30
        while not predicate():
            assert time.monotonic()<deadline,output_text()
            time.sleep(.05)
    wait(lambda:'fixture link localhost:28966' in output_text())
    child=int(re.search(r'fixture ready (\d+)',output_text()).group(1))
    launcher=int(subprocess.check_output([str(fixture),'find','com.cod2unbound.app.ws25fixture'],text=True).strip())
    # Another process sees activation-policy changes asynchronously, so wait for each state.
    policy=lambda:subprocess.check_output([str(fixture),'policy',str(launcher)],text=True).strip()
    visible=lambda:int(subprocess.check_output([str(fixture),'visible-windows',str(launcher)],text=True))
    # While the game plays the launcher keeps its Dock tile, its windows hidden.
    wait(lambda:visible()==0 and policy()=='0')
    # Join carries the server address, handed over as an Apple event; the command line holds neither it nor the password.
    arguments=subprocess.check_output(['ps','-p',str(child),'-o','args='],text=True)
    assert 'p+quit' not in arguments and ' password ' not in arguments and '+connect' not in arguments and '28966' not in arguments, arguments
    exitfile.touch()
    wait(lambda:'returned to launcher (game exit 37)' in output_text())
    wait(lambda:visible()>0 and policy()=='0')
    # A reused scratch home exercises a cold link once setup is complete: it starts one game only.
    assert output_text().count('game started')==1
    print('PASS: actual cold LaunchServices cod2x delivery, scratch onboarding, native-valid plus password deferred without argv exposure, game→launcher')
finally:
    for pid in [launcher,child]:
        if pid:
            try:os.kill(pid,15)
            except ProcessLookupError:pass
    for bundle in [app,app/'Contents/Helpers/CoD2 Game.app']:
        subprocess.run(['/System/Library/Frameworks/CoreServices.framework/Frameworks/LaunchServices.framework/Support/lsregister','-u',str(bundle)],check=False)
