#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Run native QA on its own Xvfb display without connecting to the user desktop."""
import argparse, os, pathlib, select, subprocess, sys, time

def main():
    parser=argparse.ArgumentParser()
    parser.add_argument('--xvfb',required=True)
    parser.add_argument('--state',required=True)
    parser.add_argument('--screen',default='1400x1000x24',help='Private display pixels, e.g. 3200x2200x24 for 200 percent DPI')
    parser.add_argument('command',nargs=argparse.REMAINDER)
    args=parser.parse_args()
    command=args.command[1:] if args.command[:1]==['--'] else args.command
    if not command: parser.error('provide a command after --')
    state=pathlib.Path(args.state).resolve();state.mkdir(parents=True,exist_ok=True)
    env=os.environ.copy()
    for variable,folder in [('XDG_CONFIG_HOME','config'),('XDG_DATA_HOME','data'),('XDG_CACHE_HOME','cache'),('XDG_RUNTIME_DIR','runtime'),('TMPDIR','tmp')]:
        location=state/folder;location.mkdir(exist_ok=True,mode=0o700);env[variable]=str(location)
    env.pop('WAYLAND_DISPLAY',None)
    env.update(QT_QPA_PLATFORM='xcb',QT_XCB_GL_INTEGRATION='xcb_glx',LIBGL_ALWAYS_SOFTWARE='1',__GLX_VENDOR_LIBRARY_NAME='mesa',LP_NUM_THREADS='2',QT_FORCE_STDERR_LOGGING='1')
    read_fd,write_fd=os.pipe()
    with (state/'xvfb.log').open('wb') as logfile:
        server=subprocess.Popen([args.xvfb,'-displayfd',str(write_fd),'-screen','0',args.screen,'-nolisten','tcp','-ac'],pass_fds=(write_fd,),stdout=logfile,stderr=logfile,env=env)
        os.close(write_fd)
        try:
            data=b'';deadline=time.monotonic()+15
            while b'\n' not in data and time.monotonic()<deadline:
                if server.poll() is not None: raise RuntimeError('Private Xvfb exited; inspect '+str(state/'xvfb.log'))
                if select.select([read_fd],[],[],.2)[0]:data+=os.read(read_fd,64)
            number=data.strip().decode('ascii')
            if not number.isdigit():raise RuntimeError('Private display did not become ready')
            env['DISPLAY']=':'+number
            print('Private QA display '+env['DISPLAY']+'; Mesa software OpenGL',flush=True)
            return subprocess.call(command,env=env)
        finally:
            os.close(read_fd)
            server.terminate()
            try:server.wait(timeout=5)
            except subprocess.TimeoutExpired:server.kill();server.wait()
if __name__=='__main__':sys.exit(main())
