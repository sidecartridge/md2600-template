#!/usr/bin/env python3
"""
docs_check — the documents are true to the repository.

Checks every Markdown file git tracks (the developer documentation, the
tools' README, CLAUDE.md, the skills) for:

- links (images and links with a title too, their text across lines): a
  relative link names a tracked file or folder, and its anchor a heading of
  that file; a link to this repository on GitHub is pinned to a commit
  (/blob/<commit>/) and names a file, and a heading, that exist at that
  commit;
- paths: a path in backquotes (`rp/src/romemul.c`, `channel.h`) names a
  tracked file, as given, relative to the document, or by its name; a file
  under a build folder is one the 6502 side's Makefile builds;
- symbols: an identifier in backquotes that looks like code (snake_case,
  camelCase, PascalCase, UPPER_CASE with an underscore, a call with or without
  its arguments, a member `name.field`) appears in a tracked source file
  (Markdown does not count, nor this file);
- planning names: nothing names an item of the local planning notes (their
  folder, their epic, story and decision numbers, the numbered branches).

Everything is resolved against `git ls-files`, so the answer is the same in a
fresh clone (a full one: a shallow clone may lack the commits the pinned links
name). A new file is checked once git tracks it (`git add` it first).
References to what is not in this repository (the SDK's own files, the
sibling repositories, the emulator's commands) pass only through ALLOWED
below, each with its reason, and only when they do not resolve here.

An app made with examples/hello/apply.sh has lost the demos' files, and the
pages still describe them. There, a path of its taken-out.txt is no problem, nor is a
symbol that is not found in the template's pages and skills.

Not checked: reference-style links (`[text][ref]`), and whether a symbol is
code or only a comment.

    python3 tools/dev/docs_check.py              # the repository
    python3 tools/dev/docs_check.py --self-test  # broken fixtures must fail

Exit 0 when everything resolves, 1 otherwise; the counts checked are printed.

From vcs-rom-emulator (github.com/sidecartridge/vcs-rom-emulator)
tools/dev/docs_check.py at commit e8574f6. Changed: the repository on GitHub
is this one; ALLOWED starts empty and holds this repository's own entries;
the documents taken whole from a sibling (TAKEN) are checked for planning
names and links only;
CLAUDE.md is not checked for planning names, as the release check leaves it
out; an app without the demos is known.
"""

from __future__ import annotations

import argparse
import posixpath
import re
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
SELF = "tools/dev/docs_check.py"
REMOTE = "github.com/sidecartridge/md2600-template"

# References to what this repository does not track, each with its reason,
# used only when a reference does not resolve here. A reference is allowed
# when it equals an entry, or starts with an entry that ends in "/". An entry
# no document uses any more is itself a problem, so the list stays exact.
ALLOWED: dict[str, str] = {
    # Generated or local: build output, logs, tools built beside the
    # repository.
    "rp.elf": "build output (flash.sh)",
    "tools/dev/logs/": "logs (the tools)",
    "../pico/openocd/src/openocd": "OpenOCD, built beside the repository",
    "release/vX.Y.Z": "the release branches' pattern",
    "dist/": "build output (build.sh)",
    "vX.Y.Z": "the release branches' pattern",
    "demos.bak/": "ignored: what examples/hello/apply.sh took out",
    # The local backlog: ignored, never committed (CLAUDE.md says where it is).
    "docs/epics/": "ignored: the local backlog",
    "./docs/epics/cockpit.sh": "ignored: the local backlog's dashboard",
    "ITERATIONS.md": "ignored: the local backlog",
    "DECISIONS.md": "ignored: the local backlog",
    # The sibling repositories, beside this one in the workspace.
    "../vcs-rom-emulator": "a sibling repository",
    "../vcs-rom-emulator/CLAUDE.md": "a sibling repository",
    "../rp2350-booster-bootloader": "a sibling repository",
    "../rp2350-booster-bootloader/CLAUDE.md": "a sibling repository",
    "../emuMD2600": "a sibling repository",
    "../md-framebuffer-template": "a sibling repository",
    "../md-microfirmware-template": "a sibling repository",
    "../sidecartridge-microfirmwares-store": "a sibling repository",
    "../master-and-commander": "a sibling repository",
    "docs/boot.md": "Booster's page, named in CLAUDE.md",
    "docs/DEPLOY-API.md": "Booster's page, named in CLAUDE.md",
    "tools/dev/testapp/": "Booster's test app, named in CLAUDE.md",
    "tools/dev/testserver.py": "Booster's test server, named in docs/booster.md",
}

