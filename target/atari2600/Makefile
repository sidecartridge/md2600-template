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
# `lda #COL_SCREEN` (tests/emu/app_test.py's SCREEN_COLOUR_OFFSET), and the ROM with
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
TEXT_HEADER = ../../rp/src/include/text_ntsc_firmware.h
TEXT_NAME = text_ntsc_rom
COMMAND_HEADER = ../../rp/src/include/command_ntsc_firmware.h
COMMAND_NAME = command_ntsc_rom
FB_HEADER = ../../rp/src/include/fb_ntsc_firmware.h
FB_NAME = fb_ntsc_rom
FB_LAYOUT = ../../rp/src/include/fb_ntsc_layout.h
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
TEXT_HEADER = ../../rp/src/include/text_firmware.h
TEXT_NAME = text_rom
COMMAND_HEADER = ../../rp/src/include/command_firmware.h
COMMAND_NAME = command_rom
FB_HEADER = ../../rp/src/include/fb_firmware.h
FB_NAME = fb_rom
FB_LAYOUT = ../../rp/src/include/fb_layout.h
HAND_NAME = hand_rom
OTHER_VBLANK_TIM = 43
OTHER_TIMER_LINES = 304
else
$(error TV must be PAL or NTSC)
endif

COMMA = ,

HANDROM_VARIANTS = go notgo read wait vector
HANDROM_go_FLAGS = -DGO=1
HANDROM_notgo_FLAGS = -DGO=2
HANDROM_read_FLAGS = -DGO=1 -DBREAK_READ=1
HANDROM_wait_FLAGS = -DGO=1 -DBREAK_WAIT=1
HANDROM_vector_FLAGS = -DGO=1 -DBREAK_VECTOR=1

# The banked text's demo, and the same program with vcs-rom-emulator's sample
# text in its pages, whose pictures ref/ has: 32 columns, the even frame and
# the odd one, and 12.
TEXTROMS = textrom textrom-32 textrom-32odd textrom-12
TEXT_LAYOUT = ../../rp/src/include/text_layout.h
TXT_FONT = ../../rp/src/include/txt_font.h
TXT_CHECK = python3 ../../tools/dev/txt_check.py --tv $(TV) --banked
FB_CHECK = python3 ../../tools/dev/fb_check.py --tv $(TV)
TXT_REF = $(1)-$(if $(filter NTSC,$(TV)),ntsc,pal).png

# The playfield framebuffer: the ROM the firmware serves, with an empty picture;
# the same with fbtool.py's test picture; and that one with a store too late,
# which fb_check.py must refuse.
FBROMS = fbrom fbrom-test fbrom-late
FBROM_test_FLAGS = -DTEST_FRAME=1
FBROM_late_FLAGS = -DTEST_FRAME=1 -DBREAK_TIMING=1

# A demo reads the go word from its first frame; the hand-over test ROM, which
# handover_check.py is written for, from frame 60.
HANDOVER_STAY = python3 -c "import sys; sys.path.insert(0, '../../tools/dev'); \
	import handover_check as h; h.GO_FRAMES = 0; sys.exit(h.main())"

.PHONY: all clean check
all: $(BDIR)/handrom.bin $(HANDROM_VARIANTS:%=$(BDIR)/handrom-%.bin) \
		$(HAND_HEADER) $(BDIR)/capturerom.bin $(CAPTURE_HEADER) \
		$(BDIR)/inputrom.bin $(BDIR)/inputrom-cross.bin $(INPUT_HEADER) \
		$(BDIR)/banksrom.bin $(BANKS_HEADER) \
		$(TEXTROMS:%=$(BDIR)/%.bin) $(TEXT_HEADER) $(TEXT_LAYOUT) $(TXT_FONT) \
		$(BDIR)/commandrom.bin $(COMMAND_HEADER) \
		$(FBROMS:%=$(BDIR)/%.bin) $(FB_HEADER) $(FB_LAYOUT)

$(BDIR):
	mkdir -p $@

# The hand-over test ROM (src/handrom.asm): the ROM as a board would serve
# it, whose go word says "stay"; the same with "go" in the image, which
# leaves the cartridge through the routine of src/handover.inc and comes
# back through the reset vector; one whose go word is another value, which
# must stay; and three that tools/dev/handover_check.py must catch: a
# cartridge read while the routine is away, a wait of one pass, and a return
# through another vector (HANDROM_VARIANTS, above). The first is the
# hand-over demo's: its header.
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

