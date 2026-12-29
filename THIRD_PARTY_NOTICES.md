# Third-Party Notices

## LilyGo-EPD47 display driver

The `lilygo-epd47-s3` build links display-driver code from
[Xinyuan-LilyGO/LilyGo-EPD47](https://github.com/Xinyuan-LilyGO/LilyGo-EPD47),
pinned in `platformio.ini` to commit
`f0ff4a98e5cb60f98a46dbc09b511dc4534aae43`.

That upstream repository is licensed under the GNU General Public License,
version 3 (GPL-3.0). The repository's MIT license continues to apply to the
original project sources, but a distributed EPD47 firmware binary is a combined
work that includes the GPL driver and must be distributed in compliance with
GPL-3.0.

Anyone publishing `firmware-lilygo-epd47-s3.bin` must also provide the complete
corresponding source used for that build, including the pinned LilyGo-EPD47
driver source, build configuration, scripts, notices, and any local changes.
Publishing only a link to the upstream repository is not a substitute for
providing the corresponding source. The T5S3 build does not link this driver.

## Word game word lists

`lib/WordGame/WordGameWords.cpp` is made from
[SCOWL](http://wordlist.sourceforge.net/) (Spell Checker Oriented Word Lists)
2020.12.07 by `scripts/wordgame/build_word_lists.py`. Its full notice, with
those of its sources, is in `lib/WordGame/SCOWL-COPYRIGHT.txt`.

## Alar Kannada-English dictionary

The optional Kannada dictionary for the SD card is made by
`scripts/dictionary/build_alar.py` from [Alar](https://alar.ink), (c) V. Krishna
(corpus: <https://github.com/alar-dict/data>). It contains information from Alar,
which is made available here under the
[Open Database License (ODbL) 1.0](https://opendatacommons.org/licenses/odbl/1-0/).

The dictionary is not part of the firmware. The converted files are a derivative
database under the same licence. Anyone who passes them on must keep the licence
and the credit with them, offer the converted dictionary (or this script) free of
charge, and put no technical lock on it. The full licence text and a list of the
changes go into the dictionary folder as `LICENSE.txt` and `README.txt`.
