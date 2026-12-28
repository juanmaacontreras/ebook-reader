#!/usr/bin/env python3
"""A pretend of the service that keeps the Kobo's Wi-Fi (dhcpcd-dbus): five networks, one of them already known. wifi.py FOLDER
Signals: USR1, the antenna goes off and on; USR2, off until the next USR1. What it was asked stays in FOLDER/wifi.log."""
import hashlib, sys, time, dbus, dbus.bus, dbus.service, dbus.lowlevel, dbus.mainloop.glib
from gi.repository import GLib
AT = sys.argv[1]; NAME = 'name.marples.roy.dhcpcd'; PATH = '/name/marples/roy/dhcpcd'; DEV = 'wlan0'
NETS = [('Casa', 2437, 78, 'casa1234', '[WPA2-PSK-CCMP][ESS]'), ('Fibertel 2.4', 2412, 55, 'otraclave', '[WPA2-PSK-CCMP][ESS]'), ('Biblioteca', 2462, 40, '', '[ESS]'), ('Personal-9F2', 2447, 18, 'xxxxxxxx', '[WPA2-PSK-CCMP][ESS]'), ('eduroam', 2422, 30, '', '[WPA2-EAP-CCMP][ESS]')]
def psk(key, ssid): return hashlib.pbkdf2_hmac('sha1', key.encode(), ssid.encode(), 4096, 32).hex()
def say(*a): print(*a, flush=True)
class Service(dbus.service.Object):
    def __init__(s, bus): s.known = {0: {'ssid': 'Casa', 'psk': 'casa1234', 'key_mgmt': 'WPA-PSK'}}; s.next = 1; s.current = None; s.soon = False; s.power = True; dbus.service.Object.__init__(s, bus, PATH)
    # at home the card joins its network by itself a while after it is woken up
    def alone(s):
        if s.soon or s.current is not None or not s.known or not s.power: return
        s.soon = True; GLib.timeout_add(1500, lambda: (setattr(s, 'soon', False), s.connect(max(s.known)) if s.current is None and s.power else None, False)[-1])
    def net(s, i): return s.known[int(i)]
    def real(s, name): return next((n for n in NETS if n[0] == name), None)
    def info(s, reason): return dbus.Dictionary({'Interface': DEV, 'Reason': reason, 'Wireless': dbus.Boolean(True), 'Up': dbus.Boolean(s.current is not None), 'SSID': s.net(s.current)['ssid'] if s.current is not None else '', 'IPAddress': dbus.UInt32(0x6401a8c0)}, signature='sv')
    def connect(s, i):
        n = s.net(i); r = s.real(n['ssid']); say('  connecting to', n['ssid'], 'with', n.get('psk', '-')[:12])
        good = r and (not r[3] or n.get('psk') == psk(r[3], r[0]) or n.get('psk') == r[3])
        if not good and r and r[0].startswith('Fibertel'): say('  silent'); return
        if not good: GLib.timeout_add(3500, lambda: (s.WpaFailureEvent('CTRL-EVENT-AUTH-REJECT'), s.Event(s.info('NOCARRIER')), say('  refused'), False)[-1]); return
        def up():
            if not s.power: return False
            s.current = i; say(time.strftime('%H:%M:%S'), 'connected'); s.WpaStatus({DEV: {'ssid': n['ssid'], 'wpa_state': 'COMPLETED', 'id': str(i)}}); s.Event(s.info('CARRIER')); s.Event(s.info('BOUND')); s.StatusChanged('connected'); s.strength(); return False
        GLib.timeout_add(1200, up)
    def strength(s):
        if s.current is not None: r = s.real(s.net(s.current)['ssid']); s.SignalStrength({DEV: {'ssid': r[0], 'qual': str(r[2]), 'snr': '30'}})
        return s.current is not None
    m = dbus.service.method; g = dbus.service.signal
    @m(NAME, '', 's')
    def GetVersion(s): say('GetVersion'); return '0.5.2'
    @m(NAME, '', 's')
    def GetDhcpcdVersion(s): say('GetDhcpcdVersion'); return '6.8.2'
    @m(NAME, '', 's')
    def GetStatus(s): r = 'connected' if s.current is not None else 'disconnected'; say('GetStatus', r); s.alone(); return r
    @m(NAME, '', 'as')
    def ListInterfaces(s): say('ListInterfaces'); return [DEV]
    @m(NAME, '', 'a{sa{sv}}')
    def GetInterfaces(s): say('GetInterfaces'); return {DEV: s.info('BOUND' if s.current is not None else 'NOCARRIER')}
    @m(NAME, 's', '')
    def Scan(s, d): say('Scan', d); GLib.timeout_add(1500, lambda: (s.scanned(d), False)[-1])
    @m(NAME, 's', 'aa{sv}')
    def ScanResults(s, d):
        say('ScanResults asked', d)
        return dbus.Array([dbus.Dictionary({'BSSID': f'02:00:00:00:00:{k:02x}', 'SSID': n[0], 'Frequency': dbus.Int32(n[1]), 'Quality': dbus.Int32(n[2]), 'Noise': dbus.Int32(-90), 'Level': dbus.Int32(-100 + n[2]), 'TSF': '0', 'Flags': n[4]}, signature='sv') for k, n in enumerate(NETS)], signature='a{sv}')
    @m(NAME, 's', 'a(isss)')
    def ListNetworks(s, d):
        say('ListNetworks', {i: n['ssid'] for i, n in s.known.items()}); return dbus.Array([dbus.Struct((dbus.Int32(i), n.get('ssid', ''), 'any', '[CURRENT]' if i == s.current else ''), signature='isss') for i, n in s.known.items()], signature='(isss)')
    @m(NAME, 's', 'i')
    def AddNetwork(s, d): i = s.next; s.next += 1; s.known[i] = {'ssid': ''}; say('AddNetwork ->', i); return i
    @m(NAME, 'si', '')
    def RemoveNetwork(s, d, i):
        say('RemoveNetwork', i); s.known.pop(int(i), None)
        if s.current == int(i): s.current = None; s.StatusChanged('disconnected')
    @m(NAME, 'si', '')
    def EnableNetwork(s, d, i): say('EnableNetwork', i)
    @m(NAME, 'si', '')
    def DisableNetwork(s, d, i): say('DisableNetwork', i)
    @m(NAME, 'si', '')
    def SelectNetwork(s, d, i): say('SelectNetwork', i); s.connect(int(i))
    @m(NAME, 's', '')
    def EnableAllNetworks(s, d):
        say('EnableAllNetworks')
        if s.current is None and s.known: s.connect(max(s.known))
    @m(NAME, 'sis', 's')
    def GetNetwork(s, d, i, k): r = s.net(i).get(str(k), ''); say('GetNetwork', i, k, '->', r[:20]); return r
    @m(NAME, 'siss', '')
    def SetNetwork(s, d, i, k, v): say('SetNetwork', i, k, v if k in ('ssid', 'key_mgmt', 'priority') else v[:8] + '…'); s.net(i)[str(k)] = str(v).strip('"')
    @m(NAME, 's', '')
    def Disconnect(s, d):
        say('Disconnect'); s.current = None; s.Event(s.info('NOCARRIER')); s.StatusChanged('disconnected')
    @m(NAME, 's', '')
    def SaveConfig(s, d): say('SaveConfig')
    @m(NAME, 's', '')
    def Reconfigure(s, d): say('Reconfigure')
    @m(NAME, 's', '')
    def Reassociate(s, d): say('Reassociate')
    @m(NAME, 's', '')
    def Terminate(s, d): say('Terminate')
    @m(NAME, 's', '')
    def Rebind(s, d): say('Rebind')
    @m(NAME, 's', '')
    def Release(s, d): say('Release')
    @m(NAME, 's', '')
    def Stop(s, d): say('Stop')
    @g(NAME, 'a{sv}')
    def Event(s, i): say('* Event', i.get('Reason'))
    @g(NAME, 's')
    def StatusChanged(s, x): say('* StatusChanged', x)
    def scanned(s, d): say('* ScanResults', d); m = dbus.lowlevel.SignalMessage(PATH, NAME, 'ScanResults'); m.append(d, signature='s'); bus.send_message(m)
    @g(NAME, 'a{sa{ss}}')
    def WpaStatus(s, x): pass
    @g(NAME, 'a{sa{ss}}')
    def SignalStrength(s, x): pass
    @g(NAME, 's')
    def WpaFailureEvent(s, x): say('* WpaFailureEvent', x)
