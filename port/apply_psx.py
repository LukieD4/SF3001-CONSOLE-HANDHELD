"""apply_psx.py TREE : make PCSX ReARMed's fast memory layout work on kernels without memfd_create (falls back to SysV shared memory)."""
import sys
p = sys.argv[1] + '/libpcsxcore/lightrec/mem.c'; s = open(p).read()
def sub(a, b):
    global s
    assert s.count(a) == 1, a
    s = s.replace(a, b)
sub('int lightrec_init_mmap(void)\n{', '''/* SF3000: PlayStation memory at address 0, the layout Lightrec is fastest with. Needs
 * a frontend that is loaded high up. Uses an unnamed file in memory for the mirrors. */
static int lightrec_low_ram(void)
{
	char name[] = "/tmp/psxramXXXXXX", line[128];
	unsigned long first = 0;
	unsigned int j;
	int fd;
	FILE *f = fopen("/proc/self/maps", "r");

	if (!f)
		return -EINVAL;
	if (fgets(line, sizeof(line), f))
		first = strtoul(line, NULL, 16);
	fclose(f);
	if (first < 0x800000ul + CODE_BUFFER_SIZE)
		return -EBUSY;

	fd = mkstemp(name);
	if (fd < 0)
		return -errno;
	unlink(name);
	if (ftruncate(fd, 0x200000) < 0) {
		close(fd);
		return -ENOMEM;
	}
	for (j = 0; j < 4; j++)
		if (mmap((void *)(uintptr_t)(j * 0x200000), 0x200000, PROT_READ | PROT_WRITE,
			 MAP_SHARED | MAP_FIXED, fd, 0) == MAP_FAILED)
			break;
	close(fd);
	if (j < 4) {
		printf("lightrec: low memory refused (%d)\\n", errno);
		while (j-- > 0)
			munmap((void *)(uintptr_t)(j * 0x200000), 0x200000);
		return -EINVAL;
	}
	psxRegs.ptrs.psxM = (u8 *)0;
	printf("lightrec: RAM at address 0\\n");
	return 0;
}

/* SF3000: the same four mirrors through SysV shared memory */
static int lightrec_shm_ram(void)
{
	unsigned int i, j;
	int err = -EINVAL, id = shmget(IPC_PRIVATE, 0x200000, IPC_CREAT | 0600);

	if (id < 0)
		return -errno;
	/* starts at 1: address 0 means "anywhere" to shmat */
	for (i = 1; i < ARRAY_SIZE(supported_io_bases) && err; i++) {
		uintptr_t base = supported_io_bases[i];
		/* reserve the range first, so replacing it cannot hit anything else */
		void *res = mmap((void *)base, 0x800000, PROT_NONE,
				 MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);

		if (res == MAP_FAILED)
			continue;
		for (j = 0; res == (void *)base && j < 4; j++)
			if (shmat(id, (void *)(base + j * 0x200000), SHM_REMAP) == (void *)-1)
				break;
		if (res == (void *)base && j == 4) {
			psxRegs.ptrs.psxM = (u8 *)base;
			err = 0;
			printf("lightrec: RAM in shared memory at 0x%" PRIxPTR "\\n", base);
		} else {
			munmap(res, 0x800000);
		}
	}
	shmctl(id, IPC_RMID, NULL); /* freed once detached, even after a crash */
	ram_is_shm = !err;
	return err;
}

static void lightrec_unmap_ram(void)
{
	unsigned int i;

	for (i = 0; i < 4; i++) {
		void *p = (void *)((uintptr_t)psxRegs.ptrs.psxM + i * 0x200000);
		if (ram_is_shm)
			shmdt(p);
		else
			munmap(p, 0x200000);
	}
}

int lightrec_init_mmap(void)
{''')
sub('static int lightrec_mmap_ram(bool hugetlb)', 'static bool ram_is_shm;\n\nstatic int lightrec_mmap_ram(bool hugetlb)')
sub('		SysMessage("Failed to create memfd: %d", errno);\n		err = -errno;\n', '		err = -errno;\n')
sub('int lightrec_init_mmap(void)\n{\n	unsigned int i;\n', 'int lightrec_init_mmap(void)\n{\n')
sub('	int err = lightrec_mmap_ram(true);\n', '	int err;\n\n	ram_is_shm = false;\n	err = lightrec_mmap_ram(true);\n')
sub('		err = lightrec_mmap_ram(false);\n', '		err = lightrec_mmap_ram(false);\n		if (err)\n			err = lightrec_low_ram();\n		if (err)\n			err = lightrec_shm_ram();\n')
loop = '	for (i = 0; i < 4; i++)\n		munmap((void *)((uintptr_t)psxRegs.ptrs.psxM + i * 0x200000), 0x200000);\n'
assert s.count(loop) == 2
s = s.replace(loop, '	lightrec_unmap_ram();\n')
sub('void lightrec_free_mmap(void)\n{\n	unsigned int i;\n\n', 'void lightrec_free_mmap(void)\n{\n')
open(p, 'w', newline='\n').write(s); print('memory fallback added')

