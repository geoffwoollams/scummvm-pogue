<p align="center"><img src=".github/scummvm-pogue.svg" width="128" alt=""></p>

<h1 align="center">scummvm-pogue</h1>

<p align="center"><i>Classic adventure and role-playing games for Pogue.</i></p>

Runs most of the games that [ScummVM](https://www.scummvm.org) plays for [Pogue](https://github.com/geoffwoollams/pogue): point-and-click
adventures, role-playing games, text adventures and more, mostly from the 1980s and 1990s. It is ScummVM without its launcher: the game
opens in a window of its own, with its own name, and the program ends when the game does. You need the files of a game you own, or of one
that its makers give away.

It is for 64-bit Linux (glibc 2.35 or later) on x86-64, and needs OpenGL 3.3, in software if need be.

## Using it

```
scummvm-pogue launch "My Games/A Game" --set screen=scanlines
```

A game is a folder with its files. The other commands and options, the keys, and the games that need one more file are in
[Using it without Pogue](https://github.com/geoffwoollams/scummvm-pogue/wiki/Using-it-without-Pogue), and all the settings in [Settings](https://github.com/geoffwoollams/scummvm-pogue/wiki/Settings).

The menu (save, load, volume, screenshot, quit) opens with View+B on a controller or Shift+Esc. F11 or Alt+Enter goes in and out of full
screen. The left stick of a controller moves the pointer.

Moonbase Commander and Backyard Football 2002 can be played with others on a local network or over a VPN such as Tailscale: one opens a game,
and the others find it in the game's own list. A firewall has to let UDP ports 47770 to 47777 through. More is in
[Playing together](https://github.com/geoffwoollams/scummvm-pogue/wiki/Playing-together).

Saved games and `log.txt` live in `~/.local/share/pogue/runnerdata/scummvm-pogue/`. Nothing is ever written beside a game. When something goes wrong, see
[Troubleshooting](https://github.com/geoffwoollams/scummvm-pogue/wiki/Troubleshooting).

## Licences

scummvm-pogue's own work is under the GNU General Public License 3.0 or later ([LICENSE](LICENSE)), as is ScummVM. A release has the
licences of everything in it in `THIRD-PARTY`, and all the source beside it.

One term is added under section 7(b) of the GPL 3: the attribution **"Based on scummvm-pogue by Geoff Woollams,
https://github.com/geoffwoollams/scummvm-pogue"** must be kept in every copy, modified version and work based on it. [NOTICE](NOTICE)
says where. It is for scummvm-pogue's own work, not ScummVM's.

The source of all it is made from is in `upstream/`, as its authors have it but without parts that aren't needed, each under its own licence; `upstream.txt` lists where each is
from and which parts aren't in it. Our changes to it are in `patches/`.

The instruments of General MIDI are [GeneralUser GS](https://www.schristiancollins.com/generaluser) by S. Christian Collins.

There are no games in this repository or its releases. The names of games belong to their owners, who have no part in this project.