dbus.mainloop.glib.DBusGMainLoop(set_as_default=True)
bus = dbus.bus.BusConnection(f'unix:path={AT}/bus'); name = dbus.service.BusName(NAME, bus); it = Service(bus); say('ready')
# the antenna went off and on: the service starts again, and joins what it knows
def again(): say('again'); it.current = None; it.Event(it.info('NOCARRIER')); it.StatusChanged('disconnected'); it.alone(); return True
# the antenna went off and stays off until it is told otherwise
def off(): say('off'); it.current = None; it.soon = True; it.Event(it.info('NOCARRIER')); it.StatusChanged('disconnected'); return True
def back(): it.soon = False; return again()
# the Kobo's own switch: without power there is no network
def antenna():
    try: n = int(open(f'{AT}/nickel.pid').read()); n = open(f'/proc/{n}/task/{n}/children').read().split()[0]; on = open(f'/proc/{n}/root/dev/wmtWifi').read(1) != '0'
    except (OSError, IndexError, ValueError): return True
    if on != it.power: it.power = on; it.current = it.current if on else None; it.soon = False; say(time.strftime('%H:%M:%S'), 'power', 'on' if on else 'off')
    return True
GLib.timeout_add(100, antenna)
GLib.unix_signal_add(GLib.PRIORITY_DEFAULT, 12, off); GLib.unix_signal_add(GLib.PRIORITY_DEFAULT, 10, back); GLib.MainLoop().run()
