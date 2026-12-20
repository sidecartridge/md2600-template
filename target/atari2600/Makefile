# The 2600 programs, for PAL and NTSC. Runs on the host and calls the Atari
# 2600 toolkit's DASM through `vcs2600` (the cross tools live in the
# container, as the toolkit's demos do); python3 runs on the host.
#
#   make                 the PAL ROMs, the builds that must fail, and the RP's
#                        headers
#   make TV=NTSC         the same for NTSC (no headers)
#   make check           the ROMs and their checks on Gopher2600
#   make clean
#
# From vcs-rom-emulator (github.com/sidecartridge/vcs-rom-emulator)
# target/atari2600/Makefile at commit e8574f6. Cut: every ROM but the
# hand-over test ROM, with its rules and checks; the documents' check, which
# runs from the root's `make check`. Added: the check that the byte the
# firmware patches for the screen's colour is still the operand of
# `lda #COL_SCREEN` (rp/src/main.c's SCREEN_COLOUR_OFFSET).

# A recipe that fails deletes its target: a ROM assembled before a later step
# of its recipe failed would otherwise be taken as up to date by the next
# make, and its header rewritten from it.
.DELETE_ON_ERROR:

TV ?= PAL
VCS2600 ?= vcs2600
export VCS2600_NO_TTY := 1
export VCS2600_QUIET := 1

DASM_INCLUDES = -I/usr/local/share/dasm/machines/atari2600
ifeq ($(TV),NTSC)
TV_FLAGS = -DTV_NTSC=1
BDIR = build/ntsc
else ifeq ($(TV),PAL)
TV_FLAGS =
BDIR = build/pal
else
$(error TV must be PAL or NTSC)
endif

HAND_HEADER = ../../rp/src/include/hand_firmware.h
HANDROM_VARIANTS = go notgo read wait vector
HANDROM_go_FLAGS = -DGO=1
HANDROM_notgo_FLAGS = -DGO=2
HANDROM_read_FLAGS = -DGO=1 -DBREAK_READ=1
HANDROM_wait_FLAGS = -DGO=1 -DBREAK_WAIT=1
HANDROM_vector_FLAGS = -DGO=1 -DBREAK_VECTOR=1

.PHONY: all clean check
all: $(BDIR)/handrom.bin $(HANDROM_VARIANTS:%=$(BDIR)/handrom-%.bin) \
		$(if $(filter PAL,$(TV)),$(HAND_HEADER))

$(BDIR):
	mkdir -p $@

# The hand-over test ROM (src/handrom.asm): the ROM as a board would serve
# it, whose go word says "stay"; the same with "go" in the image, which
# leaves the cartridge through the routine of src/handover.inc and comes
# back through the reset vector; one whose go word is another value, which
# must stay; and three that tools/dev/handover_check.py must catch: a
# cartridge read while the routine is away, a wait of one pass, and a return
# through another vector (HANDROM_VARIANTS, above). The first is the ROM the
# firmware serves first: its header.
$(BDIR)/handrom.bin: src/handrom.asm src/handover.inc | $(BDIR)
	$(VCS2600) dasm src/handrom.asm $(DASM_INCLUDES) -Isrc $(TV_FLAGS) -f3 \
		-o$@ -l$(BDIR)/handrom.lst -s$(BDIR)/handrom.sym \
		> $(BDIR)/handrom.log || { cat $(BDIR)/handrom.log; exit 1; }

$(HAND_HEADER): $(BDIR)/handrom.bin firmware.py
	python3 firmware.py $< $@ hand_rom

$(BDIR)/handrom-%.bin: src/handrom.asm src/handover.inc | $(BDIR)
	$(VCS2600) dasm src/handrom.asm $(DASM_INCLUDES) -Isrc $(TV_FLAGS) \
		$(HANDROM_$*_FLAGS) -f3 -o$@ -l$(BDIR)/handrom-$*.lst \
		-s$(BDIR)/handrom-$*.sym > $(BDIR)/handrom-$*.log \
		|| { cat $(BDIR)/handrom-$*.log; exit 1; }

check: all
	python3 ../../tools/dev/handover_check.py agree $(BDIR)/handrom.sym
	! python3 ../../tools/dev/handover_check.py agree $(BDIR)/handrom-go.sym \
		> $(BDIR)/check-handrom-go-agree.txt
	grep -q 'the ROM is built with "go"' $(BDIR)/check-handrom-go-agree.txt
	grep -qE '^[[:space:]]+[0-9]+[[:space:]]+f04d[[:space:]]+a9 [0-9a-f]{2}[[:space:]]+lda[[:space:]]+#COL_SCREEN' $(BDIR)/handrom.lst \
		|| { echo "handrom: lda #COL_SCREEN is no longer at \$$F04D (rp/src/main.c's SCREEN_COLOUR_OFFSET)"; exit 1; }
	python3 ../../tools/dev/handover_check.py --tv $(TV) stay $(BDIR)/handrom.bin
	python3 ../../tools/dev/handover_check.py --tv $(TV) stay \
		$(BDIR)/handrom-notgo.bin
	python3 ../../tools/dev/handover_check.py --tv $(TV) go $(BDIR)/handrom-go.bin
	! python3 ../../tools/dev/handover_check.py --tv $(TV) go \
		$(BDIR)/handrom-read.bin > $(BDIR)/check-handrom-read.txt
	grep -q 'a cartridge read while away: 256' $(BDIR)/check-handrom-read.txt
	! python3 ../../tools/dev/handover_check.py --tv $(TV) go \
		$(BDIR)/handrom-wait.bin > $(BDIR)/check-handrom-wait.txt
	grep -q 'away 0 frames' $(BDIR)/check-handrom-wait.txt \
		&& ! grep -q 'while away' $(BDIR)/check-handrom-wait.txt
	! python3 ../../tools/dev/handover_check.py --tv $(TV) go \
		$(BDIR)/handrom-vector.bin > $(BDIR)/check-handrom-vector.txt
	grep -q 'the reset vector is not read' $(BDIR)/check-handrom-vector.txt
	@echo "check: the hand-over test ROM stays and goes as the contract says, and"
	@echo "       each build that must fail fails for its own reason ($(TV))"

clean:
	rm -rf build
