"""Run only on a disposable test bus. Provide the portal protocol Qt reads."""
import sys
import subprocess
import dbus
import dbus.service
from dbus.mainloop.glib import DBusGMainLoop
from gi.repository import GLib

DBusGMainLoop(set_as_default=True)
bus = dbus.SessionBus()
name = dbus.service.BusName('org.freedesktop.portal.Desktop', bus, do_not_queue=True)
interface = 'org.freedesktop.portal.Settings'

class Portal(dbus.service.Object):
    scheme = int(sys.argv[2])

    @dbus.service.method(interface, in_signature='ss', out_signature='v')
    def Read(self, namespace, key):
        if (namespace, key) != ('org.freedesktop.appearance', 'color-scheme'):
            raise dbus.exceptions.DBusException('No such key')
        return dbus.UInt32(self.scheme, variant_level=2)

    @dbus.service.signal(interface, signature='ssv')
    def SettingChanged(self, namespace, key, value):
        print('Emitting',namespace,key,value,flush=True)

    @dbus.service.method('org.kriv.AppearanceFixture', in_signature='u', out_signature='')
    def Set(self, value):
        print("Set requested", int(value), flush=True)
        self.scheme = value
        self.SettingChanged('org.freedesktop.appearance', 'color-scheme', dbus.UInt32(value))

portal = Portal(name, '/org/freedesktop/portal/desktop')
loop = GLib.MainLoop()
bus.add_signal_receiver(lambda *values: print("Received by bus",values,flush=True),signal_name='SettingChanged',dbus_interface=interface)
client = subprocess.Popen(sys.argv[1:])
def poll():
    if client.poll() is None:
        return True
    loop.quit()
    return False
GLib.timeout_add(25, poll)
loop.run()
sys.exit(client.returncode)
