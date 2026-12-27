/* config.h : how pcsx4all is built as a RetroArch core */
#define TMPFS_MIRRORING
#define TMPFS_DIR "/tmp"
#define XA_HACK
#define HW_SCALE
#define USE_GPULIB
#define GPU_UNAI
#define SPU_PCSXREARMED
#define PSXREC
#define SPU_UPDATE_FREQ_DEFAULT 2
#define FORCED_XA_UPDATES_DEFAULT 1
#define HAVE_LIBRETRO
#ifndef __ASSEMBLER__
#define INLINE static __inline__
#define asm __asm__ __volatile__
#endif
