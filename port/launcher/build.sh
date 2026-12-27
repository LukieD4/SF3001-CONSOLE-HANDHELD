#!/bin/bash
set -e; export PATH=/opt/sdk/mipsel-buildroot-linux-gnu_sdk-buildroot/bin:$PATH; C="mips-mti-linux-gnu-gcc -EL -mips32r2 -O2 -Wall"
$C -shared -fPIC -s -o /out/libemu_vrt.so /port/launcher/launcher.c -ldl
mkdir -p /out/launch; $C -rdynamic -o /out/launch/rkgame /test/launch/fake_rkgame.c -ldl -lpthread; $C -shared -fPIC -o /out/launch/emuexec.so /test/launch/emuexec.c -ldl
mips-mti-linux-gnu-readelf --dyn-syms -W /out/libemu_vrt.so | grep retro_; ls -l /out/libemu_vrt.so
