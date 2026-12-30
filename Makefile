# Everything this computer can check, with one exit code, and the tag.
#
#   make check   the host tests and the known bugs, the 2600 programs' checks
#                for PAL and NTSC, the app on emuMD2600, both firmware builds,
#                their timed code in SRAM and their lint, the documents, and
#                the example applied to a copy
#   make emu-check   the app on emuMD2600 only
#   make tag     the release check, then the tag of version.txt's version,
#                pushed: GitHub builds it and publishes the release
#                (.github/workflows/release.yml)
#   make deploy  the DEV APP's build (./build.sh <board> <type> with the DEV
#                APP's UUID) uploaded to Booster's developer API and launched:
#                make deploy DEVICE=<address> (default sidecart.local)
#
# The tag target is rp2350-booster-bootloader's (Makefile at commit 417a118),
# behind md-testrom's release check (tools/release_check.sh). One command for
# every check is the pattern of md-devops' check.sh and vcs-rom-emulator's
# `make check`.

VERSION := $(shell cat version.txt)

# Booster's developer API: its page is rp2350-booster-bootloader's
# docs/DEPLOY-API.md (commit 8918a56), which this deploy is taken from. The
# DEV APP's UUID is fixed; the API answers only while Booster is on the
# Development catalogue with the DEV APP installed.
DEVICE ?= sidecart.local
DEV_UUID = 44444444-4444-4444-8444-444444444444
UF2 = dist/$(DEV_UUID)-$(VERSION).uf2

.PHONY: check host-tests target-checks emu-check firmware sram-check lint docs \
        example-check tag deploy upload launch

# Code timed against the bus, which must run from SRAM: a flash fetch can
# stall it for microseconds. Each name is checked in both builds' ELFs.
SRAM_FUNCTIONS = captureFirstAddresses waitByte waitReleased run \
                 handover_waitTrigger captureLoop
# Core 1's code that runs on while core 0 writes the flash (the app's settings,
# a factory reset): in SRAM, calling and reading nothing in flash. A page work
# of yours goes here, with every function it calls; and in SRAM_DATA the tables
# it reads.
SRAM_ONLY = switchLoop pageWorkLoop channel_captureStay moveBands copyPages streamLoop streamPage streamBitmap
SRAM_DATA = hues sets codeSets
# Large RAM that nothing clears before the app serves: lwIP's buffers.
SRAM_NOT_CLEARED = memp_memory_PBUF_POOL_base

check: host-tests target-checks emu-check firmware sram-check lint docs example-check
	@echo "check: everything this computer can check passes"

host-tests:
	$(MAKE) -C tests/host test known-bugs
	python3 tools/dev/chancore_test.py
	python3 tools/dev/fbconv_test.py
	python3 tools/dev/bmpcode_test.py
	python3 tools/dev/picture.py selftest
	python3 tools/dev/clip.py selftest

target-checks:
	$(MAKE) -C target/atari2600 check
	$(MAKE) -C target/atari2600 TV=NTSC check

# The app's own C in emuMD2600's Stella (mdfw.ini).
emu-check:
	python3 tests/emu/app_test.py

firmware:
	tools/dev/flash.sh release --build-only
	tools/dev/flash.sh debug --build-only

sram-check: firmware
	python3 tools/dev/sram_check.py --in-sram $(SRAM_FUNCTIONS) \
	  --no-flash $(SRAM_ONLY) --data $(SRAM_DATA) \
	  --not-cleared $(SRAM_NOT_CLEARED) \
	  --elf tools/dev/builds/release/rp.elf tools/dev/builds/debug/rp.elf
	python3 tools/dev/ledger_check.py \
	  --elf tools/dev/builds/release/rp.elf tools/dev/builds/debug/rp.elf

lint: firmware
	tools/dev/tidy.sh --build release
	tools/dev/tidy.sh --build debug

docs:
	python3 tools/dev/docs_check.py --self-test
	python3 tools/dev/docs_check.py

# The demos taken out of a copy of the tree, and the app that is left.
example-check:
	tools/dev/example_check.sh

## Tag this version
tag:
	tools/release_check.sh $(VERSION)
	git tag $(VERSION) && git push origin $(VERSION) && \
	echo "Tagged: $(VERSION)"

## Upload the DEV APP's build and launch it. --fail: a refused upload stops
## the launch.
deploy: upload launch

upload:
	@test -f $(UF2) || { echo "no $(UF2): ./build.sh <board> <release|debug> $(DEV_UUID)"; exit 1; }
	@echo "Uploading $(UF2) to $(DEVICE)..."
	@curl --fail --silent --show-error --data-binary @$(UF2) \
	      -H "Content-Type: application/octet-stream" \
	      "http://$(DEVICE)/dev_upload.cgi"
	@echo

launch:
	@echo "Launching on $(DEVICE)..."
	@curl --fail --silent --show-error \
	      "http://$(DEVICE)/mngr_launchapp.cgi?uuid=$(DEV_UUID)"
	@echo
