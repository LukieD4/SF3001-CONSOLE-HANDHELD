"""apply.py TREE : lets pcsx4all's MIPS translator run inside a RetroArch core (a shared library), where nothing sits at an address known in advance."""
import sys
def edit(name, subs):
    p = sys.argv[1] + '/src/' + name; s = open(p, encoding='utf-8', newline='').read().replace('\r\n', '\n')
    for a, b, n in subs:
        assert s.count(a) == n, (name, s.count(a), a)
        s = s.replace(a, b)
    open(p, 'w', encoding='utf-8', newline='').write(s)
# library functions find their data through $t9: every call out of translated code fills it in
edit('recompiler/mips/mips_codegen.h', [('    write32(0x0c000000 | (((u32)(addr) & 0x0fffffff) >> 2));                   \\\n', '    write32(0x3c190000 | ((u32)(addr) >> 16));                                 \\\n    write32(0x37390000 | ((u32)(addr) & 0xffff));                              \\\n    write32(0x0c000000 | (((u32)(addr) & 0x0fffffff) >> 2));                   \\\n', 1)])
p = sys.argv[1] + '/src/recompiler/mips/recompiler.c'; s = open(p, encoding='utf-8', newline='').read().replace('\r\n', '\n')
def part(name, end, subs):
    global s
    a = s.index('\n__attribute__((noinline)) ' + name); b = s.index(end, a); t = s[a:b]
    for x, y in subs:
        assert t.count(x) == 1, (name, t.count(x), x)
        t = t.replace(x, y)
    s = s[:a] + t + s[b:]
call = [('"jal   %[psxBranchTest]                       \\n"', '"lw    $t9, f_off_test($sp)                   \\n"\n"jalr  $t9                                    \\n"'),
        ('"jal   %[recRecompile]                        \\n"', '"lw    $t9, f_off_make($sp)                   \\n"\n"jalr  $t9                                    \\n"'),
        ('"i" (&psxRegs)', '"r" (&psxRegs)'), ('"i" (&recRecompile)', '"r" (&recRecompile)'), ('"i" (&psxBranchTest)', '"r" (&psxBranchTest)')]
keep = '"sw    %[psxBranchTest], f_off_test($sp)       \\n"\n"sw    %[recRecompile], f_off_make($sp)        \\n"\n'
part('static void recExecute_indirect_return_mmap()', '\n}\n', call + [
     ('"la    $fp, %[psxRegs]                        \\n"\n', ''), ('".equ  frame_size,                  24        \\n"', '".equ  frame_size,                  40        \\n"\n".equ  f_off_test,                  24        \\n"\n".equ  f_off_make,                  28        \\n"'),
     ('"addiu $sp, $sp, -frame_size                  \\n"\n', '"addiu $sp, $sp, -frame_size                  \\n"\n' + keep + '"move  $fp, %[psxRegs]                        \\n"\n')])
part('static void recExecuteBlock(unsigned target_pc)', '\n}\n', call + [
     ('"la     $fp, %[psxRegs]                       \\n"\n', ''), ('".equ  frame_size,                  32        \\n"', '".equ  frame_size,                  48        \\n"\n".equ  f_off_test,                  32        \\n"\n".equ  f_off_make,                  36        \\n"\n".equ  f_off_lut,                   40        \\n"'),
     ('"sw    %[target_pc], f_off_target_pc($sp)     \\n"\n', '"sw    %[target_pc], f_off_target_pc($sp)     \\n"\n"sw    %[psxRecLUT], f_off_lut($sp)            \\n"\n' + keep + '"move  $fp, %[psxRegs]                        \\n"\n'),
     ('"lui   $t1, %%hi(%[psxRecLUT])                \\n"', '"lw    $t1, f_off_lut($sp)                    \\n"'), ('"lw    $t1, %%lo(%[psxRecLUT])($t1)           \\n"', '"lw    $t1, 0($t1)                            \\n"'), ('"i" (psxRecLUT)', '"r" (psxRecLUT)')])
# the three other loops are for a real BIOS or for no fixed memory: not used here
for n in ('void recExecute_indirect_return_lut()', 'static void recExecute_direct_return_lut()', 'static void recExecute_direct_return_mmap()'):
    a = s.index('\n__attribute__((noinline)) ' + n); b = s.index('{', a); c = s.index('\n}\n', b); s = s[:b] + '{ printf("pcsx4all: no fixed memory\\n"); abort();' + s[c:]