# The banked text's demo (src/textrom.asm), 32 KB: its pages and their players
# from txttool.py, empty in the ROM the firmware serves; its header, and the
# layout both sides share.
# text_rom COLUMNS, PARITY, the call that writes the pages
define text_rom
	mkdir -p $(basename $@)
	python3 txttool.py setup $(1) $(2) $(basename $@)/txtsetup.inc
	python3 txttool.py bankshape $(basename $@)/txtshape.inc
	$(3) > $(basename $@)/txttool.log
	$(VCS2600) dasm src/textrom.asm $(DASM_INCLUDES) -Isrc -I$(basename $@) \
		$(TV_FLAGS) $(TEXTROM_FLAGS) -f3 -o$@ -l$(basename $@).lst -s$(basename $@).sym \
		> $(basename $@).log || { cat $(basename $@).log; exit 1; }
endef

TEXTROM_SOURCES = src/textrom.asm src/handover.inc src/windows.inc \
	txttool.py txtfont.py
define empty_text_rom
	$(call text_rom,32,0,python3 -c "import txttool as t; \
		open('$(basename $@)/txtpages.inc'$(COMMA) 'w').write(t.bank_pages([''] * 12$(COMMA) 0$(COMMA) 32))")
endef
$(BDIR)/textrom.bin: $(TEXTROM_SOURCES) | $(BDIR)
	$(empty_text_rom)
# The command channel's demo: the same program, with the commands.
$(BDIR)/commandrom.bin: TEXTROM_FLAGS = -DCOMMANDS=1
$(BDIR)/commandrom.bin: $(TEXTROM_SOURCES) src/command.inc src/commanddemo.inc | $(BDIR)
	$(empty_text_rom)
$(BDIR)/textrom-32.bin: $(TEXTROM_SOURCES) | $(BDIR)
	$(call text_rom,32,0,python3 txttool.py bankpages 32 0 $(basename $@)/txtpages.inc)
$(BDIR)/textrom-32odd.bin: $(TEXTROM_SOURCES) | $(BDIR)
	$(call text_rom,32,1,python3 txttool.py bankpages 32 1 $(basename $@)/txtpages.inc)
$(BDIR)/textrom-12.bin: $(TEXTROM_SOURCES) | $(BDIR)
	$(call text_rom,12,0,python3 txttool.py bankpages 12 0 $(basename $@)/txtpages.inc)

$(TEXT_HEADER): $(BDIR)/textrom.bin firmware.py
	python3 firmware.py $< $@ $(TEXT_NAME)

$(COMMAND_HEADER): $(BDIR)/commandrom.bin firmware.py
	python3 firmware.py $< $@ $(COMMAND_NAME)

$(TEXT_LAYOUT): $(BDIR)/textrom.bin txttool.py
	python3 txttool.py banklayout $(BDIR)/textrom.sym $@

$(TXT_FONT): txttool.py txtfont.py
	python3 txttool.py font $@

# The playfield framebuffer (src/fbrom.asm), its header, and its layout for the
# board: the arrays' offsets, the same for both standards, and the rows, which
# are not. fbtool.py's header names one standard's, so the NTSC build keeps of
# it the rows, under a name of their own, once the rest agrees with PAL's.
FBROM_SOURCES = src/fbrom.asm src/handover.inc src/windows.inc fbtool.py
define fb_rom
	mkdir -p $(basename $@)
	python3 fbtool.py frame $(if $(filter NTSC,$(TV)),95,113) $(basename $@)/fbframe.inc
	$(VCS2600) dasm src/fbrom.asm $(DASM_INCLUDES) -Isrc -I$(basename $@) \
		$(TV_FLAGS) $(1) -f3 -o$@ -l$(basename $@).lst -s$(basename $@).sym \
		> $(basename $@).log || { cat $(basename $@).log; exit 1; }
endef

$(BDIR)/fbrom.bin: $(FBROM_SOURCES) | $(BDIR)
	$(call fb_rom,)
$(BDIR)/fbrom-%.bin: $(FBROM_SOURCES) | $(BDIR)
	$(call fb_rom,$(FBROM_$*_FLAGS))

$(FB_HEADER): $(BDIR)/fbrom.bin firmware.py
	python3 firmware.py $< $@ $(FB_NAME)

../../rp/src/include/fb_layout.h: build/pal/fbrom.bin fbtool.py
	python3 fbtool.py layout build/pal/fbrom.sym $@

