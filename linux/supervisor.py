#!/usr/bin/env python3
"""Keep the Linux vendor app connected across sleep and USB re-enumeration.

Only controls the UI process; never compiles or flashes device textures.
"""
import os
from pathlib import Path
import signal
import subprocess
import sys
import time


def device_identity():
    matches = []
    for tty in Path('/sys/class/tty').glob('ttyACM*'):
        for parent in (tty.resolve(), *tty.resolve().parents):
            try:
                if (parent/'idVendor').read_text().strip() != '0324':continue
                if (parent/'idProduct').read_text().strip() != '0324':continue
                node = Path('/dev')/tty.name
                if os.access(node, os.R_OK | os.W_OK):
                    stat=node.stat()
                    matches.append((str(node),stat.st_ino,stat.st_rdev))
                break
            except OSError:continue
    return matches[0] if len(matches)==1 else None


class Supervisor:
    def __init__(self, launch, identity=device_identity, clock=time.monotonic):
        self.launch,self.identity,self.clock=launch,identity,clock
        self.process=None
        self.device=None
        self.sleeping=False
        self.closed=False
        self.not_before=0
        self.failures=0

    def stop_child(self):
        if self.process is not None and self.process.poll() is None:
            self.process.terminate()
            try:self.process.wait(timeout=3)
            except subprocess.TimeoutExpired:
                self.process.kill();self.process.wait(timeout=3)
        self.process=None

    def sleep_changed(self, sleeping):
        self.sleeping=bool(sleeping)
        if self.sleeping:
            print('MiniTela: suspendendo conexão USB.',flush=True)
            self.stop_child()
        else:
            print('MiniTela: retomada; aguardando a porta USB.',flush=True)
            self.not_before=self.clock()+2
            self.device=None

    def tick(self):
        if self.closed:return False
        if self.sleeping:return True
        device=self.identity()
        if device != self.device:
            self.stop_child()
            self.device=device
            self.not_before=self.clock()+2
            self.failures=0
        if device is None:return True
        if self.process is not None and self.process.poll() is not None:
            print('MiniTela: aplicativo encerrou; recuperando em segundo plano.',flush=True)
            self.process=None
            self.failures+=1
            self.not_before=self.clock()+min(30,2**min(self.failures,5))
        if self.process is None and self.clock()>=self.not_before:
            self.process=self.launch()
            print('MiniTela: aplicativo iniciado; restauração da página habilitada.',flush=True)
        return True

    def close(self):
        self.closed=True
        self.stop_child()


def main():
    import gi
    gi.require_version('Gio','2.0')
    from gi.repository import Gio,GLib
    launcher=Path.home()/'.local/bin/minitela-positivo'
    def launch():
        env=dict(os.environ)
        # The service may start before the compositor imports its environment.
        # Refresh graphical variables on every retry, including after a new login.
        result=subprocess.run(['systemctl','--user','show-environment'],
                              capture_output=True,text=True,timeout=5)
        if result.returncode == 0:
            for line in result.stdout.splitlines():
                key,separator,value=line.partition('=')
                if separator and key in ('DISPLAY','WAYLAND_DISPLAY','XAUTHORITY'):
                    env[key]=value
        env['MINITELA_SERVICE_PROCESS']='1'
        return subprocess.Popen([str(launcher),'--background'],env=env,stdout=subprocess.DEVNULL)
    supervisor=Supervisor(launch)
    loop=GLib.MainLoop()
    connection=Gio.bus_get_sync(Gio.BusType.SYSTEM,None)
    def prepare_sleep(connection,sender,path,interface,name,parameters,data):
        supervisor.sleep_changed(parameters.unpack()[0])
    subscription=connection.signal_subscribe('org.freedesktop.login1','org.freedesktop.login1.Manager',
        'PrepareForSleep','/org/freedesktop/login1',None,Gio.DBusSignalFlags.NONE,prepare_sleep,None)
    def stop():
        supervisor.close();loop.quit();return GLib.SOURCE_REMOVE
    GLib.unix_signal_add(GLib.PRIORITY_DEFAULT,signal.SIGTERM,stop)
    GLib.unix_signal_add(GLib.PRIORITY_DEFAULT,signal.SIGINT,stop)
    GLib.timeout_add_seconds(2,supervisor.tick)
    try:
        supervisor.tick();loop.run()
    finally:
        supervisor.close();connection.signal_unsubscribe(subscription)


if __name__=='__main__':main()