a = '	use_indirect_return_dispatch_loop = Config.HLE;'; assert s.count(a) == 1; s = s.replace(a, '')
open(p, 'w', encoding='utf-8', newline='').write(s)
# the per-frame hand-over is the wrapper's
edit('psxcommon.c', [('void EmuUpdate()', 'static __attribute__((unused)) void their_update()', 1)])
# translated code lies in the library's own data: it must be allowed to run there
edit('recompiler/mips/recompiler.c', [('__attribute__((aligned(4)));\n\nu32        *recMem;', '__attribute__((aligned(4096)));\n\nu32        *recMem;', 1),
     ('	recMem = (u32*)recMemBase;\n\n	// Init code buffer', '	recMem = (u32*)recMemBase; if (mprotect(recMemBase, RECMEM_SIZE, PROT_READ | PROT_WRITE | PROT_EXEC)) return -1;\n	if (((uptr)recMemBase ^ (uptr)recInit) >> 28 || ((uptr)recMemBase ^ (uptr)(recMemBase + RECMEM_SIZE)) >> 28) return -1;      /* jumps reach no further */\n\n	// Init code buffer', 1),
     ('#include "mem_mapping.h"\n', '#include <sys/mman.h>\n#include "mem_mapping.h"\n', 1)])
edit('misc.c', [('	int block = *((int*)b);', '	int block; memcpy(&block, b, 4);      /* not always at a round address */', 1)])
# ---- saved places
# The BIOS stand-in calls a game's handlers from C (softCall). A place saved in there has a return address only the running program understands: libretro.c waits until softcalls is 0 again
edit('psxbios.c', [('INLINE void softCall(u32 pc) {\n', 'int softcalls;      /* how many of these are running */\nINLINE void softCall(u32 pc) {\n	softcalls++;\n', 1), ('INLINE void softCall2(u32 pc) {\n	u32 sra = ra;\n', 'INLINE void softCall2(u32 pc) {\n	u32 sra = ra; softcalls++;\n', 1),
     ('	while (pc0 != 0x80001000) psxCpu->ExecuteBlock(0x80001000);\n', '	while (pc0 != 0x80001000) psxCpu->ExecuteBlock(0x80001000);\n	softcalls--;\n', 2),
     ('	bfreezel(&card_active_chan);\n', '	bfreezel(&card_active_chan);\n	bfreezepsxMptr(heap_end, u32); bfreezel(&heap_size); bfreezel(&interrupt_r26);      /* were forgotten: without them the game gets no memory after loading */\n', 1)])
# The clock starts at 0 after loading, the counters were saved by the old one
edit('psxevents.c', [('void psxEvqueueInitFromFreeze(void)\n{\n', 'u32 psxLoadedCycle;\nvoid psxEvqueueInitFromFreeze(void)\n{\n	psxLoadedCycle = psxRegs.cycle;\n', 1)])
edit('psxcounters.c', [('    u32 spuSyncCount = 0;\n', '    extern u32 psxLoadedCycle; u32 spuSyncCount = base_cycle;      /* the place is free: the part of a cycle left over */\n', 1),
     ('    if (mode == FREEZE_LOAD)\n        psxRcntInitFromFreeze();\n', '''    if (mode == FREEZE_LOAD)      /* saved in EmuUpdate(), in the middle of psxRcntUpdate(): what is left of that is done here */
    {
        u32 i, next;
        for (i = 0; i < CounterQuantity; i++) rcnts[i].cycleStart -= psxLoadedCycle;
        rcnts[3].cycleStart += rcnts[3].cycle; hsync_steps = HSyncTotal[Config.PsxType] - hSyncCount; next = VBlankStart - hSyncCount; if (next && next < hsync_steps) hsync_steps = next;
        base_cycle = (spuSyncCount & 0xfff) + hsync_steps * (Config.PsxType ? 8864320 : 8791293); rcnts[3].cycle = base_cycle >> 12; base_cycle &= 0xfff; psxRcntSet();
    }
''', 1)])
