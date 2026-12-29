#!/usr/bin/env python3
"""Builds a StarDict Kannada-English dictionary from the Alar corpus by V. Krishna.

  git clone https://github.com/alar-dict/data alar
  pip install pyyaml
  python build_alar.py alar OUTPUT_FOLDER

Copy OUTPUT_FOLDER to /dictionaries/ on the SD card.

Alar is under the Open Database License (ODbL) 1.0. The files made here are a derivative database, so they are under
the same licence: pass them on with LICENSE.txt and README.txt, free of technical locks, and offer them (or this
script) free of charge to everyone who gets a reader with them.
"""

import html
import struct
import sys
import unicodedata
from collections import defaultdict
from itertools import groupby
from pathlib import Path

import yaml

NAME = "alar"
BOOK_NAME = "Alar by V. Krishna, alar.ink (ODbL 1.0)"
README = """\
Alar: Kannada-English dictionary
================================

(c) V. Krishna. https://alar.ink

This dictionary contains information from Alar (https://github.com/alar-dict/data), which is made available here
under the Open Database License (ODbL) 1.0: https://opendatacommons.org/licenses/odbl/1-0/
The full text is in LICENSE.txt. Keep both files with the dictionary when you pass it on.

What was changed from the original corpus ({entries} entries):
- converted from YAML to the StarDict format, for e-readers;
- entries with the same spelling were put together, giving {words} headwords;
- invisible joiner characters (U+200C, U+200D) were removed from headwords, and text was put in Unicode form NFC;
- the ID numbers, phonetic notation, origin and notes were left out.
No definition was reworded.

This changed version is under the same licence, and free. You can make it yourself from the original corpus with
https://github.com/govindndivekar/T5S3-Reader-Ind-Reg/blob/master/scripts/dictionary/build_alar.py
"""


def clean(text):
    return " ".join(unicodedata.normalize("NFC", str(text or "")).split())


def main():
    source, output = Path(sys.argv[1]), Path(sys.argv[2])
    loader = getattr(yaml, "CSafeLoader", yaml.SafeLoader)
    corpus = yaml.load((source / "alar.yml").read_text("utf-8"), Loader=loader)

    words = defaultdict(list)
    for entry in corpus:
        headword = clean(entry["entry"]).replace("\u200c", "").replace("\u200d", "")
        senses = [(clean(d.get("type")), clean(d["entry"])) for d in entry["defs"] or []]
        if headword and senses and len(headword.encode()) < 256:
            words[headword] += senses

    output.mkdir(parents=True, exist_ok=True)
    index, definitions = bytearray(), bytearray()
    for headword in sorted(words, key=lambda w: (w.encode().lower(), w.encode())):
        body = ""
        for kind, senses in groupby(words[headword], key=lambda sense: sense[0]):
            items = "".join(f"<li>{html.escape(text, quote=False)}</li>" for _, text in senses)
            body += f"<h3>{html.escape(kind, quote=False)}</h3><ol>{items}</ol>"
        data = body.encode()
        index += headword.encode() + b"\0" + struct.pack(">II", len(definitions), len(data))
        definitions += data

    (output / f"{NAME}.idx").write_bytes(index)
    (output / f"{NAME}.dict").write_bytes(definitions)
    (output / f"{NAME}.ifo").write_text(
        f"StarDict's dict ifo file\nversion=2.4.2\nbookname={BOOK_NAME}\nauthor=V. Krishna\n"
        f"website=https://alar.ink\nwordcount={len(words)}\nidxfilesize={len(index)}\nsametypesequence=h\n",
        "utf-8",
    )
    (output / "LICENSE.txt").write_bytes((source / "LICENSE").read_bytes())
    (output / "README.txt").write_text(README.format(entries=len(corpus), words=len(words)), "utf-8")
    print(f"{len(words)} words, {len(index)} + {len(definitions)} bytes")


if __name__ == "__main__":
    main()
