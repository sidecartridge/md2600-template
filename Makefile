# Everything this computer can check, with one exit code, and the tag.
#
#   make check   the host tests and the known bugs, the 2600 programs' checks
#                for PAL and NTSC, both firmware builds and their lint, and
#                the documents
#   make tag     the release check, then the tag of version.txt's version,
#                pushed
#
# The tag target is rp2350-booster-bootloader's (Makefile at commit 417a118),
# behind md-testrom's release check (tools/release_check.sh). One command for
# every check is the pattern of md-devops' check.sh and vcs-rom-emulator's
# `make check`.

VERSION := $(shell cat version.txt)

.PHONY: check host-tests target-checks firmware lint docs tag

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
