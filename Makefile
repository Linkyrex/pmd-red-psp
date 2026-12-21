# Pokemon Mystery Dungeon: Red Rescue Team for PSP.
#
#   tools/bootstrap.sh     pret/pmd-red at the pinned commit, with patches/pmd-red.patch
#   make upstream          pret's tools and data objects (needs build/upstream/baserom.gba:
#                          your ROM, or 32 MiB of zeros, see docs/BUILDING.md)
#   make                   build/pbp/{EBOOT.PBP,buttons.prx,game.dat}, without the ROM's data:
#                          it is read from the player's .gba at start
#   make PERSONAL=1        the same with the ROM's data in game.dat (never share it)
#   make romdata-list      (with the real ROM) remake tools/romdata.list.xz after game changes
#   make TEST=1            test build (button scripts, picture comparison), see docs/TESTING.md
comma    := ,
ROOT     := $(CURDIR)
UPSTREAM ?= $(ROOT)/build/upstream
OUT      ?= $(ROOT)/build
OBJ      := $(OUT)/game
CC       := psp-gcc

PREPROC  := $(UPSTREAM)/tools/preproc/preproc
CHARMAP  := $(UPSTREAM)/charmap.txt

# As the ARM compiler does it: chars are unsigned, enums as small as their
# values allow. No traps on division by zero (the GBA has none).
ABI      := -G0 -funsigned-char -fshort-enums -mno-check-zero-division
OPT      := -O2 -g -fno-strict-aliasing -fwrapv -fno-common -ffunction-sections -w
DEFS     := -DMODERN=1 -DPLATFORM_3DS -DPLATFORM_PSP
INC      := -iquote $(UPSTREAM)/include -iquote port/decomp
GAME_CPP := $(INC) -Wno-trigraphs $(DEFS) -fshort-enums -funsigned-char
UB       ?=
GAME_CFLAGS := $(ABI) $(OPT) $(if $(UB),-fsanitize=shift-exponent$(comma)integer-divide-by-zero)

C_ALL    := $(wildcard $(UPSTREAM)/src/*.c $(UPSTREAM)/src/*/*.c $(UPSTREAM)/src/*/*/*.c)
C_SRCS   := $(filter-out %.inc.c $(UPSTREAM)/src/libisagbprn.c,$(C_ALL))
GAME_OBJS := $(patsubst $(UPSTREAM)/src/%.c,$(OBJ)/%.o,$(C_SRCS))
# Tables that the game reads past the end of, into the next one: source order, one section
DATA_C_OBJS := $(filter $(OBJ)/data/%,$(GAME_OBJS))
$(filter-out $(DATA_C_OBJS),$(GAME_OBJS)): SECT := -fdata-sections
$(DATA_C_OBJS): SECT := -fno-toplevel-reorder

