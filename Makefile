BLOCKSDS	?= /opt/wonderful/thirdparty/blocksds/core

NAME		:= dsi-music
GAME_TITLE	:= DSi Music
GAME_SUBTITLE	:= Plays your music folder
GAME_AUTHOR	:= Homebrew
GAME_ICON	:= icon.gif
SOURCEDIRS	:= source
# Damaged MP3s make the decoder's sums wrap around; that is fine, so allow it
CFLAGS		:= -fwrapv
ARM7ELF		:= build/arm7/arm7.elf

# Test build for emulators: the songs are packed inside the app
ifeq ($(TEST),1)
NAME		:= dsi-music-test
NITROFSDIR	:= tests/nitrofs
DEFINES		:= -DTEST_BUILD -DMUSIC_DIR='"nitro:/music"'
endif

include $(BLOCKSDS)/sys/default_makefiles/rom_arm9/Makefile

# The program for the second processor. See arm7/main.c
ARM7_FLAGS := -mthumb -mcpu=arm7tdmi -specs=$(BLOCKSDS)/sys/crts/ds_arm7.specs
$(ROM): $(ARM7ELF)
$(ARM7ELF): arm7/main.c Makefile
	@echo "  ARM7    $@"
	@$(MKDIR) -p $(@D)
	$(V)$(CC) $(ARM7_FLAGS) -std=gnu17 -Wall -O2 -ffunction-sections -fdata-sections -D__NDS__ -DARM7 \
		-I$(BLOCKSDS)/libs/libnds/include -o $@ $< \
		-L$(BLOCKSDS)/libs/libnds/lib -Wl,--start-group -lnds7 -lc -Wl,--end-group
