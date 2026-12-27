#!/usr/bin/env python3
"""Copy the SF3000 drivers into a RetroArch v1.22.2 tree and register them.
Usage: apply.py <retroarch-tree>   Stops if any expected text is missing."""
import shutil, sys
from pathlib import Path

here, tree = Path(__file__).resolve().parent, Path(sys.argv[1]).resolve()
for f in (here / 'files').rglob('*'):
    if f.is_file():
        dst = tree / f.relative_to(here / 'files')
        dst.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(f, dst)

def edit(path, old, new):
    p = tree / path
    s = p.read_text(encoding='utf-8', errors='surrogateescape')
    if s.count(old) != 1:
        sys.exit(f'{path}: expected exactly one match, found {s.count(old)}: {old[:70]!r}')
    p.write_text(s.replace(old, new), encoding='utf-8', errors='surrogateescape')

def before(path, old, new): edit(path, old, new + old)
def after(path, old, new):  edit(path, old, old + new)

C = 'configuration.c'
after(C, '   VIDEO_SDL_RS90,\n', '   VIDEO_SF3000,\n')
after(C, '   AUDIO_OSS,\n', '   AUDIO_SF3000,\n')
after(C, '   INPUT_SDL_DINGUX,\n', '   INPUT_SF3000,\n')
after(C, '   JOYPAD_SDL_DINGUX,\n', '   JOYPAD_SF3000,\n')
for kind, typ in (('VIDEO', 'video'), ('AUDIO', 'audio'), ('INPUT', 'input'), ('JOYPAD', 'joypad')):
    s = (tree / C).read_text(encoding='utf-8')
    line = f'static const enum {typ}_driver_enum {kind}_DEFAULT_DRIVER = '
    first = s.index(line)
    start = s.rindex('\n#if ', 0, first) + 1
    s = s[:start] + f'#if defined(HAVE_SF3000)\n{line}{kind}_SF3000;\n#el' + s[start + 1:]
    (tree / C).write_text(s, encoding='utf-8')
after(C, '      case VIDEO_SDL_RS90:\n         return "sdl_rs90";\n', '      case VIDEO_SF3000:\n         return "sf3000";\n')
after(C, '      case AUDIO_OSS:\n         return "oss";\n', '      case AUDIO_SF3000:\n         return "sf3000";\n')
after(C, '      case INPUT_SDL_DINGUX:\n         return "sdl_dingux";\n', '      case INPUT_SF3000:\n         return "sf3000";\n')
after(C, '      case JOYPAD_SDL_DINGUX:\n         return "sdl_dingux";\n', '      case JOYPAD_SF3000:\n         return "sf3000";\n')

def listed(path, old, sym):
    after(path, old, f'#ifdef HAVE_SF3000\n   &{sym},\n#endif\n')
listed('audio/audio_driver.c', 'audio_driver_t *audio_drivers[] = {\n', 'audio_sf3000')
I = 'input/input_driver.c'
before(I, '#if defined(DINGUX) && defined(HAVE_SDL_DINGUX)\n   &sdl_dingux_joypad,\n', '#ifdef HAVE_SF3000\n   &sf3000_joypad,\n#endif\n')
before(I, '#if defined(DINGUX) && defined(HAVE_SDL_DINGUX)\n   &input_sdl_dingux,\n', '#ifdef HAVE_SF3000\n   &input_sf3000,\n#endif\n')
before('gfx/video_driver.c', '#ifdef HAVE_SDL_DINGUX\n#if defined(RS90) || defined(MIYOO)\n   &video_sdl_rs90,\n', '#ifdef HAVE_SF3000\n   &video_sf3000,\n#endif\n')

after('gfx/video_driver.h', 'extern video_driver_t video_sdl_rs90;\n', 'extern video_driver_t video_sf3000;\n')
after('audio/audio_driver.h', 'extern audio_driver_t audio_oss;\n', 'extern audio_driver_t audio_sf3000;\n')
after('input/input_driver.h', 'extern input_driver_t input_sdl_dingux;\n', 'extern input_driver_t input_sf3000;\n')
after('input/input_driver.h', 'extern input_device_driver_t sdl_dingux_joypad;\n', 'extern input_device_driver_t sf3000_joypad;\n')

A = 'input/input_autodetect_builtin.c'
binds = ' \\\n'.join('DECL_BTN_EX(%s, %d, "%s")' % b for b in [
    ('a', 8, 'B'), ('b', 0, 'A'), ('x', 9, 'Y'), ('y', 1, 'X'), ('start', 3, 'Start'), ('select', 2, 'Select'),
    ('up', 4, 'D-Pad Up'), ('down', 5, 'D-Pad Down'), ('left', 6, 'D-Pad Left'), ('right', 7, 'D-Pad Right'),
    ('l', 10, 'L'), ('r', 11, 'R'), ('l2', 12, 'L2'), ('r2', 13, 'R2'), ('l3', 14, 'L3'), ('r3', 15, 'R3')])
before(A, '#if defined(DINGUX) && defined(HAVE_SDL_DINGUX)\n#define DINGUX_SDL_DEFAULT_BINDS',
       f'#ifdef HAVE_SF3000\n#define SF3000_DEFAULT_BINDS \\\n{binds}\n#endif\n\n')
before(A, '#if defined(DINGUX) && defined(HAVE_SDL_DINGUX)\n   DECL_AUTOCONF_DEVICE',
       '#ifdef HAVE_SF3000\n   DECL_AUTOCONF_DEVICE("SF3000 Buttons", "sf3000", SF3000_DEFAULT_BINDS),\n#endif\n')

