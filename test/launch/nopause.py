"""Control: make the launcher unable to recognise icube, so the watchdog is never paused"""
import sys
d = open(sys.argv[1], 'rb').read(); n = d.count(b'icube\n'); open(sys.argv[1], 'wb').write(d.replace(b'icube\n', b'icubx\n')); print('pause removed in', n, 'place(s)')