# Documents taken whole from a sibling repository, as its source names: their
# paths and symbols are that repository's, so they are checked for planning
# names and links only.
TAKEN = {
    "docs/building-on-the-board.md": "vcs-rom-emulator's compact guide",
    ".claude/skills/console-test/SKILL.md": "vcs-rom-emulator's skill",
}

# What examples/hello/apply.sh takes out, and the documents that still name it.
DEMOS = "examples/hello/taken-out.txt"
DESCRIBE_DEMOS = ("docs/", ".claude/skills/", "tools/dev/README.md", "CHANGELOG.md")

TEXT_SUFFIXES = {".c", ".h", ".S", ".s", ".pio", ".py", ".sh", ".asm", ".inc",
                 ".cmake", ".txt", ".ld", ".json", ".gdb", ".cfg", ""}
PATH_SUFFIXES = (".c", ".h", ".S", ".pio", ".py", ".sh", ".asm", ".inc",
                 ".cmake", ".md", ".ld", ".json", ".gdb", ".png", ".bin",
                 ".elf", ".uf2", ".sym", ".lst", ".txt", ".cfg", ".cxx")
BUILD_DIRS = ("build/", "target/atari2600/build/")
BUILD_OUTPUTS = ("build/pal/", "build/ntsc/", "target/atari2600/build/pal/",
                 "target/atari2600/build/ntsc/")
SOURCE_ROOTS = ("rp/src/", "rp/src/include/", "target/atari2600/",
                "target/atari2600/src/", "tools/dev/", "rp/",
                "examples/hello/app/")  # where apply.sh puts them from

# A document written to be put somewhere else: its links are that place's.
PLACED = {"examples/hello/CLAUDE.app.md": "CLAUDE.md"}

# Planning names. Decisions are cited D-nn; the constraints' C-nn is left out,
# as it reads like ordinary text (a C-64).
PLANNING = [
    (re.compile(r"\bEPIC-\d+", re.I), "an epic's number"),
    (re.compile(r"\bSTORY-\d+", re.I), "a story's number"),
    (re.compile(r"(?<![\w$#-])D-\d{2}(?![\w-])"), "a decision's number"),
    (re.compile(r"docs/epics"), "the planning folder"),
    (re.compile(r"\bepic/\d+"), "a numbered work branch"),
    (re.compile(r"\b(?:epic|story|iteration) \d+\b", re.I),
     "a planning item by its number"),
]

LINK = re.compile(r"!?\[[^\]]*\]\(([^)\s]+)(?:\s+\"[^\"]*\")?\)")
CODE = re.compile(r"`([^`]+)`")
IDENT = re.compile(r"^[A-Za-z_][A-Za-z0-9_]*(\(\))?$")
PINNED = re.compile(rf"https://{re.escape(REMOTE)}/blob/([0-9a-f]{{7,40}})/"
                    r"([^#]+)(?:#(.*))?$")
# A link into the repository's files, which must be pinned to a commit (its
# pull requests and issues are links like any other).
INTO_FILES = re.compile(rf"https://{re.escape(REMOTE)}/(?:blob|tree|raw)/")


def tracked() -> list[str]:
    out = subprocess.run(["git", "-C", str(REPO), "ls-files"],
                         capture_output=True, text=True, check=True).stdout
    return out.split("\n")[:-1]


def git_show(commit: str, file: str) -> str | None:
    proc = subprocess.run(["git", "-C", str(REPO), "show", f"{commit}:{file}"],
                          capture_output=True)
    if proc.returncode != 0:
        return None
    return proc.stdout.decode(errors="replace")


def anchors(text: str) -> set[str]:
    out, fence = set(), False
    for line in text.splitlines():
        if line.lstrip().startswith("```"):
            fence = not fence
            continue
        m = None if fence else re.match(r"#{1,6} (.*)", line)
        if m:
            a = m.group(1).strip().lower()
            out.add(re.sub(r"[^a-z0-9 _-]", "", a).replace(" ", "-"))
    return out


def unfenced(text: str) -> str:
    """The text with fenced code blocks blanked, line count kept."""
    out, fence = [], False
    for line in text.split("\n"):
        if line.lstrip().startswith("```"):
            fence = not fence
            out.append("")
            continue
        out.append("" if fence else line)
    return "\n".join(out)


def looks_like_symbol(tok: str) -> bool:
    if not IDENT.match(tok):
        return False
    if tok.endswith("()"):
        return True
    if "_" in tok.strip("_"):
        return True
    # camelCase, or PascalCase with a second capital (`BankScheme`).
    return bool(re.match(r"^[a-z]+[A-Z]", tok)
                or re.match(r"^[A-Z][a-z0-9]+[A-Z]", tok))


