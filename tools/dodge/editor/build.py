#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Tommy McLeroy. Part of spelunkomp.
"""The pattern editor's examples (examples.js, from tools/dodge/examples/*.json) and, with an output path, the whole
editor as one file to open anywhere (engine.js and the examples put inside index.html).
  tools/dodge/editor/build.py [ONE-FILE.html [--fragment]]"""
import glob, json, os, sys

here = os.path.dirname(os.path.abspath(__file__))
examples = [json.load(open(p)) for p in sorted(glob.glob(os.path.join(here, "..", "examples", "*.json")))]
script = ("// Made by tools/dodge/editor/build.py from tools/dodge/examples/*.json: not written by hand.\n"
          "window.DODGE_EXAMPLES = " + json.dumps(examples, indent=1) + ";\n")
open(os.path.join(here, "examples.js"), "w").write(script)
if len(sys.argv) > 1:
    page = open(os.path.join(here, "index.html")).read()
    engine = open(os.path.join(here, "engine.js")).read()
    for tag, text in (('<script src="engine.js"></script>', engine), ('<script src="examples.js"></script>', script)):
        assert tag in page, tag
        page = page.replace(tag, "<script>\n" + text.replace("</script", "<\\/script") + "</script>")
    if "--fragment" in sys.argv:
        # (for a host that wraps the page in its own document: the head's and body's contents alone)
        import re
        page = re.sub(r"(?is)<!doctype html>\s*|</?html[^>]*>\s*|</?head>\s*|</?body>\s*|<meta charset[^>]*>\s*|<meta name=\"viewport\"[^>]*>\s*", "", page)
    open(sys.argv[1], "w").write(page)
print(len(examples), "examples")
