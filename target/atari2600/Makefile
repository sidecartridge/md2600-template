# The 2600 programs, for PAL and NTSC. Runs on the host and calls the Atari
# 2600 toolkit's DASM through `vcs2600` (the cross tools live in the
# container, as the toolkit's demos do); python3 runs on the host.
#
#   make                 the PAL ROMs, the builds that must fail, and the RP's
#                        PAL headers
#   make TV=NTSC         the same for NTSC, with the RP's NTSC headers: the
#                        firmware links both sets and serves the console's
#   make check           the ROMs and their checks on emuMD2600's Stella
#   make clean
#
# From vcs-rom-emulator (github.com/sidecartridge/vcs-rom-emulator)
# target/atari2600/Makefile at commit e8574f6. Cut: every ROM but the
# hand-over test ROM, with its rules and checks; the documents' check, which
# runs from the root's `make check`. Added: the check that the byte the
# firmware patches for the screen's colour is still the operand of
# `lda #COL_SCREEN` (rp/src/main.c's SCREEN_COLOUR_OFFSET), and the ROM with
# the other standard's VBLANK timer, which must fail on its line count; the
# mark page's check and its faults (tools/dev/markpage_check.py); the demos'
# ROMs, this repository's own, and their checks. Changed: the
# NTSC build writes its own headers too (hand_ntsc_firmware.h), so one image
# holds both sets; the toolkit's image is pinned to a version, not `latest`.

# A recipe that fails deletes its target: a ROM assembled before a later step
# of its recipe failed would otherwise be taken as up to date by the next
# make, and its header rewritten from it.
.DELETE_ON_ERROR:

TV ?= PAL
VCS2600 ?= vcs2600
# The toolkit's image every ROM is assembled with: a known DASM, not whatever
# `latest` points at.
export VCS2600_IMAGE_TAG ?= 1.0.0
export VCS2600_NO_TTY := 1
export VCS2600_QUIET := 1

DASM_INCLUDES = -I/usr/local/share/dasm/machines/atari2600
ifeq ($(TV),NTSC)
TV_FLAGS = -DTV_NTSC=1
BDIR = build/ntsc
HAND_HEADER = ../../rp/src/include/hand_ntsc_firmware.h
CAPTURE_HEADER = ../../rp/src/include/capture_ntsc_firmware.h
CAPTURE_NAME = capture_ntsc_rom
INPUT_HEADER = ../../rp/src/include/input_ntsc_firmware.h
INPUT_NAME = input_ntsc_rom
BANKS_HEADER = ../../rp/src/include/banks_ntsc_firmware.h
BANKS_NAME = banks_ntsc_rom
HAND_NAME = hand_ntsc_rom
OTHER_VBLANK_TIM = 52
OTHER_TIMER_LINES = 270
else ifeq ($(TV),PAL)
TV_FLAGS =
BDIR = build/pal
HAND_HEADER = ../../rp/src/include/hand_firmware.h
CAPTURE_HEADER = ../../rp/src/include/capture_firmware.h
CAPTURE_NAME = capture_rom
INPUT_HEADER = ../../rp/src/include/input_firmware.h
INPUT_NAME = input_rom
BANKS_HEADER = ../../rp/src/include/banks_firmware.h
BANKS_NAME = banks_rom
HAND_NAME = hand_rom
OTHER_VBLANK_TIM = 43
OTHER_TIMER_LINES = 304
else
$(error TV must be PAL or NTSC)
endif

HANDROM_VARIANTS = go notgo read wait vector
HANDROM_go_FLAGS = -DGO=1
HANDROM_notgo_FLAGS = -DGO=2
HANDROM_read_FLAGS = -DGO=1 -DBREAK_READ=1
HANDROM_wait_FLAGS = -DGO=1 -DBREAK_WAIT=1
HANDROM_vector_FLAGS = -DGO=1 -DBREAK_VECTOR=1

# A demo reads the go word from its first frame; the hand-over test ROM, which
# handover_check.py is written for, from frame 60.
HANDOVER_STAY = python3 -c "import sys; sys.path.insert(0, '../../tools/dev'); \
	import handover_check as h; h.GO_FRAMES = 0; sys.exit(h.main())"

.PHONY: all clean check
all: $(BDIR)/handrom.bin $(HANDROM_VARIANTS:%=$(BDIR)/handrom-%.bin) \
		$(HAND_HEADER) $(BDIR)/capturerom.bin $(CAPTURE_HEADER) \
		$(BDIR)/inputrom.bin $(BDIR)/inputrom-cross.bin $(INPUT_HEADER) \
		$(BDIR)/banksrom.bin $(BANKS_HEADER)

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
	python3 firmware.py $< $@ $(HAND_NAME)

