#!/bin/bash
# Runs inside the sf3000-build container. /port = the port folder, /fw = good firmware copy (read-only), /out = result
set -e
export PATH=/opt/sdk/mipsel-buildroot-linux-gnu_sdk-buildroot/bin:$PATH; X=mips-mti-linux-gnu-
cd /tmp
${X}gcc -EL -mips32r2 -mno-abicalls -fno-pic -G0 -Os -Wall -Wextra -ffreestanding -fno-stack-protector -fno-asynchronous-unwind-tables -c /port/battery/battery.c -o b.o
${X}ld -EL -Ttext=0x4399e0 -e battery --defsym=draw=0x4067bc --defsym=bar_on_screen=0x406a48 --defsym=s=0x44ac70 --defsym=read=0x439930 --defsym=battery_fd=0x44a1d0 -o b.elf b.o
${X}size -A b.elf | grep -E '^\.(text|data|rodata|bss|sdata|sbss)' 
${X}objcopy -O binary -j .text b.elf b.bin
python3 -I /port/battery/patch.py /fw/rootfs/usr/bin/cubevol b.bin 0x$(${X}nm b.elf | awk '$3=="battery"{print $1}') /out/cubevol.v2   # then, on the PC: python port/battery/look.py build/battery/cubevol.v2 build/battery/cubevol
${X}objdump -d b.elf > /out/battery.dis
