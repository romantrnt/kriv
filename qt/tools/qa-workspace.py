#!/usr/bin/env python3
"""Run focused public UI cases in a private, authenticated display.
Does not use a private apartment, HOZY, the user's display or the user's profile.
"""
import argparse,json,os,secrets,select,shutil,signal,subprocess,time
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('--binary',type=Path,required=True);p.add_argument('--output',type=Path,required=True)
p.add_argument('--resources',type=Path);p.add_argument('--cases',default='en,ru-200,light,quality')
a=p.parse_args();binary=a.binary.resolve();out=a.output.resolve();out.mkdir(mode=0o700,parents=True,exist_ok=False)
repo=Path(__file__).resolve().parents[2]
resources=a.resources.resolve() if a.resources else repo
seed=resources/'living-room.kriv' if a.resources else repo/'assets/demo.kriv'
chair=resources/'woven-chair.glb' if a.resources else repo/'qt/examples/woven-chair.glb'
graphfile=resources/'light-graph-room.kriv' if a.resources else repo/'qt/examples/light-graph-room.kriv'
inputs=out/'inputs';inputs.mkdir();doc=json.loads(seed.read_text())
light=json.loads(json.dumps(doc));lamp=next(x for x in light['objects'] if x['kind']=='lamp');lamp['on']=False
light['motions']=[{'id':lamp['id'],'label':'Public lamp control fixture','type':'light','active':False,'position':[lamp['x'],lamp.get('y',0)+lamp['h']*.83,lamp['z']],'energy':0}]
(inputs/'light.kriv').write_text(json.dumps(light))
quality=json.loads(json.dumps(doc));graph=json.loads(graphfile.read_text())['room']['lightGraph']
for node in graph['nodes']:
    if node['id']=='gain':node['gain']=1.5
    if node['id']=='temperature':node['kelvin']=5500
quality['room']['lightGraph']=graph;quality['room']['lighting']=0
for item in quality['objects']:
    if item['kind']=='lamp' and item.get('on'):item['brightness']=12
(inputs/'daylight.kriv').write_text(json.dumps(quality))
library=inputs/'library';library.mkdir();shutil.copy2(chair,library/'chair.glb')
manifest=library/'asset-library.json';manifest.write_text(json.dumps({'schema':'kriv.asset-library','version':1,'name':'Public chair QA','assets':[{'id':'public-chair','name':'Public external chair','category':'Public QA','file':'chair.glb','metresPerUnit':1,'root':0}]}))
runtime=out/'runtime';runtime.mkdir(mode=0o700);home=out/'home';home.mkdir();cache=out/'cache';cache.mkdir()
env=dict(os.environ,XDG_RUNTIME_DIR=str(runtime),HOME=str(home),XDG_CACHE_HOME=str(cache),WAYLAND_DISPLAY='kriv-public-qa',DISPLAY='',QT_QPA_PLATFORM='wayland',QT_FORCE_STDERR_LOGGING='1',LIBGL_ALWAYS_SOFTWARE='1',QT_WAYLAND_DISABLE_WINDOWDECORATION='1')
if (binary.parent/'lib').is_dir() and (binary.parent/'plugins/platforms').is_dir() and (binary.parent/'render/cycles').is_file():
    env['LD_LIBRARY_PATH']=str(binary.parent/'lib');env.pop('KRIV_CYCLES_RUNTIME',None);env['QT_PLUGIN_PATH']=str(binary.parent/'plugins')
for key in ['KRIV_PUBLIC_QUALITY_FRAME','KRIV_PUBLIC_LIGHT_FIXTURE']:env.pop(key,None)
log=(out/'display.log').open('w');weston=subprocess.Popen(['weston','--backend=headless','--renderer=gl','--width=2304','--height=1536','--socket=kriv-public-qa','--no-config','--idle-time=0','--fake-seat'],env=env,stdout=log,stderr=subprocess.STDOUT,start_new_session=True)
xwayland=None;results=[]
try:
    deadline=time.monotonic()+15
    while not (runtime/'kriv-public-qa').exists():
        if weston.poll() is not None or time.monotonic()>deadline:raise RuntimeError('Private compositor did not start')
        time.sleep(.1)
    auth=out/'Xauthority';auth.touch(mode=0o600)
    subprocess.run(['xauth','-f',str(auth),'add',':223','.',secrets.token_hex(16)],check=True,stdout=subprocess.DEVNULL)
    rd,wr=os.pipe();xwayland=subprocess.Popen(['Xwayland',':223','-displayfd',str(wr),'-geometry','2304x1536','-auth',str(auth),'-nolisten','tcp','-noreset'],env=env,pass_fds=(wr,),stdout=log,stderr=subprocess.STDOUT,start_new_session=True);os.close(wr)
    if not select.select([rd],[],[],15)[0]:raise RuntimeError('Private Xwayland did not start')
    display=os.read(rd,64).decode().strip();os.close(rd)
    if not display:raise RuntimeError('Private Xwayland failed')
    env.update(DISPLAY=':'+display,QT_QPA_PLATFORM='xcb',XAUTHORITY=str(auth))
    for name in a.cases.split(','):
        if name not in ['en','ru-200','light','quality','prefs-en','prefs-ru200','prefs-defaults']:raise ValueError('Unknown public case')
        case=out/name;case.mkdir();profile=(out/'preferences-profile') if name.startswith('prefs-') else case/'profile';(profile/'config/kriv').mkdir(parents=True,exist_ok=True);(profile/'data').mkdir(parents=True,exist_ok=True)
        language='ru' if name in ['ru-200','quality'] else 'en'
        config='[interface]\nlanguage='+language+'\ntheme=graphite\n'
        if name in ['en','ru-200']:config+='\n[catalog]\nmanifests='+str(manifest)+'\n'
        if not name.startswith('prefs-') or not (profile/'config/kriv/kriv.conf').exists():(profile/'config/kriv/kriv.conf').write_text(config)
        current=dict(env,XDG_CONFIG_HOME=str(profile/'config'),XDG_DATA_HOME=str(profile/'data'),QT_SCALE_FACTOR='2' if name in ['ru-200','prefs-ru200'] else '1')
        args=[str(binary),'--verify-workspace',str(case)]
        if name.startswith('prefs-'):
            current['KRIV_PREF_LIBRARY']=str(manifest);current['KRIV_PREFERENCES_QA']='1';current['KRIV_PREF_PHASE']={'prefs-en':'save','prefs-ru200':'restart','prefs-defaults':'defaults'}[name]
        if name=='light':current['KRIV_PUBLIC_LIGHT_FIXTURE']='1';args.append(str(inputs/'light.kriv'))
        if name=='quality':current['KRIV_PUBLIC_QUALITY_FRAME']='1';args.append(str(inputs/'daylight.kriv'))
        with (case/'run.log').open('w') as stream:result=subprocess.run(args,env=current,cwd=out,stdout=stream,stderr=subprocess.STDOUT,timeout=240 if name=='quality' else 100)
        results.append({'case':name,'exit':result.returncode});print(name,'exit',result.returncode,flush=True)
        if result.returncode:print((case/'run.log').read_text()[-7500:],flush=True);raise SystemExit(result.returncode)
    print('PASS focused public UI cases; no private inputs or visible desktop used.',flush=True)
finally:
    (out/'cases.json').write_text(json.dumps(results,indent=2))
    for process in [xwayland,weston]:
        if process and process.poll() is None:
            os.killpg(process.pid,signal.SIGTERM)
            try:process.wait(timeout=5)
            except subprocess.TimeoutExpired:os.killpg(process.pid,signal.SIGKILL)
    log.close()
