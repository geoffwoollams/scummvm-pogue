#!/usr/bin/python3 -I
"""Makes a small game of its own for the tests, in the form of Sierra's AGI, and folders that aren't games.
usage: game.py FOLDER"""
import pathlib
import struct
import sys

to = pathlib.Path(sys.argv[1])


def fill(colour):  # a picture of one colour
    return bytes([0xF0, colour, 0xF8, 80, 80, 0xFF])


def when(tests, does):
    return bytes([0xFF]) + tests + bytes([0xFF]) + struct.pack("<H", len(does)) + does


STARTED, MENUS, COUNT, PICTURE = 200, 14, 60, 61  # (nothing can be saved without the flag for menus)
NOT, IS_SET, EQUAL = 0xFD, 0x07, 0x01
show = bytes([0x18, PICTURE, 0x19, PICTURE, 0x1A])  # load.pic, draw.pic, show.pic
code = (
    when(bytes([NOT, IS_SET, STARTED]), bytes([0x0C, STARTED, 0x0C, MENUS, 0x03, PICTURE, 0]) + show + bytes([0x78]))  # set, assignn, accept.input
    + bytes([0x01, COUNT])  # increment
    + when(bytes([EQUAL, COUNT, 100]), bytes([0x03, PICTURE, 1]) + show)
    + b"\0"
)
messages = b"\0" + struct.pack("<H", 2)
logic = struct.pack("<H", len(code)) + code + messages


def game(folder):
    folder.mkdir(parents=True, exist_ok=True)
    volume = b""
    for name, all_of_it in {"LOGDIR": [logic], "PICDIR": [fill(4), fill(2)], "VIEWDIR": [], "SNDDIR": []}.items():
        places = b""
        for data in all_of_it:
            places += len(volume).to_bytes(3, "big")
            volume += b"\x12\x34\0" + struct.pack("<H", len(data)) + data
        (folder / name).write_bytes(places + b"\xFF" * (768 - len(places)))
    (folder / "VOL.0").write_bytes(volume)
    # no words, and one object, "?"
    (folder / "WORDS.TOK").write_bytes(struct.pack(">H", 52) + bytes(50) + b"\0")
    key = b"Avis Durgan"
    things = struct.pack("<HB", 3, 1) + struct.pack("<HB", 3, 0) + b"?\0"
    (folder / "OBJECT").write_bytes(bytes(c ^ key[i % len(key)] for i, c in enumerate(things)))


game(to / "game")
game(to / "both/one")
game(to / "both/two")

# A game whose parts are cut off or noise
cut = to / "cut"
game(cut)
(cut / "VOL.0").write_bytes((cut / "VOL.0").read_bytes()[:20])
noise = to / "noise"
game(noise)
some = bytes((i * 7919 + (i >> 3) * 31) & 255 for i in range(5000))
for name in ("LOGDIR", "VOL.0", "WORDS.TOK", "OBJECT"):
    (noise / name).write_bytes(some)

# What isn't a game of any engine, with names some engines use
for name, files in {
    "empty": [],
    "photos": ["IMG_0001.JPG", "IMG_0002.JPG", "index.html"],
    "music": ["01.mp3", "02.ogg", "cover.png"],
    "source": ["main.c", "Makefile", "README"],
    "other-game": ["game.exe", "data.pak", "config.ini", "save.dat", "sound.dll", "resource.dat", "data.win", "readme.txt"],
    "names": ["RESOURCE.MAP", "MONKEY.000", "GAME.DAT", "SCRIPT.DAT", "INDEX", "data1.cab", "setup.exe", "start.exe", "autorun.inf"],
    "disc": ["game.iso", "game.cue", "game.bin"],
}.items():
    (to / name).mkdir(parents=True, exist_ok=True)
    for each in files:
        (to / name / each).write_bytes(some)
