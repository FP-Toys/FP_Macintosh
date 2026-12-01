NAME = umac
UMAC = umac_src
MUSASHI = $(UMAC)/external/Musashi
LTO ?= 0

# The Mac screen: 320x240 is exactly the phone screen, sharp, 1:1.
# 640x480 is shown 2:1 in 5 grays, or 1:1 around the cursor.
# The width must be a multiple of 32, and width * height / 8 < 64K.
DISP_WIDTH ?= 320
DISP_HEIGHT ?= 240
# Mac RAM in KB, 4096 is the most a Mac Plus has
MEMSIZE ?= 4096

APP_SRCS = umac_fp
CORE_APP_SRCS = setjmp mathstub
UMAC_SRCS = main via scc disc rom
M68K_SRCS = m68kcpu m68kops m68kdasm softfloat/softfloat

APP_OBJS1 = $(APP_SRCS:%=$(OBJDIR)/app/%.o)
APP_OBJS2 = $(CORE_APP_SRCS:%=$(OBJDIR)/app/%.o) \
	$(UMAC_SRCS:%=$(OBJDIR)/umac/%.o) $(M68K_SRCS:%=$(OBJDIR)/m68k/%.o)

include ../buildinc.make

CONF_CFLAGS = -DDISP_WIDTH=$(DISP_WIDTH) -DDISP_HEIGHT=$(DISP_HEIGHT) \
	-DUMAC_MEMSIZE=$(MEMSIZE) -DMUSASHI_CNF=\"../include/m68kconf.h\"
INC_CFLAGS = -Iinclude -I$(UMAC)/include -I$(MUSASHI)

APP_CFLAGS += -I$(SYSDIR) $(INC_CFLAGS) $(CONF_CFLAGS) -std=gnu99
APP_CFLAGS += -Wno-unused-parameter -Wno-sign-compare
# no NEON here, main() enables it for the emulator code
APP_CFLAGS += -mfpu=none

CORE_CFLAGS = $(INC_CFLAGS) $(CONF_CFLAGS) -include fp_board.h \
	-std=gnu99 -O2 -w

$(OBJDIR)/umac/%.o: $(UMAC)/src/%.c | objdir
	$(call compile_cc,$(CORE_CFLAGS))

$(OBJDIR)/m68k/%.o: $(MUSASHI)/%.c | objdir
	$(call compile_cc,$(CORE_CFLAGS))
