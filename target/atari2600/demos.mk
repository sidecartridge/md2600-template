# The ROMs that only the template's demos use: the capture's, the input windows',
# the bank switching's and the command channel's, for the standard that
# Makefile, which includes this, was asked for; the bitmap's picture; and the
# samples' drums and music. A ROM of yours is written as one of these: its name, the
# rule that assembles it, its header and its checks.

SUFFIX = $(if $(filter NTSC,$(TV)),_ntsc)
CAPTURE_HEADER = ../../rp/src/include/capture$(SUFFIX)_firmware.h
INPUT_HEADER = ../../rp/src/include/input$(SUFFIX)_firmware.h
BANKS_HEADER = ../../rp/src/include/banks$(SUFFIX)_firmware.h
COMMAND_HEADER = ../../rp/src/include/command$(SUFFIX)_firmware.h
LANDSCAPE = ../../rp/src/include/landscape.h
DRUMS = $(patsubst %,../../rp/src/include/%.h,kick snare cymbal tom)
MUSIC = ../../rp/src/include/music.h

all: $(BDIR)/capturerom.bin $(CAPTURE_HEADER) \
	$(BDIR)/inputrom.bin $(BDIR)/inputrom-cross.bin $(INPUT_HEADER) \
	$(BDIR)/banksrom.bin $(BANKS_HEADER) \
	$(BDIR)/commandrom.bin $(COMMAND_HEADER) $(LANDSCAPE) $(DRUMS) $(MUSIC)

# The capture's demo (src/capturerom.asm), and its header.
$(BDIR)/capturerom.bin: src/capturerom.asm src/handover.inc | $(BDIR)
	$(VCS2600) dasm src/capturerom.asm $(DASM_INCLUDES) -Isrc $(TV_FLAGS) -f3 \
		-o$@ -l$(BDIR)/capturerom.lst -s$(BDIR)/capturerom.sym \
		> $(BDIR)/capturerom.log || { cat $(BDIR)/capturerom.log; exit 1; }

$(CAPTURE_HEADER): $(BDIR)/capturerom.bin firmware.py
	python3 firmware.py $< $@ capture$(SUFFIX)_rom

# The input windows' demo (src/inputrom.asm), its header, and the build that
# sends through an index that crosses a page, which input_check.py must refuse.
INPUTROM_SOURCES = src/inputrom.asm src/handover.inc src/windows.inc
$(BDIR)/inputrom-cross.bin: INPUTROM_FLAGS = -DBREAK_CROSS=1
$(BDIR)/inputrom.bin $(BDIR)/inputrom-cross.bin: $(INPUTROM_SOURCES) | $(BDIR)
	$(VCS2600) dasm src/inputrom.asm $(DASM_INCLUDES) -Isrc $(TV_FLAGS) \
		$(INPUTROM_FLAGS) -f3 -o$@ -l$(@:.bin=.lst) -s$(@:.bin=.sym) \
		> $(@:.bin=.log) || { cat $(@:.bin=.log); exit 1; }

$(INPUT_HEADER): $(BDIR)/inputrom.bin firmware.py
	python3 firmware.py $< $@ input$(SUFFIX)_rom

# The bank switching's demo (src/banksrom.asm), 32 KB, and its header.
$(BDIR)/banksrom.bin: src/banksrom.asm src/handover.inc | $(BDIR)
	$(VCS2600) dasm src/banksrom.asm $(DASM_INCLUDES) -Isrc $(TV_FLAGS) -f3 \
		-o$@ -l$(BDIR)/banksrom.lst -s$(BDIR)/banksrom.sym \
		> $(BDIR)/banksrom.log || { cat $(BDIR)/banksrom.log; exit 1; }

$(BANKS_HEADER): $(BDIR)/banksrom.bin firmware.py
	python3 firmware.py $< $@ banks$(SUFFIX)_rom

# The command channel's demo: the text's program (Makefile), with the commands.
$(BDIR)/commandrom.bin: TEXTROM_FLAGS = -DCOMMANDS=1
$(BDIR)/commandrom.bin: $(TEXTROM_SOURCES) src/command.inc src/commanddemo.inc | $(BDIR)
	$(empty_text_rom)

$(COMMAND_HEADER): $(BDIR)/commandrom.bin firmware.py
	python3 firmware.py $< $@ command$(SUFFIX)_rom

# The bitmap's demo: its picture, for both standards.
$(LANDSCAPE): landscape.png ../../tools/dev/picture.py bmpcode.py
	python3 ../../tools/dev/picture.py convert landscape.png $@

# The samples' demo: its drums, quieter the ones that would cover the others.
DRUM_VOLUME = $(if $(filter cymbal,$(1)),45,85)
$(DRUMS): ../../rp/src/include/%.h: drums.py ../../tools/dev/clip.py | $(BDIR)
	python3 drums.py $* $(BDIR)/$*.wav
	python3 ../../tools/dev/clip.py convert $(BDIR)/$*.wav $@ \
		--volume $(call DRUM_VOLUME,$*) --preview $(BDIR)/$*-2600.wav

# Its music, which leaves them room.
$(MUSIC): music.py ../../tools/dev/clip.py | $(BDIR)
	python3 music.py $(BDIR)/music.wav
	python3 ../../tools/dev/clip.py convert $(BDIR)/music.wav $@ --volume 60 \
		--preview $(BDIR)/music-2600.wav

.PHONY: check-demos
check: check-demos
check-demos: all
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
	python3 ../../tools/dev/handover_check.py agree $(BDIR)/commandrom.sym
	$(HANDOVER_STAY) --tv $(TV) stay $(BDIR)/commandrom.bin
	python3 ../../tools/dev/markpage_check.py --tv $(TV) check $(BDIR)/commandrom.bin
	python3 ../../tools/dev/input_check.py --tv $(TV) $(BDIR)/commandrom.bin
	python3 ../../tools/dev/banks_check.py --tv $(TV) --sends check $(BDIR)/commandrom.bin
	python3 ../../tools/dev/channel_check.py --tv $(TV) check $(BDIR)/commandrom.bin
