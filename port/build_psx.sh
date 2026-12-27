#!/bin/bash
# Build the PCSX ReARMed libretro core. Runs in the sf3000-build container.
# /src = pcsx_rearmed (read-only), /build = work volume, /out = result folder
set -e
export PATH=/opt/sdk/mipsel-buildroot-linux-gnu_sdk-buildroot/bin:$PATH X=mips-mti-linux-gnu-
if [ "$1" = fresh ] || [ ! -d /build/psx ]; then
  rm -rf /build/psx && mkdir -p /build/psx && tar -C /src --exclude=.git -cf - . | tar -C /build/psx --no-same-owner -xf - && python3 -I /port/apply_psx.py /build/psx
fi
cd /build/psx
# DYNAREC=lightrec: translates PlayStation code to MIPS. gpu_unai: software drawing for weak handhelds.
# Threads for drawing/sound/translation are off: Linux has a single core here. Disc reading keeps its thread.
CFLAGS="-mips32r2 -mtune=74kc -DGIT_VERSION='\" sf3000\"'" make -f Makefile.libretro -j"$(nproc)" \
  platform=unix CC=${X}gcc CXX=${X}g++ AS=${X}as LD=${X}ld AR=${X}ar \
  DYNAREC=lightrec BUILTIN_GPU=unai USE_ASYNC_GPU=0 USE_ASYNC_SPU=0 USE_ASYNC_CDROM=1 HAVE_PHYSICAL_CDROM=0 HAVE_CHD=1 > /build/psx.log 2>&1 && ok=1 || ok=0
grep -nE 'error|undefined reference|No rule' /build/psx.log | head -30
[ $ok = 1 ] || { tail -8 /build/psx.log; exit 1; }
sed -n 1,9p /build/psx.log | cut -c1-200
${X}strip --strip-unneeded -o /out/pcsx_rearmed_libretro.so pcsx_rearmed_libretro.so
ls -l /out/pcsx_rearmed_libretro.so; ${X}readelf -d /out/pcsx_rearmed_libretro.so | grep NEEDED
${X}readelf -V /out/pcsx_rearmed_libretro.so | grep -oE 'GLIBC(XX)?_[0-9.]+' | sort -uV | tail -3
