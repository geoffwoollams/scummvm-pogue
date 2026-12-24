#!/usr/bin/env python3
"""Take files out of a folder that cargo vendor wrote, and out of each crate's list of them: without.py FOLDER < PATTERNS
A pattern is /CRATE/PATH, with * and ?. Says what it took out."""
import json
import pathlib
import sys

folder = pathlib.Path(sys.argv[1])
for pattern in sys.stdin.read().split():
    if not pattern.startswith("/"): continue
    for file in sorted(folder.glob(pattern[1:])):
        file.unlink()
        crate = folder / file.relative_to(folder).parts[0]
        listed = crate / ".cargo-checksum.json"
        content = json.loads(listed.read_text())
        content["files"].pop(str(file.relative_to(crate)), None)
        listed.write_text(json.dumps(content, separators=(",", ":")))
        print(file.relative_to(folder))
