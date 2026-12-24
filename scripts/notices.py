#!/usr/bin/python3 -I
"""Prints each notice of a permissive licence that is only in the comments of a folder's source, once, and where it is.
usage: notices.py FOLDER"""
import pathlib
import re
import sys

folder = pathlib.Path(sys.argv[1])
SAYS = re.compile(r"redistribution\s+and\s+use\s+in|permission\s+is\s+(hereby\s+)?granted|permission\s+to\s+use,\s+copy|provided\s+.as-is.,?\s+without|"
                  r"boost\s+software\s+license|mozilla\s+public\s+license|apache\s+license", re.I)
OURS = re.compile(r"This program is free software.*?gnu\.org/licenses/>\.", re.S)
COMMENT = re.compile(r"/\*.*?\*/|(?:^[ \t]*//[^\n]*\n)+", re.S | re.M)
seen = {}
for path in sorted(folder.rglob("*")):
    if path.suffix not in (".c", ".cpp", ".cc", ".h", ".hpp", ".inc", ".y", ".l", ".S") or not path.is_file():
        continue
    text = path.read_text("utf-8", "replace")
    if "ermi" not in text and "as-is" not in text and "icense" not in text or not SAYS.search(re.sub(r"[\s*/]+", " ", text)):
        continue
    comments = [m[0] for m in COMMENT.finditer(text)]
    for i, comment in enumerate(comments):
        lines = [re.sub(r"^\s*(/\*+|\*+/|\*|//+)?\s?|\s*\*/\s*$", "", line).rstrip() for line in comment.split("\n")]
        plain = "\n".join(lines).strip()
        flat = " ".join(plain.split())
        if not SAYS.search(flat) or len(flat) < 150:
            continue
        # a licence whose copyright is in the comment before it
        if "opyright" not in plain and i:
            before = "\n".join(re.sub(r"^\s*(/\*+|\*+/|\*|//+)?\s?|\s*\*/\s*$", "", line).rstrip() for line in comments[i - 1].split("\n")).strip()
            if "opyright" in before and len(before) < 1500 and not OURS.search(before):
                plain = before + "\n\n" + plain
        key = re.sub(r"[\W\d]+", "", plain).lower()
        seen.setdefault(key, (plain, []))[1].append(path.relative_to(folder))
for plain, places in sorted(seen.values(), key=lambda each: str(each[1][0])):
    more = f" and {len(places) - 1} more" if len(places) > 1 else ""
    print(f"---- {places[0]}{more}\n\n{plain}\n")
