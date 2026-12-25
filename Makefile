BLOCKSDS	?= /opt/wonderful/thirdparty/blocksds/core

NAME		:= dsi-music
GAME_TITLE	:= DSi Music
GAME_SUBTITLE	:= Plays your music folder
GAME_AUTHOR	:= Homebrew
GAME_ICON	:= icon.gif
SOURCEDIRS	:= source
# Damaged MP3s make the decoder's sums wrap around; that is fine, so allow it
CFLAGS		:= -fwrapv
ARM7ELF		:= $(BLOCKSDS)/sys/arm7/main_core/arm7_minimal.elf

# Test build for emulators: the songs are packed inside the app
ifeq ($(TEST),1)
NAME		:= dsi-music-test
NITROFSDIR	:= tests/nitrofs
DEFINES		:= -DTEST_BUILD -DMUSIC_DIR='"nitro:/music"'
endif

include $(BLOCKSDS)/sys/default_makefiles/rom_arm9/Makefile
