"""player_next.py SHM : inside the test console: asks the player for the next song a few times and says which one it is at"""
import mmap, struct, sys, time
for _ in range(80):
    try: f = open(sys.argv[1], 'r+b'); m = mmap.mmap(f.fileno(), 0); break
    except (OSError, ValueError): time.sleep(.1)
time.sleep(2)
for n in range(10): print('at', m[80:980].split(b'\0')[0].decode().split('/')[-1], flush=True); m[48:52] = struct.pack('<i', 1); time.sleep(1.2)