def allowance(tok: str) -> str | None:
    """The ALLOWED entry that covers `tok`, if any."""
    for key in ALLOWED:
        if tok in (key, key.rstrip("/")) or (key.endswith("/")
                                             and tok.startswith(key)):
            return key
    return None


def demos_out(files: list[str]) -> list[str]:
    """The demos' files that are not here, in a tree they were taken out of."""
    if DEMOS not in files:
        return []
    return [f for f in (REPO / DEMOS).read_text().split() if f not in files]


def rom_names() -> set[str]:
    """The ROMs the 6502 side's Makefiles build, by name (X for X.bin)."""
    make = "".join(f.read_text() for f in (REPO / "target/atari2600").iterdir()
                   if f.name in ("Makefile", "demos.mk"))
    return set(re.findall(r"([A-Za-z0-9][\w-]*)\.bin", make))


class Checker:
    def __init__(self, files: list[str], sources_words: set[str],
                 read=None, roms: set[str] | None = None, gone=()):
        self.gone = set(gone)
        files = files + [f for f in gone if f not in files]
        self.files = set(files)
        self.dirs = set()
        for f in files:
            parts = f.split("/")[:-1]
            for i in range(1, len(parts) + 1):
                self.dirs.add("/".join(parts[:i]))
        self.names: dict[str, list[str]] = {}
        for f in files:
            self.names.setdefault(Path(f).name, []).append(f)
        self.words = sources_words
        self.roms = roms or set()
        self.read = read or (lambda p: (REPO / p).read_text())
        self.errors: list[str] = []
        self.used: set[str] = set()
        self.counts = dict(links=0, anchors=0, pinned=0, external=0, paths=0,
                           paths_built=0, paths_allowed=0, symbols=0,
                           symbols_allowed=0, planning=0, gone=0)

    def allow(self, kind: str, *toks: str) -> bool:
        for tok in toks:
            key = allowance(tok)
            if key is not None:
                self.used.add(key)
                self.counts[kind + "_allowed"] += 1
                return True
        return False

    def err(self, where: str, what: str) -> None:
        self.errors.append(f"{where}: {what}")

    def exists(self, path: str) -> bool:
        path = path.rstrip("/")
        return path in self.files or path in self.dirs

    def resolve_path(self, tok: str, base: str) -> bool:
        if self.exists(posixpath.normpath(tok)) and not tok.startswith(".."):
            return True
        rel = posixpath.normpath(posixpath.join(posixpath.dirname(base), tok))
        if not rel.startswith("..") and self.exists(rel):
            return True
        if not tok.startswith(".."):
            for root in SOURCE_ROOTS:
                if self.exists(root + tok):
                    return True
        return "/" not in tok.rstrip("/") and tok in self.names

    def built(self, tok: str) -> bool:
        """A file the 6502 side's build writes: X.bin, X.sym, X.lst of a ROM
        the Makefile builds, by name or under a build folder; or a build
        folder itself."""
        if tok in BUILD_DIRS:
            return True
        if "/" in tok and not tok.startswith(BUILD_OUTPUTS):
            return False
        stem, ext = posixpath.splitext(posixpath.basename(tok))
        return ext in (".bin", ".sym", ".lst") and stem in self.roms

    def check_file(self, path: str, text: str) -> None:
        lines = text.split("\n")
        for n, line in enumerate(lines, 1):
            # CLAUDE.md states the rule, naming the planning folder: the
            # release check leaves it out too.
            if path == "CLAUDE.md":
                break
            for rx, what in PLANNING:
                m = rx.search(line)
                if m:
                    self.counts["planning"] += 1
                    self.err(f"{path}:{n}", f"names {what}: {m.group(0)}")
        body = unfenced(text)
        # An odd backquote would pair every later code span wrongly, and
        # leave them unchecked.
        if body.count("`") % 2:
            first = next(n for n, line in enumerate(body.split("\n"), 1)
                         if line.count("`") % 2)
            self.err(f"{path}:{first}", "an odd number of backquotes in the "
                     "document (outside code blocks): the first line with one")
            return
        for m in LINK.finditer(body):
            n = body.count("\n", 0, m.start()) + 1
            self.check_link(path, n, m.group(1))
        if path in TAKEN:
            return
        for m in CODE.finditer(body):
            n = body.count("\n", 0, m.start()) + 1
            self.check_code(path, n, " ".join(m.group(1).split()))

    def check_link(self, path: str, n: int, target: str) -> None:
        where = f"{path}:{n}"
        if INTO_FILES.match(target):
            pinned = PINNED.match(target)
            if not pinned:
                self.err(where, f"a link to this repository not pinned to a "
                         f"commit: {target}")
                return
            self.counts["pinned"] += 1
            commit, file, anchor = pinned.groups()
            text = git_show(commit, file)
            if text is None:
                self.err(where, f"no {file} at commit {commit}")
            elif anchor and anchor not in anchors(text):
                self.err(where, f"no heading #{anchor} in {file} at {commit}")
            return
        if re.match(r"^[a-z]+:", target):
            self.counts["external"] += 1
            return
        self.counts["links"] += 1
        file, _, anchor = target.partition("#")
        if file:
            base = posixpath.dirname(PLACED.get(path, path))
            dest = posixpath.normpath(posixpath.join(base, file))
            if dest.startswith(".."):
                self.err(where, f"link outside the repository: {target}")
                return
            if dest in self.dirs:
                if dest + "/README.md" not in self.files:
                    if anchor:
                        self.err(where, f"a heading in a folder with no "
                                 f"README: {target}")
                    return
                dest = dest + "/README.md"
            if dest not in self.files:
                self.err(where, f"link to a missing file: {target}")
                return
        else:
            dest = path
        if anchor and dest.endswith(".md"):
            self.counts["anchors"] += 1
            if anchor not in anchors(self.read(dest)):
                self.err(where, f"link to a missing heading: {target}")

    def check_symbol(self, where: str, tok: str, name: str) -> None:
        self.counts["symbols"] += 1
        if name in self.words:
            return
        if self.allow("symbols", tok, name):
            return
        if self.gone and where.startswith(DESCRIBE_DEMOS):
            self.counts["gone"] += 1
            return
        self.err(where, f"no such symbol in the sources: {tok}")

    def check_code(self, path: str, n: int, tok: str) -> None:
        where = f"{path}:{n}"
        if "<" in tok or "*" in tok or "://" in tok:
            return
        # A call written with its arguments: `channel_start(window, banks)`.
        call = re.match(r"^([A-Za-z_]\w*)\((.+)\)$", tok)
        if call:
            if looks_like_symbol(call.group(1)):
                self.check_symbol(where, tok, call.group(1))
            return
        if " " in tok:
            return
        tok = tok.rstrip(".,;:")
        if not tok:
            return
        is_path = "/" in tok or tok.endswith(PATH_SUFFIXES)
        if is_path:
            if tok.startswith(("--", "-", "$", "+", "@")) or "=" in tok:
                return
            # A bare extension (`.sym`) names a kind of file, not a file.
            if re.fullmatch(r"\.[A-Za-z0-9]+", tok) and tok not in self.files:
                return
            self.counts["paths"] += 1
            if self.resolve_path(tok, path):
                return
            if self.built(tok):
                self.counts["paths_built"] += 1
                return
            if self.allow("paths", tok):
                return
            self.err(where, f"no such file: {tok}")
            return
        # A member: `vcsromChannel.stats`.
        member = re.fullmatch(r"([A-Za-z_]\w*)(?:\.[A-Za-z_]\w*)+", tok)
        if member:
            if looks_like_symbol(member.group(1)):
                self.check_symbol(where, tok, member.group(1))
            return
        if looks_like_symbol(tok):
            name = tok[:-2] if tok.endswith("()") else tok
            self.check_symbol(where, tok, name)


