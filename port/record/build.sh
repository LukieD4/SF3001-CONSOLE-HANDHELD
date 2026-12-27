#!/bin/bash
# inside sf3000-build: /port, /out = build/record
set -e; export PATH=/opt/sdk/mipsel-buildroot-linux-gnu_sdk-buildroot/bin:$PATH
mips-mti-linux-gnu-gcc -EL -mips32r2 -mtune=74kc -mdspr2 -O2 -fno-schedule-insns -std=gnu99 -Wall -Wextra -Wno-misleading-indentation -Wno-unused-function -c -o /tmp/jpeg_dsp.o /port/record/jpeg_dsp.c
mips-mti-linux-gnu-gcc -EL -mips32r2 -mtune=74kc -O2 -std=gnu99 -Wall -Wextra -Wno-misleading-indentation -o /out/record /port/record/record.c /tmp/jpeg_dsp.o -lpthread
mips-mti-linux-gnu-strip /out/record; ls -l /out/record
