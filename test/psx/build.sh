#!/bin/bash
# Build the PlayStation test program with the SF3000 compiler set to original-PlayStation instructions
set -e; export PATH=/opt/sdk/mipsel-buildroot-linux-gnu_sdk-buildroot/bin:$PATH; X=mips-mti-linux-gnu-
E=$(python3 -I - <<'PY'
import zlib
x=12345; b=bytearray()
for i in range(4096): x=(x*1103515245+12345)&0xffffffff; b.append(x>>16&255)
q=1000003
for i in range(1,300):
    d=int(abs(q)//i)*(1 if q>=0 else -1); r=q-d*i; q=(d*i+r*7-i+2**31)%2**32-2**31
print(hex(zlib.crc32(b)^(q&0xffffffff)))
PY
); echo "expected self-check value $E"
printf 'OUTPUT_ARCH(mips)\nENTRY(_start)\nSECTIONS { . = 0x80010000; .text : { *(.start) *(.text*) *(.rodata*) *(.data*) *(.sdata*) } _gp = .; .bss : { *(.sbss*) *(.bss*) *(COMMON) } /DISCARD/ : { *(.reginfo) *(.MIPS*) *(.note*) *(.comment) *(.pdr) *(.gnu*) *(.eh_frame) } }' > /tmp/l.ld
${X}gcc -EL -mips1 -mtune=r3000 -mabi=32 -msoft-float -mno-abicalls -fno-pic -mno-llsc -mno-synci -mno-shared -G0 -O2 -ffreestanding -fno-builtin -fno-delete-null-pointer-checks $MODES -DEXPECT=${E}u -nostdlib -static -Wl,-T,/tmp/l.ld,--build-id=none -o /tmp/t.elf /test/psx/${SRC:-main}.c 2>&1 | grep -vE 'warning|note|^ ' || true
${X}objdump -d /tmp/t.elf | grep -cE '\s(movz|movn|mul|ll|sc|teq|beql|bnel|ext|ins|seb|seh|madd|clz)\s' | sed 's/^/instructions a PlayStation lacks: /' || true
${X}objcopy -O binary /tmp/t.elf /tmp/t.bin
python3 -I - /tmp/t.bin /out/${OUT:-cubetest}.exe $(${X}nm /tmp/t.elf | awk '/ _start$/{print $1}') <<'PY'
import struct,sys
d=open(sys.argv[1],'rb').read(); d+=bytes(-len(d)%2048 + 8192); d+=bytes(-len(d)%2048)
h=bytearray(2048); h[:8]=b'PS-X EXE'; struct.pack_into('<4I',h,0x10,int(sys.argv[3],16)&0xffffffff,0,0x80010000,len(d)); struct.pack_into('<2I',h,0x30,0x801ffff0,0)
open(sys.argv[2],'wb').write(h+d); print(len(d),'bytes')
PY