$(BDIR)/handrom-%.bin: src/handrom.asm src/handover.inc | $(BDIR)
	$(VCS2600) dasm src/handrom.asm $(DASM_INCLUDES) -Isrc $(TV_FLAGS) \
		$(HANDROM_$*_FLAGS) -f3 -o$@ -l$(BDIR)/handrom-$*.lst \
		-s$(BDIR)/handrom-$*.sym > $(BDIR)/handrom-$*.log \
		|| { cat $(BDIR)/handrom-$*.log; exit 1; }

# The capture's demo (src/capturerom.asm), and its header.
$(BDIR)/capturerom.bin: src/capturerom.asm src/handover.inc | $(BDIR)
	$(VCS2600) dasm src/capturerom.asm $(DASM_INCLUDES) -Isrc $(TV_FLAGS) -f3 \
		-o$@ -l$(BDIR)/capturerom.lst -s$(BDIR)/capturerom.sym \
		> $(BDIR)/capturerom.log || { cat $(BDIR)/capturerom.log; exit 1; }

$(CAPTURE_HEADER): $(BDIR)/capturerom.bin firmware.py
	python3 firmware.py $< $@ $(CAPTURE_NAME)

# The input windows' demo (src/inputrom.asm), its header, and the build that
# sends through an index that crosses a page, which input_check.py must refuse.
INPUTROM_SOURCES = src/inputrom.asm src/handover.inc src/windows.inc
$(BDIR)/inputrom-cross.bin: INPUTROM_FLAGS = -DBREAK_CROSS=1
$(BDIR)/inputrom.bin $(BDIR)/inputrom-cross.bin: $(INPUTROM_SOURCES) | $(BDIR)
	$(VCS2600) dasm src/inputrom.asm $(DASM_INCLUDES) -Isrc $(TV_FLAGS) \
		$(INPUTROM_FLAGS) -f3 -o$@ -l$(@:.bin=.lst) -s$(@:.bin=.sym) \
		> $(@:.bin=.log) || { cat $(@:.bin=.log); exit 1; }

$(INPUT_HEADER): $(BDIR)/inputrom.bin firmware.py
	python3 firmware.py $< $@ $(INPUT_NAME)

# The bank switching's demo (src/banksrom.asm), 32 KB, and its header.
$(BDIR)/banksrom.bin: src/banksrom.asm src/handover.inc | $(BDIR)
	$(VCS2600) dasm src/banksrom.asm $(DASM_INCLUDES) -Isrc $(TV_FLAGS) -f3 \
		-o$@ -l$(BDIR)/banksrom.lst -s$(BDIR)/banksrom.sym \
		> $(BDIR)/banksrom.log || { cat $(BDIR)/banksrom.log; exit 1; }

$(BANKS_HEADER): $(BDIR)/banksrom.bin firmware.py
	python3 firmware.py $< $@ $(BANKS_NAME)

# The mistake a developer makes first: a frame's timer from the other
# standard. A copy of the ROM with the other standard's VBLANK timer patched
# into its `lda #VBLANK_TIM` (found in the listing; the source is unchanged):
# its frame has 270 lines on NTSC (PAL's timer), 304 on PAL (NTSC's).
$(BDIR)/handrom-othertimer.bin: $(BDIR)/handrom.bin
	python3 -c "import re; m = re.search(r'^\s*\d+\s+(f[0-9a-f]{3})\s+a9 [0-9a-f]{2}\s+lda\s+#VBLANK_TIM', open('$(BDIR)/handrom.lst').read(), re.M); b = bytearray(open('$<', 'rb').read()); b[int(m.group(1), 16) - 0xF000 + 1] = $(OTHER_VBLANK_TIM); open('$@', 'wb').write(b)"