def source_words(files: list[str]) -> set[str]:
    words: set[str] = set()
    for f in files:
        p = REPO / f
        if (f.endswith(".md") or f == SELF or p.suffix not in TEXT_SUFFIXES
                or not p.is_file()):
            continue
        try:
            words.update(re.findall(r"[A-Za-z_][A-Za-z0-9_]*",
                                    p.read_text(errors="replace")))
        except OSError:
            pass
    return words


def documents(files: list[str]) -> list[str]:
    return [f for f in files if f.endswith(".md")]


def self_test() -> int:
    """Each broken fixture must fail, and the good ones pass."""
    files = ["docs/a.md", "docs/b.md", "docs/sub/README.md", "rp/src/thing.c",
             "CLAUDE.md"]
    texts = {"docs/b.md": "# B\n\n## A heading\n", "rp/src/thing.c": "",
             "docs/sub/README.md": "# Sub\n", "CLAUDE.md": "# C\n"}
    words = {"thing_start", "vcsromThing", "ThingState"}
    head = subprocess.run(["git", "-C", str(REPO), "rev-parse", "HEAD"],
                          capture_output=True, text=True).stdout.strip()
    good = ("# A\n\n[b](b.md#a-heading) `rp/src/thing.c`, `thing.c`, "
            "`thing_start()`, `vcsromThing`, `ThingState`, "
            "`thing_start(a, b)`, `vcsromThing.count`, the `.sym` file, a\n"
            "Commodore C-64, [up](../CLAUDE.md), [sub](sub/), "
            "`testrom.bin`, `build/pal/testrom.sym`, [the\nheading](b.md).\n")
    cases = {
        "the good text": (good, False),
        "a missing file": ("[x](missing.md)\n", True),
        "a missing file, the link's text across lines": (
            "[x\ny](missing.md)\n", True),
        "a missing image": ("![x](missing.png)\n", True),
        "a missing file in a link with a title": (
            "[x](missing.md \"a title\")\n", True),
        "a missing heading": ("[x](b.md#no-such-heading)\n", True),
        "a link outside the repository": ("[x](../../elsewhere.md)\n", True),
        "a missing path": ("`rp/src/missing.c`\n", True),
        "a missing path up a folder": ("`../rp/src/missing.c`\n", True),
        "a missing build output": ("`build/pal/testrom-typo.bin`\n", True),
        "a missing symbol": ("`thing_stop()`\n", True),
        "a missing camelCase symbol": ("`vcsromOther`\n", True),
        "a missing PascalCase type": ("`OtherState`\n", True),
        "a missing call with arguments": ("`thing_stop(a, b)`\n", True),
        "a missing member's structure": ("`vcsromOther.count`\n", True),
        "a stray backquote": ("a ` alone, then `rp/src/missing.c`\n", True),
        "a missing call written without spaces": ("`thing_stop(a)`\n", True),
        "a lowercase epic": ("from epic-11\n", True),
        "a ROM under a folder that is no build's": (
            "`build/wrong/testrom.bin`\n", True),
        "a link to the repository's pull request": (
            f"[x](https://{REMOTE}/pull/10)\n", False),
        "a link to a folder with no README": ("[x](../rp/src/)\n", False),
        "a missing path after a code span across lines": (
            "the `--md\n--build-only` build, and `rp/src/missing.c`\n", True),
        "a planning name": ("as STORY-03 said\n", True),
        "a decision's number": ("chosen in D-45\n", True),
        "a planning item by its number": ("in iteration 3\n", True),
        "the planning folder": ("see docs/epics\n", True),
        "a numbered work branch": ("merged from epic/11-docs\n", True),
        "a link to this repository not pinned": (
            f"[x](https://{REMOTE}/blob/main/docs/b.md)\n", True),
        "a link pinned to a missing commit": (
            f"[x](https://{REMOTE}/blob/0000000/docs/b.md)\n", True),
        "a pinned link to a missing heading": (
            f"[x](https://{REMOTE}/blob/{head}/docs/README.md#no-such)\n",
            True),
    }
    bad = 0
    for name, (text, must_fail) in cases.items():
        texts["docs/a.md"] = text
        c = Checker(files, words, read=lambda p: texts[p], roms={"testrom"})
        c.check_file("docs/a.md", text)
        failed = bool(c.errors)
        ok = failed == must_fail
        print(f"{'ok  ' if ok else 'BAD '} {name}: "
              f"{'fails' if failed else 'passes'}"
              + (f" ({c.errors[0]})" if failed else ""))
        bad += not ok
    print("self-test: " + ("PASS" if not bad else "FAIL"))
    return 1 if bad else 0


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[1])
    ap.add_argument("--self-test", action="store_true")
    args = ap.parse_args()
    if args.self_test:
        return self_test()
    files = tracked()
    gone = demos_out(files)
    c = Checker(files, source_words(files), gone=gone, roms=rom_names() | {
        Path(f).stem for f in gone if f.endswith(".asm")})
    docs = documents(files)
    for f in docs:
        c.check_file(f, (REPO / f).read_text())
    for key in ALLOWED:
        if key not in c.used and not gone:
            c.err(SELF, f"allowed but no longer referenced (remove it): {key}")
    k = c.counts
    print(f"{len(docs)} documents: {k['links']} relative links "
          f"({k['anchors']} to a heading), {k['pinned']} pinned to a commit, "
          f"{k['external']} external (not followed); {k['paths']} paths "
          f"({k['paths_built']} the build's ROMs, {k['paths_allowed']} "
          f"allowed as elsewhere); {k['symbols']} symbols "
          f"({k['symbols_allowed']} allowed as elsewhere); "
          f"{k['planning']} planning names")
    if gone:
        print(f"the demos are out: {k['gone']} symbols of theirs not looked for")
    for e in c.errors:
        print(e)
    print(f"docs_check: {len(c.errors)} problems")
    return 1 if c.errors else 0


if __name__ == "__main__":
    sys.exit(main())