../../rp/src/include/fb_ntsc_layout.h: build/ntsc/fbrom.bin fbtool.py
	python3 fbtool.py layout build/ntsc/fbrom.sym build/ntsc/fb_layout.h
	grep -v 'define FB_ROWS ' ../../rp/src/include/fb_layout.h > build/ntsc/fb_layout-pal.txt
	grep -v 'define FB_ROWS ' build/ntsc/fb_layout.h | diff build/ntsc/fb_layout-pal.txt -
	{ echo "// Generated by target/atari2600/Makefile from the framebuffer ROM's symbols."; \
		echo "// The rest of its layout is fb_layout.h's."; echo "#pragma once"; echo; \
		sed -n 's/define FB_ROWS /define FB_NTSC_ROWS /p' build/ntsc/fb_layout.h; } > $@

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
		|| { echo "handrom: lda #COL_SCREEN is no longer at \$$F04D (tests/emu/app_test.py's SCREEN_COLOUR_OFFSET)"; exit 1; }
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
	python3 ../../tools/dev/txtgen_test.py
	python3 ../../tools/dev/handover_check.py agree $(BDIR)/textrom.sym
	$(HANDOVER_STAY) --tv $(TV) stay $(BDIR)/textrom.bin
	python3 ../../tools/dev/markpage_check.py --tv $(TV) check $(BDIR)/textrom.bin
	python3 ../../tools/dev/input_check.py --tv $(TV) $(BDIR)/textrom.bin
	python3 ../../tools/dev/banks_check.py --tv $(TV) --sends check $(BDIR)/textrom.bin
	$(TXT_CHECK) $(BDIR)/textrom-32.bin $(call TXT_REF,ref/txtbank)
	$(TXT_CHECK) $(BDIR)/textrom-32odd.bin $(call TXT_REF,ref/txtbank-odd)
	$(TXT_CHECK) $(BDIR)/textrom-12.bin --glyphs 12
	! $(TXT_CHECK) $(BDIR)/textrom-32.bin $(call TXT_REF,ref/txtbank-odd) \
		> $(BDIR)/check-textrom-odd.txt
	grep -q 'FAIL: picture: differs from the reference' $(BDIR)/check-textrom-odd.txt \
		|| { cat $(BDIR)/check-textrom-odd.txt; exit 1; }
	python3 ../../tools/dev/handover_check.py agree $(BDIR)/commandrom.sym
	$(HANDOVER_STAY) --tv $(TV) stay $(BDIR)/commandrom.bin
	python3 ../../tools/dev/markpage_check.py --tv $(TV) check $(BDIR)/commandrom.bin
	python3 ../../tools/dev/input_check.py --tv $(TV) $(BDIR)/commandrom.bin
	python3 ../../tools/dev/banks_check.py --tv $(TV) --sends check $(BDIR)/commandrom.bin
	python3 ../../tools/dev/channel_check.py --tv $(TV) check $(BDIR)/commandrom.bin
	python3 ../../tools/dev/handover_check.py agree $(BDIR)/fbrom.sym
	$(HANDOVER_STAY) --tv $(TV) stay $(BDIR)/fbrom.bin
	python3 ../../tools/dev/markpage_check.py --tv $(TV) check $(BDIR)/fbrom.bin
	python3 ../../tools/dev/input_check.py --tv $(TV) $(BDIR)/fbrom.bin
	python3 fbtool.py selftest
	$(FB_CHECK) $(BDIR)/fbrom-test.bin
	! $(FB_CHECK) $(BDIR)/fbrom-test.bin --expect-shift 1 \
		> $(BDIR)/check-fbrom-shift.txt
	grep -q 'FAIL: pixels: ' $(BDIR)/check-fbrom-shift.txt \
		|| { cat $(BDIR)/check-fbrom-shift.txt; exit 1; }
	! $(FB_CHECK) $(BDIR)/fbrom-late.bin > $(BDIR)/check-fbrom-late.txt
	grep -q 'FAIL: pixels: ' $(BDIR)/check-fbrom-late.txt \
		|| { cat $(BDIR)/check-fbrom-late.txt; exit 1; }
	@echo "check: with the other standard's VBLANK timer the $(TV) frame has"
	@echo "       $(OTHER_TIMER_LINES) lines, and the check fails: a frame's timers are the standard's"
	@echo "check: the hand-over test ROM stays and goes as the contract says, and"
	@echo "       each build that must fail fails for its own reason ($(TV))"

clean:
	rm -rf build