# Data and songs: ARM objects (pret's data, the songs assembled for ARM), relabelled as MIPS
ARM_OBJ  := $(OUT)/arm
ARM_PREFIX ?= arm-none-eabi-
UP_BUILD := $(UPSTREAM)/build/pmd_red_modern
ARM_DATA := $(patsubst $(UP_BUILD)/data/%.o,$(ARM_OBJ)/data/%.o,$(wildcard $(UP_BUILD)/data/*.o)) \
            $(patsubst $(UPSTREAM)/sound/songs/%.s,$(ARM_OBJ)/songs/%.o,$(wildcard $(UPSTREAM)/sound/songs/*.s))
DATA_OBJS := $(patsubst $(ARM_OBJ)/%.o,$(OBJ)/%.arm.o,$(ARM_DATA))

.PHONY: objects game data
objects: game data
game: $(GAME_OBJS)
data: $(DATA_OBJS)

$(OBJ)/%.o: $(UPSTREAM)/src/%.c $(ROOT)/tools/struct_align.pl $(ROOT)/Makefile
	@mkdir -p $(@D)
	@$(CC) -E $(GAME_CPP) -fmacro-prefix-map=$(UPSTREAM)/= -MMD -MP -MT $@ -MF $(OBJ)/$*.d $< | perl -0777p $(ROOT)/tools/struct_align.pl > $(OBJ)/$*.i
	@# preproc reads INCBIN files relative to the upstream tree
	@set -o pipefail; cd $(UPSTREAM) && $(PREPROC) $(OBJ)/$*.i $(CHARMAP) | $(CC) $(GAME_CFLAGS) $(SECT) $(EXTRA) -x cpp-output -c - -o $@
	@rm -f $(OBJ)/$*.i
	@echo "  CC   $*.c"

# Some data files switch sections without an .align: all of them aligned to 4
$(ARM_OBJ)/data/%.o: $(UP_BUILD)/data/%.o
	@mkdir -p $(@D)
	@$(ARM_PREFIX)objcopy --set-section-alignment .rodata=4 --set-section-alignment .data=4 \
		--set-section-alignment .bss=4 $< $@
# Songs with self-relative jump targets (tools/port_song.py; m4a_driver.c adds the address back)
$(ARM_OBJ)/songs/%.o: $(UPSTREAM)/sound/songs/%.s $(ROOT)/tools/port_song.py
	@mkdir -p $(@D)
	@python3 $(ROOT)/tools/port_song.py $< $(ARM_OBJ)/songs/$*.port.s
	@$(ARM_PREFIX)gcc -E -x assembler-with-cpp -iquote $(UPSTREAM)/include -Wno-trigraphs -DMODERN=1 $(ARM_OBJ)/songs/$*.port.s -o $(ARM_OBJ)/songs/$*.i.s
	@cd $(UPSTREAM) && $(ARM_PREFIX)as -mcpu=arm7tdmi --defsym MODERN=1 -o $@ $(ARM_OBJ)/songs/$*.i.s
	@rm -f $(ARM_OBJ)/songs/$*.port.s $(ARM_OBJ)/songs/$*.i.s

$(OBJ)/%.arm.o: $(ARM_OBJ)/%.o $(ROOT)/tools/arm2mips.py
	@mkdir -p $(@D)
	@python3 $(ROOT)/tools/arm2mips.py $< $@

SHELL := /bin/bash
-include $(GAME_OBJS:.o=.d)

# ---------------------------------------------------------------------------
# Platform core, PSP side, program
VERSION  := $(shell cat $(ROOT)/VERSION)
TEST     ?=
PSPDEV   ?= /opt/pspdev
SDK      := $(PSPDEV)/psp/sdk
BIN      := $(OUT)/pbp
CORE_CFLAGS := $(ABI) -O2 -g -Wall -Wno-unused-parameter -fwrapv -fno-strict-aliasing -ffunction-sections -fdata-sections
CORE_C   := romdata romdata_none frame ppu gpulist bgcache dma save cgb music
CORE_GAME_C := sound options subscreen
NDS_C    := $(notdir $(basename $(wildcard port/ndsmusic/*.c)))
PSP_C    := psp_main psp_ge psp_audio settings overlay xbrz
CORE_OBJS := $(CORE_C:%=$(OUT)/core/%.o) $(CORE_GAME_C:%=$(OUT)/core/%.o) $(NDS_C:%=$(OUT)/core/nds_%.o) \
             $(PSP_C:%=$(OUT)/psp/%.o) $(OUT)/psp/m4a_driver.o $(OUT)/psp/psp_game.o $(if $(TEST),$(OUT)/psp/bot.o) $(if $(UB),$(OUT)/psp/test_ub.o)

.PHONY: all
.DEFAULT_GOAL := all
all: $(BIN)/EBOOT.PBP

$(CORE_C:%=$(OUT)/core/%.o): $(OUT)/core/%.o: port/core/%.c Makefile
	@mkdir -p $(@D)
	@$(CC) $(CORE_CFLAGS) -DPLATFORM_PSP -fshort-enums -MMD -c $< -o $@
	@echo "  CC   core/$*.c"
$(NDS_C:%=$(OUT)/core/nds_%.o): $(OUT)/core/nds_%.o: port/ndsmusic/%.c Makefile
	@mkdir -p $(@D)
	@$(CC) $(CORE_CFLAGS) -std=gnu11 -w -MMD -c $< -o $@
	@echo "  CC   ndsmusic/$*.c"
# These read the game's structures: built like game code
define GAMELIKE
	@mkdir -p $(@D)
	@$(CC) -E $(GAME_CPP) -Iport/core -MMD -MP -MT $@ -MF $(@:.o=.d) $< | perl -0777p $(ROOT)/tools/struct_align.pl > $(@:.o=.i)
	@$(CC) $(GAME_CFLAGS) -fdata-sections -x cpp-output -c $(@:.o=.i) -o $@
	@echo "  CC   $(notdir $<)"
endef
$(CORE_GAME_C:%=$(OUT)/core/%.o): $(OUT)/core/%.o: port/core/%.c Makefile
	$(GAMELIKE)
$(OUT)/psp/m4a_driver.o $(OUT)/psp/psp_game.o: $(OUT)/psp/%.o: psp/source/%.c Makefile
	$(GAMELIKE)
$(OUT)/psp/bot.o: port/harness/bot.c Makefile
	$(GAMELIKE)
$(PSP_C:%=$(OUT)/psp/%.o) $(OUT)/psp/test_ub.o: $(OUT)/psp/%.o: psp/source/%.c Makefile
	@mkdir -p $(@D)
	@$(CC) $(ABI) -fno-short-enums $(if $(filter xbrz,$*),-O3,-O2) -g -Wall -ffunction-sections -fdata-sections -fno-strict-aliasing $(if $(TEST),-DPMD_TEST) \
		-DPMD_VERSION='"$(VERSION)"' -I$(SDK)/include -I$(ROOT) -MMD -c $< -o $@
	@echo "  CC   $<"

# Menu art: ICON0.PNG (144x80) and PIC1.PNG (480x272); ART=<folder> for your own
ART      ?= $(ROOT)/psp/art
ICON     := $(or $(wildcard $(ART)/ICON0.PNG),NULL)
BACK     := $(or $(wildcard $(ART)/PIC1.PNG),NULL)
LIBS := -lpspdebug -lpspfpu -lpspgu -lpspge -lpspdisplay -lpspctrl -lpsppower -lpspaudio -lpsprtc -lpsputility -lm
# The ROM's data: every stretch of the game's objects that is the ROM's own bytes
# (tools/romdata.list.xz: where, no data) is zeroed, and read back from the
# player's ROM at start (port/core/romdata.c)
ROMDATA_LIST := tools/romdata.list.xz
SCRUB_IN := $(GAME_OBJS) $(DATA_OBJS)
SCRUB    := $(OUT)/scrub
PERSONAL ?=
LINK_GAME := $(if $(PERSONAL),$(SCRUB_IN),$(patsubst $(OBJ)/%,$(SCRUB)/game/%,$(SCRUB_IN)) $(SCRUB)/romdata_table.o)
LINK = $(CC) -G0 -T psp/psp.ld -Lport -L$(SDK)/lib -Wl,--gc-sections -Wl,--no-warn-rwx-segments
$(SCRUB)/.done: $(SCRUB_IN) $(ROMDATA_LIST) tools/rom_scrub.py
	@rm -rf $(SCRUB); mkdir -p $(SCRUB)
	@python3 tools/rom_scrub.py --from-list $(ROMDATA_LIST) $(SCRUB)/game $(SCRUB)/runs.txt \
		--strip $(OBJ) --objcopy psp-objcopy --keep-rodata $(SCRUB_IN)
	@# the program only says that it needs romdata.bin (made after the link: tools/romdata_bin.py)
	@printf '.section .rodata.port_romdata,"a"\n.balign 4\n.global gPortRomDataCount\ngPortRomDataCount: .4byte 1\n' > $(SCRUB)/romdata_table.s
	@$(CC) -c -x assembler $(SCRUB)/romdata_table.s -o $(SCRUB)/romdata_table.o
	@touch $@
$(patsubst $(OBJ)/%,$(SCRUB)/game/%,$(SCRUB_IN)) $(SCRUB)/romdata_table.o: $(SCRUB)/.done ;
.PHONY: romdata-list upstream
romdata-list: $(SCRUB_IN)
	python3 tools/rom_scrub.py --list $(OUT)/romdata.list $(UPSTREAM)/baserom.gba --strip $(OBJ) --upstream $(UPSTREAM) $(SCRUB_IN)
	xz -9e -T0 -c $(OUT)/romdata.list > $(ROMDATA_LIST)
upstream:
	@# pret's own link fails on the patched C: only its tools and data objects are needed
	@mkdir -p $(OUT)
	-$(MAKE) -C $(UPSTREAM) modern -k > $(OUT)/upstream.log 2>&1
	@ls $(UP_BUILD)/data/*.o | wc -l | xargs echo "data objects:"

$(OUT)/pmd.elf: $(LINK_GAME) $(CORE_OBJS) psp/psp.ld
	@echo $(CORE_OBJS) $(LINK_GAME) > $(OUT)/objs.rsp
	@$(LINK) -Wl,-Map,$(OUT)/pmd.map -o $@ @$(OUT)/objs.rsp $(LIBS)
	@psp-fixup-imports $@
	@echo "  LD   $@"
# buttons.prx: kernel module that reads the music-note button
$(BIN)/buttons.prx: psp/buttons/buttons.c psp/buttons/buttons.h psp/buttons/exports.exp Makefile
	@mkdir -p $(BIN) $(OUT)/buttons
	@psp-build-exports -b psp/buttons/exports.exp > $(OUT)/buttons/exports.c
	@for f in psp/buttons/buttons.c $(OUT)/buttons/exports.c; do \
		$(CC) -I$(SDK)/include -DPSP -D_PSP_FW_VERSION=600 -O2 -G0 -mno-abicalls -fno-pic -c $$f -o $(OUT)/buttons/$$(basename $$f .c).o || exit 1; done
	@$(CC) -L$(SDK)/lib -Wl,-zmax-page-size=128 -Wl,-q,-T$(SDK)/lib/linkfile.prx -nostartfiles $(OUT)/buttons/buttons.o $(OUT)/buttons/exports.o \
		-o $(OUT)/buttons/buttons.elf -nostdlib -lpspmodinfo -lpspctrl_driver -lpspkernel
	@psp-fixup-imports $(OUT)/buttons/buttons.elf
	@psp-prxgen $(OUT)/buttons/buttons.elf $@
	@echo "  PRX  $@"
$(BIN)/EBOOT.PBP: $(OUT)/pmd.elf tools/split_data.py tools/romdata_bin.py $(BIN)/buttons.prx
	@mkdir -p $(BIN)
	@rm -f $(BIN)/romdata.bin
	@$(if $(PERSONAL),,python3 tools/romdata_bin.py $< $(SCRUB)/runs.txt $(BIN)/romdata.bin)
	@psp-strip $< -o $(OUT)/stripped.elf
	@python3 tools/split_data.py $(OUT)/stripped.elf $(OUT)/program.elf $(BIN)/game.dat
	@mksfoex -d MEMSIZE=1 "Pokemon Mystery Dungeon Red" $(OUT)/PARAM.SFO
	@pack-pbp $@ $(OUT)/PARAM.SFO $(ICON) NULL NULL $(BACK) NULL $(OUT)/program.elf NULL > /dev/null
	@ls -l $(BIN)
-include $(CORE_OBJS:.o=.d)
.SECONDARY:
