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
# `lda #COL_SCREEN` (tests/emu/common.py's SCREEN_COLOUR_OFFSET), and the ROM with
# the other standard's VBLANK timer, which must fail on its line count; the
# mark page's check and its faults (tools/dev/markpage_check.py); the text's
# and the framebuffers' ROMs, this repository's own, and their checks. Changed: the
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
TEXT_HEADER = ../../rp/src/include/text_ntsc_firmware.h
TEXT_NAME = text_ntsc_rom
TEXTPAGE_HEADER = ../../rp/src/include/textpage_ntsc_firmware.h
TEXTPAGE_NAME = textpage_ntsc_rom
TEXTSTREAM_HEADER = ../../rp/src/include/textstream_ntsc_firmware.h
TEXTSTREAM_NAME = textstream_ntsc_rom
BITMAP_HEADER = ../../rp/src/include/bitmap_ntsc_firmware.h
BITMAP_NAME = bitmap_ntsc_rom
BITMAP_LAYOUT = ../../rp/src/include/bitmap_ntsc_layout.h
BITMAP_ROWS = 190
FB_HEADER = ../../rp/src/include/fb_ntsc_firmware.h
FB_NAME = fb_ntsc_rom
FB_LAYOUT = ../../rp/src/include/fb_ntsc_layout.h
FBSOUND_HEADER = ../../rp/src/include/fbsound_ntsc_firmware.h
FBSOUND_NAME = fbsound_ntsc_rom
SAMPLE_LAYOUT = ../../rp/src/include/sample_ntsc_layout.h
HAND_NAME = hand_ntsc_rom
OTHER_VBLANK_TIM = 52
OTHER_TIMER_LINES = 270
else ifeq ($(TV),PAL)
TV_FLAGS =
BDIR = build/pal
HAND_HEADER = ../../rp/src/include/hand_firmware.h
TEXT_HEADER = ../../rp/src/include/text_firmware.h
TEXT_NAME = text_rom
TEXTPAGE_HEADER = ../../rp/src/include/textpage_firmware.h
TEXTPAGE_NAME = textpage_rom
TEXTSTREAM_HEADER = ../../rp/src/include/textstream_firmware.h
TEXTSTREAM_NAME = textstream_rom
BITMAP_HEADER = ../../rp/src/include/bitmap_firmware.h
BITMAP_NAME = bitmap_rom
BITMAP_LAYOUT = ../../rp/src/include/bitmap_layout.h
BITMAP_ROWS = 192
FB_HEADER = ../../rp/src/include/fb_firmware.h
FB_NAME = fb_rom
FB_LAYOUT = ../../rp/src/include/fb_layout.h
FBSOUND_HEADER = ../../rp/src/include/fbsound_firmware.h
FBSOUND_NAME = fbsound_rom
SAMPLE_LAYOUT = ../../rp/src/include/sample_layout.h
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
TXT_CHECK = python3 ../../tools/dev/txt_check.py --tv $(TV)

# The text on one page, and the same three with its sample text.
TEXTPAGEROMS = textpagerom textpagerom-32 textpagerom-32odd textpagerom-12
TXT_LAYOUT = ../../rp/src/include/txt_layout.h

# The streamed text, and the first two of its pieces with the sample text.
TEXTSTREAMROMS = textstreamrom textstreamrom-32 textstreamrom-32odd textstreamrom-12
TEXTSTREAM_LAYOUT = ../../rp/src/include/textstream_layout.h

# The bitmap's ROM, and the first two of its pieces with bmpcode.py's picture.
BITMAPROMS = bitmaprom bitmaprom-test bitmaprom-odd
FB_CHECK = python3 ../../tools/dev/fb_check.py --tv $(TV)
TXT_REF = $(1)-$(if $(filter NTSC,$(TV)),ntsc,pal).png

# The playfield framebuffer: the ROM the firmware serves, with an empty picture;
# the same with fbtool.py's test picture; and that one with a store too late,
# which fb_check.py must refuse.
FBROMS = fbrom fbrom-test fbrom-late
FBROM_test_FLAGS = -DTEST_FRAME=1
FBROM_late_FLAGS = -DTEST_FRAME=1 -DBREAK_TIMING=1

# The framebuffer with samples: the ROM the firmware serves; the same with a test
# picture and test samples; and that one with a line that has no sample, and with
# one 2 cycles late, which sample_check.py must refuse.
FBSOUNDROMS = fbsoundrom fbsoundrom-test fbsoundrom-skip fbsoundrom-cycle
FBSOUNDROM_test_FLAGS = -DTEST_FRAME=1
FBSOUNDROM_skip_FLAGS = -DTEST_FRAME=1 -DBREAK_SKIP=1
FBSOUNDROM_cycle_FLAGS = -DTEST_FRAME=1 -DBREAK_CYCLE=1
SAMPLE_CHECK = python3 ../../tools/dev/sample_check.py --tv $(TV)

# A demo reads the go word from its first frame; the hand-over test ROM, which
# handover_check.py is written for, from frame 60.
HANDOVER_STAY = python3 -c "import sys; sys.path.insert(0, '../../tools/dev'); \
	import handover_check as h; h.GO_FRAMES = 0; sys.exit(h.main())"

.PHONY: all clean check
all: $(BDIR)/handrom.bin $(HANDROM_VARIANTS:%=$(BDIR)/handrom-%.bin) \
		$(HAND_HEADER) \
		$(TEXTROMS:%=$(BDIR)/%.bin) $(TEXT_HEADER) $(TEXT_LAYOUT) $(TXT_FONT) \
		$(TEXTPAGEROMS:%=$(BDIR)/%.bin) $(TEXTPAGE_HEADER) $(TXT_LAYOUT) \
		$(TEXTSTREAMROMS:%=$(BDIR)/%.bin) $(TEXTSTREAM_HEADER) $(TEXTSTREAM_LAYOUT) \
		$(BITMAPROMS:%=$(BDIR)/%.bin) $(BITMAP_HEADER) $(BITMAP_LAYOUT) \
		$(FBROMS:%=$(BDIR)/%.bin) $(FB_HEADER) $(FB_LAYOUT) \
		$(FBSOUNDROMS:%=$(BDIR)/%.bin) $(FBSOUND_HEADER) $(SAMPLE_LAYOUT)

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
$(BDIR)/textrom-32.bin: $(TEXTROM_SOURCES) | $(BDIR)
	$(call text_rom,32,0,python3 txttool.py bankpages 32 0 $(basename $@)/txtpages.inc)
$(BDIR)/textrom-32odd.bin: $(TEXTROM_SOURCES) | $(BDIR)
	$(call text_rom,32,1,python3 txttool.py bankpages 32 1 $(basename $@)/txtpages.inc)
$(BDIR)/textrom-12.bin: $(TEXTROM_SOURCES) | $(BDIR)
	$(call text_rom,12,0,python3 txttool.py bankpages 12 0 $(basename $@)/txtpages.inc)

$(TEXT_HEADER): $(BDIR)/textrom.bin firmware.py
	python3 firmware.py $< $@ $(TEXT_NAME)

$(TEXT_LAYOUT): $(BDIR)/textrom.bin txttool.py
	python3 txttool.py banklayout $(BDIR)/textrom.sym $@

$(TXT_FONT): txttool.py txtfont.py
	python3 txttool.py font $@

# The text on one page (src/textpagerom.asm), 4 KB, as the banked text above.
# textpage_rom COLUMNS, PARITY, the call that writes the page
define textpage_rom
	mkdir -p $(basename $@)
	python3 txttool.py setup $(1) $(2) $(basename $@)/txtsetup.inc
	$(3) > $(basename $@)/txttool.log
	$(VCS2600) dasm src/textpagerom.asm $(DASM_INCLUDES) -Isrc -I$(basename $@) \
		$(TV_FLAGS) $(TEXTPAGEROM_FLAGS) -f3 -o$@ -l$(basename $@).lst \
		-s$(basename $@).sym > $(basename $@).log || { cat $(basename $@).log; exit 1; }
endef

TEXTPAGEROM_SOURCES = src/textpagerom.asm src/handover.inc txttool.py txtfont.py
$(BDIR)/textpagerom.bin: $(TEXTPAGEROM_SOURCES) | $(BDIR)
	$(call textpage_rom,32,0,python3 -c "import txttool as t; \
		open('$(basename $@)/txtpage.inc'$(COMMA) 'w').write(t.inc(t.generate([''] * 5$(COMMA) 0)$(COMMA) 'five empty lines'))")
$(BDIR)/textpagerom-32.bin: $(TEXTPAGEROM_SOURCES) | $(BDIR)
	$(call textpage_rom,32,0,python3 txttool.py page 32 0 $(basename $@)/txtpage.inc)
$(BDIR)/textpagerom-32odd.bin: $(TEXTPAGEROM_SOURCES) | $(BDIR)
	$(call textpage_rom,32,1,python3 txttool.py page 32 1 $(basename $@)/txtpage.inc)
$(BDIR)/textpagerom-12.bin: $(TEXTPAGEROM_SOURCES) | $(BDIR)
	$(call textpage_rom,12,0,python3 txttool.py page 12 0 $(basename $@)/txtpage.inc)

$(TEXTPAGE_HEADER): $(BDIR)/textpagerom.bin firmware.py
	python3 firmware.py $< $@ $(TEXTPAGE_NAME)

$(TXT_LAYOUT): $(BDIR)/textpagerom.bin txttool.py
	python3 txttool.py layout $(BDIR)/textpagerom.sym $@

# The streamed text: the same program with STREAMED=1.
# textstream_rom COLUMNS, PARITY
define textstream_rom
	$(call textpage_rom,$(1),$(2),python3 txttool.py streampage $(1) $(2) a $(basename $@)/streama.inc && \
		python3 txttool.py streampage $(1) $(2) b $(basename $@)/streamb.inc)
endef

$(TEXTSTREAMROMS:%=$(BDIR)/%.bin): TEXTPAGEROM_FLAGS = -DSTREAMED=1
$(BDIR)/textstreamrom.bin: $(TEXTPAGEROM_SOURCES) | $(BDIR)
	$(call textpage_rom,32,0,python3 -c "import txttool as t; \
		[open('$(basename $@)/stream' + 'ab'[k] + '.inc'$(COMMA) 'w').write( \
		t.inc(t.stream_segment([''] * 12$(COMMA) 0$(COMMA) 32$(COMMA) k$(COMMA) k == 1)$(COMMA) 'empty lines')) \
		for k in (0$(COMMA) 1)]")
$(BDIR)/textstreamrom-32.bin: $(TEXTPAGEROM_SOURCES) | $(BDIR)
	$(call textstream_rom,32,0)
$(BDIR)/textstreamrom-32odd.bin: $(TEXTPAGEROM_SOURCES) | $(BDIR)
	$(call textstream_rom,32,1)
$(BDIR)/textstreamrom-12.bin: $(TEXTPAGEROM_SOURCES) | $(BDIR)
	$(call textstream_rom,12,0)

$(TEXTSTREAM_HEADER): $(BDIR)/textstreamrom.bin firmware.py
	python3 firmware.py $< $@ $(TEXTSTREAM_NAME)

$(TEXTSTREAM_LAYOUT): $(BDIR)/textstreamrom.bin txttool.py
	python3 txttool.py streamlayout $(BDIR)/textstreamrom.sym $@

# The bitmap: the same program with BITMAP=1 too. Its image has black pieces.
$(BITMAPROMS:%=$(BDIR)/%.bin): TEXTPAGEROM_FLAGS = -DSTREAMED=1 -DBITMAP=1
$(BDIR)/bitmaprom.bin: $(TEXTPAGEROM_SOURCES) bmpcode.py | $(BDIR)
	$(call textpage_rom,32,0,python3 -c "import bmpcode as b$(COMMA) txttool as t; \
		[open('$(basename $@)/stream' + 'ab'[k] + '.inc'$(COMMA) 'w').write( \
		t.inc((c + [255] * t.REGION_SIZE)[:t.REGION_SIZE]$(COMMA) 'black')) \
		for k in (0$(COMMA) 1) for c in [b.segment([bytes(16)] * $(BITMAP_ROWS)$(COMMA) 0$(COMMA) k$(COMMA) \
		(t.REGION_B$(COMMA) t.TEXT_DONE)[k]$(COMMA) k == 1)]]")
# bitmap_rom PARITY
define bitmap_rom
	$(call textpage_rom,32,$(1),python3 bmpcode.py region a $(1) $(BITMAP_ROWS) $(basename $@)/streama.inc && \
		python3 bmpcode.py region b $(1) $(BITMAP_ROWS) $(basename $@)/streamb.inc)
endef
$(BDIR)/bitmaprom-test.bin: $(TEXTPAGEROM_SOURCES) bmpcode.py | $(BDIR)
	$(call bitmap_rom,0)
$(BDIR)/bitmaprom-odd.bin: $(TEXTPAGEROM_SOURCES) bmpcode.py | $(BDIR)
	$(call bitmap_rom,1)

$(BITMAP_HEADER): $(BDIR)/bitmaprom.bin firmware.py
	python3 firmware.py $< $@ $(BITMAP_NAME)

# The two standards' figures side by side in one build: NTSC's by a name of
# their own.
$(BITMAP_LAYOUT): $(BDIR)/bitmaprom.bin bmpcode.py
	python3 bmpcode.py layout $(BDIR)/bitmaprom.sym $@
	$(if $(filter NTSC,$(TV)),sed 's/BMPSTREAM_/BMPSTREAM_NTSC_/' $@ > $@.tmp && mv $@.tmp $@)

# The playfield framebuffer (src/fbrom.asm), its header, and its layout for the
# board: the arrays' offsets, the same for both standards, and the rows, which
# are not. fbtool.py's header names one standard's, so the NTSC build keeps of
# it the rows, under a name of their own, once the rest agrees with PAL's.
FBROM_SOURCES = src/fbrom.asm src/handover.inc src/windows.inc fbtool.py
# fb_rom ITS FLAGS, ITS SOURCE
define fb_rom
	mkdir -p $(basename $@)
	python3 fbtool.py frame $(if $(filter NTSC,$(TV)),95,113) $(basename $@)/fbframe.inc
	$(VCS2600) dasm $(2) $(DASM_INCLUDES) -Isrc -I$(basename $@) \
		$(TV_FLAGS) $(1) -f3 -o$@ -l$(basename $@).lst -s$(basename $@).sym \
		> $(basename $@).log || { cat $(basename $@).log; exit 1; }
endef

$(BDIR)/fbrom.bin: $(FBROM_SOURCES) | $(BDIR)
	$(call fb_rom,,src/fbrom.asm)
$(BDIR)/fbrom-%.bin: $(FBROM_SOURCES) | $(BDIR)
	$(call fb_rom,$(FBROM_$*_FLAGS),src/fbrom.asm)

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

# The same with a sample on every line (src/fbsoundrom.asm). fb.c writes in both
# ROMs, so the picture's layout must be fbrom.asm's. The board has both
# standards' figures in one build: NTSC's by a name of their own.
FBSOUNDROM_SOURCES = src/fbsoundrom.asm src/handover.inc src/windows.inc fbtool.py
$(BDIR)/fbsoundrom.bin: $(FBSOUNDROM_SOURCES) | $(BDIR)
	$(call fb_rom,,src/fbsoundrom.asm)