before('Makefile.common', 'ifeq ($(DINGUX), 1)\n', '''ifeq ($(HAVE_SF3000), 1)
   DEF_FLAGS += -DHAVE_SF3000
   OBJ += gfx/drivers/sf3000_gfx.o \\
          audio/drivers/sf3000_audio.o \\
          input/drivers/sf3000_input.o \\
          input/drivers_joypad/sf3000_joypad.o \\
          record/drivers/sf3000_record.o \\
          achieve/achieve.o $(patsubst %,deps/rcheevos/src/%.o,rc_client rc_compat rc_util rapi/rc_api_common rapi/rc_api_info rapi/rc_api_runtime rapi/rc_api_user \\
             $(addprefix rcheevos/,alloc condition condset consoleinfo format lboard memref operand richpresence runtime runtime_progress trigger value))
   DEF_FLAGS += -DRC_DISABLE_LUA
   INCLUDE_DIRS += -Ideps/rcheevos/include
endif

''')

# A game set aside while the console's menu is on screen
after('retroarch.c', '   settings_t     *settings     = config_get_ptr();\n\n   video_driver_restore_cached(settings);\n', '#ifdef HAVE_SF3000\n   { extern int sf3000_ending; sf3000_ending = 1; }   /* the menu\'s background, not black */\n#endif\n')
after('runloop.c', 'int runloop_iterate(void)\n{\n', '#ifdef HAVE_SF3000\n   extern void sf3000_park_check(void);\n#endif\n')
before('runloop.c', '#ifdef HAVE_DISCORD\n   discord_state_t *discord_st            = discord_state_get_ptr();\n\n   if (discord_st->inited)\n   {\n      Discord_RunCallbacks();\n', '#ifdef HAVE_SF3000\n   sf3000_park_check();\n   current_time                           = cpu_features_get_time_usec();\n#endif\n')

# Achievements from the card (files/achieve)
L = 'runloop.c'
def hook(code): return f'#ifdef HAVE_SF3000\n   {code}\n#endif\n'
before(L, 'bool core_load_game(retro_ctx_load_content_info_t *load_info)\n{\n', '#ifdef HAVE_SF3000\n#include "achieve/achieve.h"\n#endif\n\n')
before(L, '#ifdef HAVE_GAME_AI\n      /* load models */\n', hook('   if (load_info && load_info->info) achieve_game(load_info->info->path, runloop_st->current_core.retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM), runloop_st->current_core.retro_get_memory_size(RETRO_MEMORY_SYSTEM_RAM));'))
after(L, '   current_core->retro_run();\n', hook('achieve_frame();'))
after(L, '   runloop_st->current_core.retro_reset();\n', hook('achieve_reset();'))
after(L, '   if (!info || !runloop_st->current_core.retro_unserialize(info->data_const, info->size))\n      return false;\n', hook('achieve_jumped();'))
before(L, '      runloop_st->current_core.retro_unload_game();\n', hook('   { extern void achieve_close(void); achieve_close(); }'))

# Video recorder
R = 'record/record_driver.c'
after(R, '#include "drivers/record_wav.h"\n', '#ifdef HAVE_SF3000\nextern const record_driver_t record_sf3000;\n#endif\n')
before(R, '   &record_wav,\n', '#ifdef HAVE_SF3000\n   &record_sf3000,\n#endif\n')

# Build file: start from the Miyoo one (another small, GPU-less handheld)
m = (tree / 'Makefile.miyoo').read_text(encoding='utf-8')
tail = m[m.index('OBJDIR_BASE := obj-unix'):]
head = m[m.index('PACKAGE_NAME = retroarch'):m.index('OS = Linux')]
drop = ('MIYOO', 'DINGUX', 'HAVE_ALSA', 'HAVE_SDL_DINGUX', 'HAVE_GDI', 'HAVE_OPENDINGUX_FBDEV')
head = '\n'.join(l for l in head.splitlines() if l.split('=')[0].strip() not in drop)
(tree / 'Makefile.sf3000').write_text(f'''# RetroArch for the SF3000 (HiChip HC16xx, MIPS 74Kc, no GPU). Generated by port/apply.py
CROSS ?= mips-mti-linux-gnu-
CC     = $(CROSS)gcc
CXX    = $(CROSS)g++
STRIP  = $(CROSS)strip

{head}
HAVE_SF3000 = 1

OS = Linux
TARGET = retroarch
OBJ :=
LINK := $(CXX)
DEF_FLAGS := -mips32r2 -mtune=74kc -fomit-frame-pointer -ffunction-sections -fdata-sections
DEF_FLAGS += -I. -Ideps -Ideps/stb -MMD -Wall -Wno-unused-variable -D_GNU_SOURCE
LIBS := -ldl -lrt -lm -pthread
CFLAGS := -std=gnu99
CXXFLAGS := -fno-exceptions -fno-rtti -std=c++11 -D__STDC_CONSTANT_MACROS
ASFLAGS :=
# Loaded high up, so that the PlayStation core can have the low addresses it wants
LDFLAGS := -Wl,--gc-sections -rdynamic -Wl,-Ttext-segment=0x60000000
INCLUDE_DIRS =
LIBRARY_DIRS =
DEFINES := -DRARCH_INTERNAL -D_FILE_OFFSET_BITS=64 -UHAVE_STATIC_DUMMY
DEFINES += -DHAVE_C99=1 -DHAVE_CXX=1
DEFINES += -DHAVE_GETOPT_LONG=1 -DHAVE_STRCASESTR=1 -DHAVE_DYNAMIC=1
DEFINES += -DHAVE_FILTERS_BUILTIN
MMAP_LIBS = -lc

''' + tail.replace('LDFLAGS += $(CFLAGS) $(CXXFLAGS) $(DEF_FLAGS)', 'LDFLAGS += -mips32r2'), encoding='utf-8')
print('SF3000 port applied to', tree)
