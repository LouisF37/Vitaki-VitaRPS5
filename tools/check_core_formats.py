#!/usr/bin/env python3
"""Fails when a printf-style format that reaches newlib uses a C99 length modifier.

The Vita build links newlib without C99 printf formats: %zu, %jd and %td are not understood.
The modifier is printed as a letter, consumes no argument, and every later argument shifts by one.
(%hhu is read as %hu there: wrong width, no shift, so it is not flagged.)
A %s after it then reads a number as a pointer, which is how VitaPlay 0.1.2 crashed on its first
PS5/MSG log line. Host tests use glibc and cannot see this, so this check reads the sources.

Checked:
  - every string literal in lib/ (the Chiaki core logs through vsnprintf in lib/src/log.c);
  - in vita/, the string literals passed to newlib's printf family and to the Chiaki core log
    (chiaki_log, CHIAKI_LOG*). The LOGD/LOGE/LOGW macros format with sceClibSnprintf, which
    understands these modifiers, and are not checked. Vendored code (third_party) is skipped.

Usage: tools/check_core_formats.py [repo root]. Exit status 1 when a format is found.
"""

import os
import re
import sys

NEWLIB_CALLS = {
    "printf", "sprintf", "snprintf", "vprintf", "vsprintf", "vsnprintf",
    "fprintf", "vfprintf", "asprintf", "vasprintf", "dprintf",
    "chiaki_log", "CHIAKI_LOGV", "CHIAKI_LOGD", "CHIAKI_LOGI", "CHIAKI_LOGW", "CHIAKI_LOGE",
}
BAD_LENGTHS = {"j", "z", "t"}
SPEC = re.compile(r"%(?:%|[-+ #0']*(?:\*|\d+)?(?:\.(?:\*|\d+)?)?(hh|h|ll|l|L|q|j|z|t)?([diouxXeEfFgGaAcspn]))")
SOURCE_EXT = (".c", ".h", ".cpp", ".hpp")


def tokenize(text):
    """Yields (kind, value, line) with kind in ident, str, punct. Comments are skipped."""
    i, n, line = 0, len(text), 1
    while i < n:
        c = text[i]
        if c == "\n":
            line += 1
            i += 1
        elif c.isspace():
            i += 1
        elif text.startswith("//", i):
            while i < n and text[i] != "\n":
                i += 1
        elif text.startswith("/*", i):
            end = text.find("*/", i + 2)
            end = n if end < 0 else end + 2
            line += text.count("\n", i, end)
            i = end
        elif c == '"' or c == "'":
            start_line, j = line, i + 1
            while j < n and text[j] != c:
                if text[j] == "\\":
                    j += 1
                if j < n and text[j] == "\n":
                    line += 1
                j += 1
            if c == '"':
                yield ("str", text[i + 1:j], start_line)
            i = j + 1
        elif c.isalpha() or c == "_":
            j = i
            while j < n and (text[j].isalnum() or text[j] == "_"):
                j += 1
            yield ("ident", text[i:j], line)
            i = j
        else:
            yield ("punct", c, line)
            i += 1


def literals(tokens):
    """Joins adjacent string literals; yields (text, line). Other tokens pass through."""
    pending = None
    for tok in tokens:
        if tok[0] == "str":
            pending = (pending[0] + tok[1], pending[1]) if pending else (tok[1], tok[2])
            continue
        if pending:
            yield ("str", pending[0], pending[1])
            pending = None
        yield tok
    if pending:
        yield ("str", pending[0], pending[1])


def bad_specs(fmt):
    return [m.group(0) for m in SPEC.finditer(fmt) if m.group(1) in BAD_LENGTHS]


def check_file(path, everything):
    with open(path, encoding="utf-8", errors="replace") as f:
        tokens = list(literals(tokenize(f.read())))
    problems = []
    if everything:
        for kind, value, line in tokens:
            if kind == "str" and bad_specs(value):
                problems.append((line, value, bad_specs(value)))
        return problems
    i = 0
    while i < len(tokens):
        kind, value, _ = tokens[i]
        if kind == "ident" and value in NEWLIB_CALLS and i + 1 < len(tokens) and tokens[i + 1][1] == "(":
            depth, j = 0, i + 1
            while j < len(tokens):
                if tokens[j][0] == "punct" and tokens[j][1] == "(":
                    depth += 1
                elif tokens[j][0] == "punct" and tokens[j][1] == ")":
                    depth -= 1
                    if depth == 0:
                        break
                elif tokens[j][0] == "str" and bad_specs(tokens[j][1]):
                    problems.append((tokens[j][2], tokens[j][1], bad_specs(tokens[j][1])))
                j += 1
            i = j
        i += 1
    return problems


def main():
    root = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(__file__), "..")
    found = 0
    for top, everything in (("lib", True), ("vita", False)):
        for dirpath, dirs, files in os.walk(os.path.join(root, top)):
            dirs[:] = [d for d in dirs if d not in ("third_party", "third-party")]
            for name in sorted(files):
                if not name.endswith(SOURCE_EXT):
                    continue
                path = os.path.join(dirpath, name)
                for line, fmt, specs in check_file(path, everything):
                    found += 1
                    rel = os.path.relpath(path, root)
                    print("%s:%d: %s in \"%s\"" % (rel, line, " ".join(specs), fmt[:100]))
    if found:
        print("%d format(s) use %%z/%%j/%%t where newlib formats them: use %%u/%%llu and a cast." % found)
        return 1
    print("core formats: ok")
    return 0


if __name__ == "__main__":
    sys.exit(main())