$(BDIR)/fbsoundrom-%.bin: $(FBSOUNDROM_SOURCES) | $(BDIR)
	$(call fb_rom,$(FBSOUNDROM_$*_FLAGS),src/fbsoundrom.asm)

$(FBSOUND_HEADER): $(BDIR)/fbsoundrom.bin firmware.py
	python3 firmware.py $< $@ $(FBSOUND_NAME)

$(SAMPLE_LAYOUT): $(BDIR)/fbsoundrom.bin $(BDIR)/fbrom.bin sampletool.py
	python3 fbtool.py layout $(BDIR)/fbrom.sym $(BDIR)/fbrom-layout.h
	python3 fbtool.py layout $(BDIR)/fbsoundrom.sym $(BDIR)/fbsoundrom-layout.h
	diff $(BDIR)/fbrom-layout.h $(BDIR)/fbsoundrom-layout.h
	python3 sampletool.py layout $(BDIR)/fbsoundrom.sym $@
	$(if $(filter NTSC,$(TV)),sed 's/define SAMPLE_/define SAMPLE_NTSC_/' $@ > $@.tmp && mv $@.tmp $@)

# The ROMs that only the template's demos use, with their checks. An app without
# the demos has no such file.
-include demos.mk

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
		|| { echo "handrom: lda #COL_SCREEN is no longer at \$$F04D (tests/emu/common.py's SCREEN_COLOUR_OFFSET)"; exit 1; }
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
	python3 ../../tools/dev/txtgen_test.py
	python3 ../../tools/dev/handover_check.py agree $(BDIR)/textrom.sym
	$(HANDOVER_STAY) --tv $(TV) stay $(BDIR)/textrom.bin
	python3 ../../tools/dev/markpage_check.py --tv $(TV) check $(BDIR)/textrom.bin
	python3 ../../tools/dev/input_check.py --tv $(TV) $(BDIR)/textrom.bin
	python3 ../../tools/dev/banks_check.py --tv $(TV) --sends check $(BDIR)/textrom.bin
	$(TXT_CHECK) --banked $(BDIR)/textrom-32.bin $(call TXT_REF,ref/txtbank)
	$(TXT_CHECK) --banked $(BDIR)/textrom-32odd.bin $(call TXT_REF,ref/txtbank-odd)
	$(TXT_CHECK) --banked $(BDIR)/textrom-12.bin --glyphs 12
	! $(TXT_CHECK) --banked $(BDIR)/textrom-32.bin $(call TXT_REF,ref/txtbank-odd) \
		> $(BDIR)/check-textrom-odd.txt
	grep -q 'FAIL: picture: differs from the reference' $(BDIR)/check-textrom-odd.txt \
		|| { cat $(BDIR)/check-textrom-odd.txt; exit 1; }
	python3 ../../tools/dev/handover_check.py agree $(BDIR)/textpagerom.sym
	$(HANDOVER_STAY) --tv $(TV) stay $(BDIR)/textpagerom.bin
	python3 ../../tools/dev/markpage_check.py --tv $(TV) check $(BDIR)/textpagerom.bin
	$(TXT_CHECK) $(BDIR)/textpagerom-32.bin $(call TXT_REF,ref/txtrom)
	$(TXT_CHECK) $(BDIR)/textpagerom-32odd.bin $(call TXT_REF,ref/txtrom-odd)
	$(TXT_CHECK) $(BDIR)/textpagerom-12.bin --glyphs 12
	! $(TXT_CHECK) $(BDIR)/textpagerom-32.bin $(call TXT_REF,ref/txtrom-odd) \
		> $(BDIR)/check-textpagerom-odd.txt
	grep -q 'FAIL: picture: differs from the reference' $(BDIR)/check-textpagerom-odd.txt \
		|| { cat $(BDIR)/check-textpagerom-odd.txt; exit 1; }
	python3 ../../tools/dev/handover_check.py agree $(BDIR)/textstreamrom.sym
	$(HANDOVER_STAY) --tv $(TV) stay $(BDIR)/textstreamrom.bin
	python3 ../../tools/dev/markpage_check.py --tv $(TV) check $(BDIR)/textstreamrom.bin
	$(TXT_CHECK) $(BDIR)/textstreamrom-32.bin $(call TXT_REF,ref/txtstream)
	$(TXT_CHECK) $(BDIR)/textstreamrom-32odd.bin $(call TXT_REF,ref/txtstream-odd)
	$(TXT_CHECK) $(BDIR)/textstreamrom-12.bin $(call TXT_REF,ref/txtstream12)
	! $(TXT_CHECK) $(BDIR)/textstreamrom-32.bin $(call TXT_REF,ref/txtstream-odd) \
		> $(BDIR)/check-textstreamrom-odd.txt
	grep -q 'FAIL: picture: differs from the reference' $(BDIR)/check-textstreamrom-odd.txt \
		|| { cat $(BDIR)/check-textstreamrom-odd.txt; exit 1; }
	python3 ../../tools/dev/handover_check.py agree $(BDIR)/bitmaprom.sym
	$(HANDOVER_STAY) --tv $(TV) stay $(BDIR)/bitmaprom.bin
	python3 ../../tools/dev/markpage_check.py --tv $(TV) check $(BDIR)/bitmaprom.bin
	python3 ../../tools/dev/bitmap_check.py --tv $(TV) $(BDIR)/bitmaprom-test.bin
	python3 ../../tools/dev/bitmap_check.py --tv $(TV) --odd $(BDIR)/bitmaprom-odd.bin
	! python3 ../../tools/dev/bitmap_check.py --tv $(TV) $(BDIR)/bitmaprom-odd.bin \
		> $(BDIR)/check-bitmaprom-odd.txt
	grep -q 'FAIL: picture: [0-9]* pixels wrong$$' $(BDIR)/check-bitmaprom-odd.txt \
		|| { cat $(BDIR)/check-bitmaprom-odd.txt; exit 1; }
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
	python3 ../../tools/dev/handover_check.py agree $(BDIR)/fbsoundrom.sym
	$(HANDOVER_STAY) --tv $(TV) stay $(BDIR)/fbsoundrom.bin
	python3 ../../tools/dev/markpage_check.py --tv $(TV) check $(BDIR)/fbsoundrom.bin
	python3 ../../tools/dev/input_check.py --tv $(TV) $(BDIR)/fbsoundrom.bin
	$(FB_CHECK) $(BDIR)/fbsoundrom-test.bin
	$(SAMPLE_CHECK) $(BDIR)/fbsoundrom-test.bin
	! $(SAMPLE_CHECK) $(BDIR)/fbsoundrom-skip.bin > $(BDIR)/check-fbsoundrom-skip.txt
	grep -q 'FAIL: cycles: 152 between' $(BDIR)/check-fbsoundrom-skip.txt \
		|| { cat $(BDIR)/check-fbsoundrom-skip.txt; exit 1; }
	! $(SAMPLE_CHECK) $(BDIR)/fbsoundrom-cycle.bin > $(BDIR)/check-fbsoundrom-cycle.txt
	grep -q 'FAIL: cycles: 78 between[^;]*$$' $(BDIR)/check-fbsoundrom-cycle.txt \
		|| { cat $(BDIR)/check-fbsoundrom-cycle.txt; exit 1; }
	@echo "check: with the other standard's VBLANK timer the $(TV) frame has"
	@echo "       $(OTHER_TIMER_LINES) lines, and the check fails: a frame's timers are the standard's"
	@echo "check: the hand-over test ROM stays and goes as the contract says, and"
	@echo "       each build that must fail fails for its own reason ($(TV))"

clean:
	rm -rf build
