HH_RELEASE ?= 0.1-dev
GAME_HH := $(abspath $(dir $(lastword $(MAKEFILE_LIST))))
GAME_NAME := Pokemon Snap PAL
GAME_ELF := snap
GAME_TAG := snap
GAME_DEFS := -DF3DEX_GBI_2=1 -DPORT=1 -DSNAP=1 -DBUILD_VERSION=VERSION_I -DPORT_REAL_PTR_MIN=0x80000000u -DSNAP_PAL=1 -DQ64=1
EXTRA_CFLAGS += -DSNAP_REGION=$(REGION)
GAME_SKIP := hh_jmp.c hh_mp3.c
GAME_REC_INC = -I $(GAME_HH) -I $(HH)
include $(RUNTIME)/Makefile.common

selector: $(GAME_HH)/app/select.c $(GAME_HH)/profiles.h $(GAME_HH)/hh_glyph.c
	$(CC) $(MARCH) -std=gnu11 -O2 -Wall -D_FILE_OFFSET_BITS=64 $(SDL_CFLAGS) -I$(HH)/kit/platform -o $@ $< $(GAME_HH)/hh_glyph.c $(SDL_LIBS)