# Two faults in the code translator (GNU lightning) that TreeFrogUI's authors found on a real SF3000
p = sys.argv[1] + '/deps/lightning/lib/jit_mips.c'; s = open(p).read()
# 1. new code was not made visible to the processor: write back the data cache and refresh the instruction cache
sub('    _flush_cache((void *)f, t - f, ICACHE);\n', """    _flush_cache((void *)f, t - f, BCACHE);
    {
	jit_word_t line;
	for (line = f; line < t; line += 32)
	    __asm__ volatile ("synci 0(%0)" : : "r" (line));
	__asm__ volatile ("sync");
    }
""")
# 2. a held-back instruction survived when a function was started over
sub('		    patch_alist(1);\n		    goto restart_function;', '		    patch_alist(1);\n		    _jitc->inst.pend = 0;\n		    goto restart_function;')
open(p, 'w', newline='\n').write(s); print('translator fixes added')

# "Skip every 2nd line" draws half the lines but showed the skipped ones as rubbish. Leave them out of the picture instead: the screen stretches it back.
p = sys.argv[1] + '/frontend/libretro.c'; s = open(p, encoding='utf8').read()
sub('static void vout_set_mode(int w, int h, int raw_w, int raw_h, int bpp)\n{\n', '''static int vout_half, vout_last[5];
static void vout_set_mode(int w, int h, int raw_w, int raw_h, int bpp)
{
   vout_last[0] = w; vout_last[1] = h; vout_last[2] = raw_w; vout_last[3] = raw_h; vout_last[4] = bpp;
   /* films (24-bit) are not drawn by the GPU, so they stay whole */
   vout_half = pl_rearmed_cbs.gpu_unai.ilace_force && bpp == 16 && h >= 160;
''')
sub('''         vout_height = h / 2;
   }
''', '''         vout_height = h / 2;
   }
   if (vout_half)
      vout_height = h / 2;
''')
sub('   if (h >= vout_height * 3 / 2) {\n      sstride = 4096;\n', '   if (vout_half)\n      y /= 2;\n   if (vout_half || h >= vout_height * 3 / 2) {\n      sstride = 4096;\n')
sub('   h = min(h, vout_height);\n', '   h = min(h, vout_height - (vout_half ? y : 0));\n')
sub('         pl_rearmed_cbs.gpu_unai.ilace_force = 1;\n   }\n', '''         pl_rearmed_cbs.gpu_unai.ilace_force = 1;
   }
   if (in_flight && vout_last[0] && !!vout_half != !!(pl_rearmed_cbs.gpu_unai.ilace_force && vout_last[4] == 16 && vout_last[1] >= 160))
      vout_set_mode(vout_last[0], vout_last[1], vout_last[2], vout_last[3], vout_last[4]);
''')
open(p, 'w', encoding='utf8', newline='\n').write(s)
p = sys.argv[1] + '/plugins/gpulib/vout_pl.c'; s = open(p, encoding='utf8').read()
sub('  if (h > 256 && gpu->state.downscale_enable && (src_y & 1))\n', '  if (((h > 256 && gpu->state.downscale_enable) || cbs->gpu_unai.ilace_force) && bpp == 16 && (src_y & 1))\n')
open(p, 'w', encoding='utf8', newline='\n').write(s)
p = sys.argv[1] + '/plugins/gpu_unai/gpulib_if.cpp'; s = open(p, encoding='utf8').read()
sub('  gpu_unai.config.ilace_force   = cbs->gpu_unai.ilace_force;\n', '  gpu_unai.config.ilace_force   = cbs->gpu_unai.ilace_force;\n  gpu_unai.inn.ilace_mask = gpu_unai.config.ilace_force | (cbs->scale_hires && (gpu.status & PSX_GPU_STATUS_INTERLACE));\n')
open(p, 'w', encoding='utf8', newline='\n').write(s); print('half-height drawing added')
