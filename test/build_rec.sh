#!/bin/bash
# the recorder for the card and for the bench, from the project folder
export MSYS_NO_PATHCONV=1; W=$(pwd -W); docker run --rm --network none -v sf3000-sdk:/opt/sdk:ro -v "$W/port:/port:ro" -v "$W/test:/test:ro" -v "$W/build:/b" -v "$W/build/record:/out" sf3000-build bash -c 'bash /port/record/build.sh; export PATH=/opt/sdk/mipsel-buildroot-linux-gnu_sdk-buildroot/bin:$PATH; mips-mti-linux-gnu-gcc -EL -mips32r2 -mtune=74kc -O2 -std=gnu99 -w -include /test/rec_fake.h -o /b/record/record_test /port/record/record.c /tmp/jpeg_dsp.o -lpthread'