check: all $(BDIR)/handrom-othertimer.bin
	python3 ../../tools/dev/handover_check.py agree $(BDIR)/handrom.sym
	! python3 ../../tools/dev/handover_check.py agree $(BDIR)/handrom-go.sym \
		> $(BDIR)/check-handrom-go-agree.txt
	grep -q 'the ROM is built with "go"' $(BDIR)/check-handrom-go-agree.txt
	grep -qE '^[[:space:]]+[0-9]+[[:space:]]+f04d[[:space:]]+a9 [0-9a-f]{2}[[:space:]]+lda[[:space:]]+#COL_SCREEN' $(BDIR)/handrom.lst \
		|| { echo "handrom: lda #COL_SCREEN is no longer at \$$F04D (rp/src/main.c's SCREEN_COLOUR_OFFSET)"; exit 1; }
	python3 ../../tools/dev/markpage_check.py --tv $(TV) check $(BDIR)/handrom.bin
	python3 ../../tools/dev/markpage_check.py --tv $(TV) selftest $(BDIR)/handrom.bin
	python3 ../../tools/dev/handover_check.py --tv $(TV) stay $(BDIR)/handrom.bin
	python3 ../../tools/dev/handover_check.py --tv $(TV) stay \
		$(BDIR)/handrom-notgo.bin
	python3 ../../tools/dev/handover_check.py --tv $(TV) go $(BDIR)/handrom-go.bin
	! python3 ../../tools/dev/handover_check.py --tv $(TV) go \
		$(BDIR)/handrom-read.bin > $(BDIR)/check-handrom-read.txt
	grep -q 'a cartridge read while away: 256' $(BDIR)/check-handrom-read.txt
	! python3 ../../tools/dev/handover_check.py --tv $(TV) go \
		$(BDIR)/handrom-wait.bin > $(BDIR)/check-handrom-wait.txt
	grep -q 'the wait: 1291 cycles' $(BDIR)/check-handrom-wait.txt \
		&& ! grep -q 'while away' $(BDIR)/check-handrom-wait.txt
	! python3 ../../tools/dev/handover_check.py --tv $(TV) go \
		$(BDIR)/handrom-vector.bin > $(BDIR)/check-handrom-vector.txt
	grep -q 'the reset vector is not read' $(BDIR)/check-handrom-vector.txt
	! python3 ../../tools/dev/handover_check.py --tv $(TV) stay \
		$(BDIR)/handrom-othertimer.bin > $(BDIR)/check-handrom-othertimer.txt
	grep -q 'frame: $(OTHER_TIMER_LINES) lines' $(BDIR)/check-handrom-othertimer.txt \
		|| { cat $(BDIR)/check-handrom-othertimer.txt; exit 1; }
	python3 ../../tools/dev/handover_check.py agree $(BDIR)/capturerom.sym
	$(HANDOVER_STAY) --tv $(TV) stay $(BDIR)/capturerom.bin
	python3 ../../tools/dev/markpage_check.py --tv $(TV) check $(BDIR)/capturerom.bin
	python3 ../../tools/dev/channel_check.py --tv $(TV) check $(BDIR)/capturerom.bin
	python3 ../../tools/dev/channel_check.py --tv $(TV) selftest $(BDIR)/capturerom.bin
	python3 ../../tools/dev/windows_check.py
	python3 ../../tools/dev/handover_check.py agree $(BDIR)/inputrom.sym
	$(HANDOVER_STAY) --tv $(TV) stay $(BDIR)/inputrom.bin
	python3 ../../tools/dev/markpage_check.py --tv $(TV) check $(BDIR)/inputrom.bin
	python3 ../../tools/dev/input_check.py --tv $(TV) $(BDIR)/inputrom.bin
	! python3 ../../tools/dev/input_check.py --tv $(TV) \
		$(BDIR)/inputrom-cross.bin > $(BDIR)/check-inputrom-cross.txt
	grep -q 'dummy reads of $$FA' $(BDIR)/check-inputrom-cross.txt \
		|| { cat $(BDIR)/check-inputrom-cross.txt; exit 1; }
	python3 ../../tools/dev/handover_check.py agree $(BDIR)/banksrom.sym
	$(HANDOVER_STAY) --tv $(TV) stay $(BDIR)/banksrom.bin
	python3 ../../tools/dev/markpage_check.py --tv $(TV) check $(BDIR)/banksrom.bin
	python3 ../../tools/dev/banks_check.py --tv $(TV) check $(BDIR)/banksrom.bin
	python3 ../../tools/dev/banks_check.py --tv $(TV) selftest $(BDIR)/banksrom.bin
	@echo "check: with the other standard's VBLANK timer the $(TV) frame has"
	@echo "       $(OTHER_TIMER_LINES) lines, and the check fails: a frame's timers are the standard's"
	@echo "check: the hand-over test ROM stays and goes as the contract says, and"
	@echo "       each build that must fail fails for its own reason ($(TV))"

clean:
	rm -rf build
