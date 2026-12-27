#!/bin/bash
# the menu with titles left out on purpose (front_fault), after build_front.sh
export MSYS_NO_PATHCONV=1; W=$(pwd -W); docker run --rm --network none -v sf3000-sdk:/opt/sdk:ro -v "$W/port:/port:ro" -v "$W/build:/b" sf3000-build bash -c 'T=/opt/sdk/mipsel-buildroot-linux-gnu_sdk-buildroot; export PATH=$T/bin:$PATH; mips-mti-linux-gnu-gcc -EL -mips32r2 -mtune=74kc -O2 -ffast-math -w -DTITLE_FAULT=9 -I/b/front -I/port/front -I$T/mipsel-buildroot-linux-gnu/sysroot/usr/include/freetype2 -o /b/front/front_fault /port/front/front.c -ldl -lm -lpthread'
