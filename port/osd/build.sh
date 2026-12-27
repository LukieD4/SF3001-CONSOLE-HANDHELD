#!/bin/bash
# inside sf3000-build: /port, /fw, /out = build/osd (icons.py has already made icons.h)
set -e; export PATH=/opt/sdk/mipsel-buildroot-linux-gnu_sdk-buildroot/bin:$PATH; 
mips-mti-linux-gnu-gcc -EL -mips32r2 -mtune=74kc -O2 -std=gnu99 -Wall -Wextra -shared -fPIC -I/out -o /out/osd.so /port/osd/osd.c -ldl
mips-mti-linux-gnu-strip /out/osd.so; ls -l /out/osd.so
[ -d /fw ] || exit 0; cp /fw/rootfs/usr/lib/liblvgl.so /tmp/      # GitHub does not have the factory firmware
# every library name must exist in the console's drawing library or C library
for s in $(mips-mti-linux-gnu-nm -D /out/osd.so | awk '$1=="U"{print $2}' | grep ^lv_); do mips-mti-linux-gnu-nm -D /tmp/liblvgl.so | grep -q " [TDRB] $s\$" || echo "MISSING $s"; done
