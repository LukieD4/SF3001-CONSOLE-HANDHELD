#!/bin/bash
# from the project folder: build the menu and the test bench
export MSYS_NO_PATHCONV=1; W=$(pwd -W)
python port/bump.py; PYTHONIOENCODING=utf-8 python port/lang/make.py build/lang.txt || exit 1; (cd port/front && python assets.py ../../build/front > /dev/null) || exit 1
docker run --rm --network none -v sf3000-sdk:/opt/sdk:ro -v "$W/port:/port:ro" -v "$W/test:/test:ro" -v "$W/build:/b" -v "$W/build/front:/out" sf3000-build bash -c 'bash /port/front/build.sh 2>&1 | grep -E "warning|error|front$"; export PATH=/opt/sdk/mipsel-buildroot-linux-gnu_sdk-buildroot/bin:$PATH; mips-mti-linux-gnu-gcc -EL -mips32r2 -O1 -w -shared -fPIC -o /b/fakehw.so /test/fakehw.c -ldl -lpthread'
