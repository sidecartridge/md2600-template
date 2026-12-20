# Everything this computer can check, with one exit code, and the tag.
#
#   make check   the host tests and the known bugs, the 2600 programs' checks
#                for PAL and NTSC, both firmware builds and their lint, and
#                the documents
#   make tag     the release check, then the tag of version.txt's version,
#                pushed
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

.PHONY: check host-tests target-checks firmware lint docs tag deploy upload launch

check: host-tests target-checks firmware lint docs
	@echo "check: everything this computer can check passes"

host-tests:
	$(MAKE) -C tests/host test known-bugs

target-checks:
	$(MAKE) -C target/atari2600 check
	$(MAKE) -C target/atari2600 TV=NTSC check

firmware:
	tools/dev/flash.sh release --build-only
	tools/dev/flash.sh debug --build-only

lint: firmware
	tools/dev/tidy.sh --build release
	tools/dev/tidy.sh --build debug

docs:
	python3 tools/dev/docs_check.py --self-test
	python3 tools/dev/docs_check.py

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
