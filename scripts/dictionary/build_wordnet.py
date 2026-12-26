#!/usr/bin/env python3
"""Builds a StarDict English dictionary from the WordNet 3.0 database files.

  python build_wordnet.py /usr/share/wordnet OUTPUT_FOLDER

Copy OUTPUT_FOLDER to /dictionaries/ on the SD card. Irregular forms (went, mice, better) go in the
.syn file, so the reader finds go, mouse and good.
"""

import html
import re
import struct
import sys
from collections import defaultdict
from pathlib import Path

NAME = "wordnet"
POS_FILES = {"noun": "noun", "verb": "verb", "adjective": "adj", "adverb": "adv"}
POS_BY_SENSE_KEY = {"1": "noun", "2": "verb", "3": "adjective", "4": "adverb", "5": "adjective"}


def read_synsets(path):
    synsets = {}
    for line in path.read_text("latin-1").splitlines():
        if line.startswith("  "):
            continue
        data, gloss = line.split(" | ", 1)
        fields = data.split()
        words = [re.sub(r"\((a|p|ip)\)$", "", w).replace("_", " ") for w in fields[4 : 4 + 2 * int(fields[3], 16) : 2]]
        synsets[fields[0]] = (words, gloss.strip())
    return synsets


def format_sense(lemma, words, gloss):
    parts = re.split(r'; (?=")', gloss)
    text = html.escape(parts[0].rstrip("; "), quote=False)
    for example in parts[1:]:
        text += "<br><i>" + html.escape(example.rstrip("; "), quote=False) + "</i>"
    others = [w for w in words if w.lower() != lemma]
    if others:
        text += "<br>Also: " + html.escape(", ".join(others), quote=False)
    return f"<li>{text}</li>"


def main():
    source, output = Path(sys.argv[1]), Path(sys.argv[2])

    usage = defaultdict(int)  # (lemma, part of speech) -> how often WordNet's sample texts use it
    for line in (source / "cntlist.rev").read_text("latin-1").splitlines():
        key, _, count = line.split()
        lemma, rest = key.split("%")
        usage[lemma, POS_BY_SENSE_KEY[rest[0]]] += int(count)

    entries = defaultdict(list)
    headwords = {}
    irregular = {("does", "do")}  # missing from WordNet's own list
    for pos, suffix in POS_FILES.items():
        synsets = read_synsets(source / f"data.{suffix}")
        for line in (source / f"index.{suffix}").read_text("latin-1").splitlines():
            if line.startswith("  "):
                continue
            fields = line.split()
            lemma = fields[0].replace("_", " ")
            senses = [synsets[offset] for offset in fields[-int(fields[2]) :]]
            headwords.setdefault(lemma, next((w for words, _ in senses for w in words if w.lower() == lemma), lemma))
            body = "".join(format_sense(lemma, words, gloss) for words, gloss in senses)
            entries[lemma].append((-usage[fields[0], pos], f"<h3>{pos}</h3><ol>{body}</ol>"))
        for line in (source / f"{suffix}.exc").read_text("latin-1").splitlines():
            form, *bases = (word.replace("_", " ") for word in line.split())
            irregular.update((form, base) for base in bases if base != form)

    def order(word):
        raw = word.encode()
        return raw.lower(), raw

    output.mkdir(parents=True, exist_ok=True)
    index, definitions, ordinals = bytearray(), bytearray(), {}
    for ordinal, lemma in enumerate(sorted(entries, key=lambda w: order(headwords[w]))):
        body = "".join(text for _, text in sorted(entries[lemma], key=lambda e: e[0])).encode()
        index += headwords[lemma].encode() + b"\0" + struct.pack(">II", len(definitions), len(body))
        definitions += body
        ordinals[lemma] = ordinal
    synonyms = sorted(((f, b) for f, b in irregular if b in ordinals), key=lambda s: (order(s[0]), order(s[1])))

    (output / f"{NAME}.idx").write_bytes(index)
    (output / f"{NAME}.dict").write_bytes(definitions)
    (output / f"{NAME}.syn").write_bytes(
        b"".join(f.encode() + b"\0" + struct.pack(">I", ordinals[b]) for f, b in synonyms)
    )
    (output / f"{NAME}.ifo").write_text(
        "StarDict's dict ifo file\nversion=2.4.2\nbookname=WordNet 3.0\n"
        f"wordcount={len(ordinals)}\nsynwordcount={len(synonyms)}\nidxfilesize={len(index)}\nsametypesequence=h\n"
    )
    print(f"{len(ordinals)} words, {len(synonyms)} irregular forms, {len(definitions)} bytes of definitions")


if __name__ == "__main__":
    main()
