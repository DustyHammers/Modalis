#!/usr/bin/env python3
"""Header names shared by Modalis and Cymbalis (the submodule) must never be resolved by include order.

Modalis's targets see Modalis's headers (plugin/, plugin/dsp/, plugin/ui/) and, through the targets
they link, the headers Cymbalis's targets export (shared/cymbal/, shared/cymbal_ui/, plugin/dsp/,
shared/dhpool/ under third_party/cymbalis). The cymbal page's sources (shared/cymbal_ui/*.cpp, an
INTERFACE library) also compile inside Modalis's plugin target, with its include directories. Where
both trees have a header of the same name (Engine.h and Json.h today),
an `#include "Name.h"` finds the including file's own folder first and then whichever include
directory comes first, so it could pick up the other tree's header. This checks, for every such
shared name:

  1. no Modalis source (plugin/, tools/) includes it by its bare name, unless the file sits in the
     folder that holds Modalis's own copy (Modalis's sources include them as dsp/Engine.h, dsp/Json.h);
  2. no Cymbalis header a Modalis source reaches (its includes followed through Cymbalis's folders),
     and no cymbal page source compiled in Modalis's target, includes it by its bare name from a
     folder without its own copy.

Exit 1 with the offending lines, else 0. docs/BUILDS.md, "The cymbals in the build".
"""
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CYM = os.path.join(ROOT, "third_party", "cymbalis")
MODALIS_DIRS = [os.path.join(ROOT, d) for d in ("plugin", "plugin/dsp", "plugin/ui")]
CYMBALIS_DIRS = [os.path.join(CYM, d) for d in ("shared/cymbal", "shared/cymbal_ui", "plugin/dsp", "shared/dhpool")]
# Cymbalis sources compiled inside Modalis's targets (the cymbal page: an INTERFACE library's sources)
CYMBALIS_SOURCES_IN_MODALIS = os.path.join(CYM, "shared", "cymbal_ui")
INCLUDE = re.compile(r'^\s*#\s*include\s+"([^"]+)"')


def headers(dirs):
    names = {}
    for d in dirs:
        if os.path.isdir(d):
            for f in os.listdir(d):
                if f.endswith((".h", ".hpp")):
                    names.setdefault(f, []).append(d)
    return names


def includes(path):
    with open(path, encoding="utf-8", errors="replace") as f:
        for n, line in enumerate(f, 1):
            m = INCLUDE.match(line)
            if m:
                yield n, m.group(1)


def main():
    mod = headers(MODALIS_DIRS)
    cym = headers(CYMBALIS_DIRS)
    shared = sorted(set(mod) & set(cym))
    errors = []

    # 1. Modalis's own sources
    sources = []
    for top in ("plugin", "tools"):
        for dirpath, _, files in os.walk(os.path.join(ROOT, top)):
            sources += [os.path.join(dirpath, f) for f in files if f.endswith((".h", ".hpp", ".cpp", ".mm"))]
    reached = []
    for src in sorted(sources):
        here = os.path.dirname(src)
        for n, inc in includes(src):
            if "/" not in inc and inc in shared and not os.path.isfile(os.path.join(here, inc)):
                errors.append(f"{os.path.relpath(src, ROOT)}:{n}: #include \"{inc}\" (both trees have {inc}: include Modalis's by its folder)")
            if "/" not in inc and inc in cym and inc not in mod:
                reached += [os.path.join(d, inc) for d in cym[inc]]

    # 2. Cymbalis's headers that Modalis's sources reach, and the cymbal page's sources Modalis compiles
    if os.path.isdir(CYMBALIS_SOURCES_IN_MODALIS):
        reached += [os.path.join(CYMBALIS_SOURCES_IN_MODALIS, f) for f in sorted(os.listdir(CYMBALIS_SOURCES_IN_MODALIS))
                    if f.endswith(".cpp")]
    seen = set()
    while reached:
        h = os.path.normpath(reached.pop())
        if h in seen or not os.path.isfile(h):
            continue
        seen.add(h)
        here = os.path.dirname(h)
        for n, inc in includes(h):
            if "/" in inc:
                reached.append(os.path.join(here, inc))
                continue
            if os.path.isfile(os.path.join(here, inc)):
                reached.append(os.path.join(here, inc))
                continue
            if inc in shared:
                errors.append(f"{os.path.relpath(h, ROOT)}:{n}: #include \"{inc}\" from a folder without it, reached from Modalis "
                              f"(both trees have {inc}: Cymbalis's header would get whichever comes first)")
            reached += [os.path.join(d, inc) for d in cym.get(inc, [])]

    print("header names in both trees:", ", ".join(shared) if shared else "none")
    print(f"Cymbalis headers and sources Modalis's sources reach or compile: {len(seen)}")
    for e in errors:
        print("error:", e)
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
