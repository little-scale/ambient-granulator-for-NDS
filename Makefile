# Reproducible Nintendo DS diagnostic ROM built with BlocksDS.

NAME := nds_granulator
GAME_TITLE := Ambient Granulator
GAME_SUBTITLE := for Nintendo DS
GAME_AUTHOR := Local homebrew

SOURCEDIRS := source
NITROFSDIR := assets

# Package as strict NTR/DS-only software. Current BlocksDS ARM7 runtimes also
# contain optional TWL stubs, which otherwise make ndstool mark the ROM as
# DSi-enhanced (unit code 2). Some older R4 kernels hang at "Loading..." when
# launching DSi-enhanced homebrew even though the NTR binaries are compatible.
# BlocksDS supplies its own NitroFS arguments when NITROFSDIR is enabled. The
# override keeps both those arguments and the strict NTR/DS-only unit code.
override NDSTOOL_ARGS := -d $(NITROFSDIR) -uc 0

ARM7ELF := $(BLOCKSDS)/sys/arm7/main_core/arm7_dswifi_maxmod.elf

LIBS := -lmm9 -ldswifi9 -lnds9
LIBDIRS := $(BLOCKSDS)/libs/maxmod \
           $(BLOCKSDS)/libs/dswifi \
           $(BLOCKSDS)/libs/libnds

include $(BLOCKSDS)/sys/default_makefiles/rom_arm9/Makefile

# Track the bank file itself. Directory timestamps are not reliable on every
# Docker-mounted filesystem, especially when switching between bank capacities.
$(ROM): assets/sample_bank.bin
