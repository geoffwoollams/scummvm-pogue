#!/bin/bash
# Tests dist/scummvm-pogue with a small game of its own (tests/game.py): no real games, no window, no sound. About half a minute.
# usage: tests/run.sh    SLOWER=N gives everything N times as long. What it made stays in build/tests/ to look at.
cd "$(dirname "$0")/.." || exit 1
work=$PWD/build/tests program=${SCUMMVM_POGUE:-$PWD/dist/scummvm-pogue/scummvm-pogue} slower=${SLOWER:-1}
rm -rf "$work"; mkdir -p "$work/games"
# no way to the real desktop, its D-Bus or its speakers, whatever a driver tries
export XDG_RUNTIME_DIR=$work/run; mkdir -m 700 "$XDG_RUNTIME_DIR"
export WAYLAND_DISPLAY=/nonexistent DBUS_SESSION_BUS_ADDRESS=unix:path=/nonexistent PIPEWIRE_REMOTE=none PULSE_SERVER=unix:/nonexistent ALSA_CONFIG_PATH=/nonexistent
unset DISPLAY XAUTHORITY LANGUAGE LANG
# nor to a real controller: only the scripts' own
export SDL_GAMECONTROLLER_IGNORE_DEVICES_EXCEPT=0xffff/0xffff
# drawn by the processor, whatever cards there are
mkdir "$work/no-cards"; export SCUMMVM_POGUE_PCI=$work/no-cards LIBGL_ALWAYS_SOFTWARE=1 __GLX_VENDOR_LIBRARY_NAME=mesa
for each in /usr/share/glvnd/egl_vendor.d/*mesa.json; do export __EGL_VENDOR_LIBRARY_FILENAMES=$each; done
python3 -I tests/game.py "$work/games"
state_of() { (cd "$work/games" && find . -print0 | sort -z | xargs -0 stat -c '%n %s %Y' | sha256sum); }
before=$(state_of)
ok() { passed=$((passed + 1)); }
bad() { failed=$((failed + 1)); echo "FAILED: $1"; }
json() { python3 -I -c 'import json, sys
d = json.load(open(sys.argv[1]))
print(eval(sys.argv[2]))' "$1" "$2" 2>&1 | tail -1; } # FILE EXPRESSION
info() { # PATH EXPRESSION EXPECTED
    local out got; out=$work/info-${1//\//-}.json
    timeout $((30 * slower)) "$program" info "$work/games/$1" > "$out" 2> /dev/null
    got=$(json "$out" "$2"); [ "$got" = "$3" ] && ok || bad "info $1: $2 is $got, not $3"
}
# play NAME PATH EXPECTED-STATUS [OPTION...] < SCRIPT, whose @ is the test's own folder
play() {
    local name=$1 path=$2 status=$3 got; shift 3
    local dir=$work/$name; mkdir -p "$dir"; sed "s#@#$dir/#g" > "$dir/script"
    env SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy HOME="$dir" SCUMMVM_POGUE_DATA="${DATA:-$dir/data}" \
        SCUMMVM_POGUE_SCRIPT="$dir/script" timeout -k 5 $((60 * slower)) "$program" launch "$path" --windowed "$@" > "$dir/out" 2> "$dir/err"
    got=$?; [ $got = "$status" ] && ok || bad "$name: exit status $got, not $status: $(head -3 "$dir/err")"
}
code() { local got; got=$(json "$work/$1/out" 'd["error"]["code"]'); [ "$got" = "$2" ] && ok || bad "$1: code $got, not $2"; }
colour() { python3 -I - "$@" <<'P'
# the colour in the middle of a PNG, as red, green or its numbers
import struct, sys, zlib
data = open(sys.argv[1], "rb").read()
width, height, depth, kind = struct.unpack(">IIBB", data[16:26])
at, packed = 8, b""
while at < len(data):
    size, name = struct.unpack(">I4s", data[at:at + 8])
    if name == b"IDAT": packed += data[at + 8:at + 8 + size]
    at += size + 12
each = {2: 3, 6: 4}[kind]
rows, before = zlib.decompress(packed), bytes(width * each)
for y in range(height // 2 + 1):
    how, row = rows[y * (width * each + 1)], bytearray(rows[y * (width * each + 1) + 1:(y + 1) * (width * each + 1)])
    for i in range(len(row)):
        a, b, c = row[i - each] if i >= each else 0, before[i], before[i - each] if i >= each else 0
        p = a + b - c
        near = min((abs(p - a), 0, a), (abs(p - b), 1, b), (abs(p - c), 2, c))[2]
        row[i] = row[i] + [0, a, b, (a + b) // 2, near][how] & 255
    before = row
r, g, b = before[width // 2 * each:width // 2 * each + 3]
print("red" if r > 100 and g < 50 and b < 50 else "green" if g > 100 and r < 50 and b < 50 else f"{r} {g} {b}")
P
}
shows() { local got; got=$(colour "$work/$1" 2> /dev/null); [ "$got" = "$2" ] && ok || bad "$1 is ${got:-nothing}, not $2"; }
log() { grep -q "$2" "$work/$1/data/log.txt" && ok || bad "$1: no \"$2\" in log.txt"; }
game=$work/games/game
part() { local number=$1; shift; { passed=0 failed=0; "$@"; echo "$passed $failed" > "$work/$number.count"; } > "$work/$number.log" 2>&1 & }

finding() {
    info game 'len(d), d[0]["engine"], d[0]["path"].split("/")[-1], d[0]["support"]' "(1, 'agi', 'game', 'unknown')"
    info game/VOL.0 'len(d), d[0]["path"].split("/")[-1]' "(1, 'game')"
    info both 'sorted(x["path"].split("/")[-1] for x in d)' "['one', 'two']"
    local each
    for each in empty photos music source other-game names disc; do info $each d '[]'; done
    info disc/game.iso 'd["error"]["code"]' unsupported-image
    info game 'd[0]["system"]' adventure
    # only the game's folder is looked through, not the one the program was started in
    if command -v strace > /dev/null; then
        strace -f -e trace=file -o "$work/looked" "$program" info "$game" > /dev/null 2>&1
        grep -q "$game" "$work/looked" && ! grep -q '"__MACOSX' "$work/looked" && ok || bad "info looked for files in the current folder"
    else echo "no strace here: which folders are looked through isn't tested"; fi
    # before the first start
    env SCUMMVM_POGUE_DATA="$work/none" "$program" saves "$game" > "$work/none.json" 2> /dev/null; [ "$(json "$work/none.json" d)" = "{'saves': [], 'shared': False}" ] && ok || bad "saves before the first start"
    info photos/index.html 'd["error"]["code"]' not-a-game
    info nothing-here 'd["error"]["code"]' missing
    "$program" version > /dev/null && ok || bad version
    "$program" update now 2> /dev/null; [ $? = 2 ] && ok || bad "update takes nothing else"
    mkdir -p "$work/pogue/a/runtime"; cp "$program" "$work/pogue/a/runtime/scummvm-pogue"
    got=$("$work/pogue/a/runtime/scummvm-pogue" update 2>&1); [ "$? $got" = "1 scummvm-pogue: this one belongs to Pogue, which updates it" ] && ok || bad "update of Pogue's own copy: $got"
    "$program" settings > "$work/settings.json"; [ "$(json "$work/settings.json" '[x["default"] for x in d if x["name"] == "--only-players"]')" = "['off']" ] && ok || bad "settings"
}
# It is red, and green from its hundredth round on; a saved game goes back
saving() {
    play saves "$game" 0 --title "A Game" <<'S'
60 shot @1.png
70 save 3
700 shot @2.png
710 load 3
760 shot @3.png
770 size 900 700
790 window @window.png
800 fullscreen on
830 fullscreen off
840 screenshot
860 quit
S
    shows saves/1.png red; shows saves/2.png green; shows saves/3.png red
    [ "$(find "$work/saves" -name 'A Game *.png' | wc -l)" = 1 ] && ok || bad "the screenshot"
    env SCUMMVM_POGUE_DATA="$work/saves/data" "$program" saves "$game" > "$work/saves.json" 2> /dev/null
    [ "$(json "$work/saves.json" 'd["shared"], len(d["saves"]) > 0')" = "(False, True)" ] && ok || bad "saves: $(cat "$work/saves.json")"
    [ -s "$work/saves/data/$(json "$work/saves.json" 'd["saves"][0]')" ] && ok || bad "saves: the first isn't there"
    # another start, and on from there
    DATA=$work/saves/data play again "$game" 0 <<'S'
700 load 3
750 shot @1.png
760 quit
S
    shows again/1.png red
    # what is broken is left alone, and the game goes on
    local each; for each in $(json "$work/saves.json" '" ".join(d["saves"])'); do [ ! -f "$work/saves/data/$each" ] || head -c 100 /dev/urandom > "$work/saves/data/$each"; done
    DATA=$work/saves/data play broken "$game" 0 <<'S'
60 load 3
700 shot @1.png
710 quit
S
    shows broken/1.png green
}
menu() {
    play menu "$game" 0 --title "A Game" --set screen=scanlines <<'S'
60 menu
80 window @menu.png
90 press circle
130 shot @1.png
140 report
150 quit
S
    [ -s "$work/menu/menu.png" ] && ok || bad "the menu's picture"
    log menu "can save 1"
    # a game that is over has saved itself, and goes on from there
    play resume "$game" 0 <<< "700 term"
    log resume "told to end"
    DATA=$work/resume/data play resume2 "$game" 0 --set resume=on <<< "40 shot @1.png
50 quit"
    shows resume2/1.png green
    play smooth "$game" 0 --set screen=smooth --set volume=50 <<< "60 shot @1.png
70 quit"
    shows smooth/1.png red
}
wrong() {
    play crash "$game" 139 <<< "30 crash"; code crash crashed
    play several "$work/games/both" 1 <<< "1 quit"; code several several-games
    play nothing "$work/games/photos" 1 <<< "1 quit"; code nothing not-a-game
    play missing "$work/games/nothing-here" 1 <<< "1 quit"; code missing missing
    play setting "$game" 1 --set screen=99 <<< "1 quit"; code setting bad-setting
    play setting2 "$game" 1 --set nothing=1 <<< "1 quit"; code setting2 bad-setting
    play roms "$game" 1 --set music=mt32 <<< "1 quit"; code roms bad-setting
    DATA=/proc/nothing play folder "$game" 1 <<< "1 quit"; code folder data-folder
    play option "$game" 2 --nonsense x <<< "1 quit"
    mkdir -p "$work/window"
    env SDL_VIDEO_DRIVER=nonsense SCUMMVM_POGUE_DATA="$work/window/data" timeout $((20 * slower)) "$program" launch "$game" > "$work/window/out" 2> /dev/null; code window no-window
    # damaged games end with an error or go on, and never crash
    local each status
    for each in cut:0 noise:1; do
        status=${each#*:} each=${each%:*}
        play $each "$work/games/$each" $status <<< "200 quit"
        [ $status = 0 ] || [[ $(json "$work/$each/out" 'd["error"]["code"]') =~ ^(game-stopped|core-failed)$ ]] && ok || bad "$each: $(cat "$work/$each/out")"
    done
}
twice() {
    DATA=$work/twice play twice-1 "$game" 0 <<< "400 quit" &
    local i; for ((i = 0; i < 300 * slower; i++)); do grep -qs "^started" "$work/twice/log.txt" && break; sleep 0.1; done
    DATA=$work/twice play twice-2 "$game" 1 <<< "1 quit"; code twice-2 already-running
    # with a data folder of its own there may be as many as one likes
    play twice-3 "$game" 0 <<< "10 quit"; wait $!
}
# The main thread is stuck and the game is told to end: how long it takes
stuck() { # NAME MOST < SCRIPT
    local name=$1 most=$2 dir=$work/$1 start took got i pid; mkdir -p "$dir"; cat > "$dir/script"
    env SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy HOME="$dir" SCUMMVM_POGUE_DATA="$dir/data" SCUMMVM_POGUE_SCRIPT="$dir/script" \
        "$program" launch "$game" --windowed > "$dir/out" 2> "$dir/err" & pid=$!
    for ((i = 0; i < 600 * slower; i++)); do grep -qs "^hang" "$dir/data/log.txt" && break; sleep 0.05; done
    sleep 0.5; start=${EPOCHREALTIME/./}; kill -TERM $pid
    while kill -0 $pid 2> /dev/null; do [ $(((${EPOCHREALTIME/./} - start) / 1000)) -lt $((30000 * slower)) ] || kill -9 $pid; sleep 0.02; done
    wait $pid; got=$?; took=$(((${EPOCHREALTIME/./} - start) / 1000))
    [ $got = 0 ] && [ $took -lt $((most * slower)) ] && ok || bad "$name: exit status $got after $took ms"
}
# The whole program is stopped for a while and carries on: the game's clock doesn't jump, and all goes on
stopped() {
    local dir=$work/stopped i pid; mkdir -p "$dir"; printf '60 shot %s/1.png\n300 shot %s/2.png\n310 quit\n' "$dir" "$dir" > "$dir/script"
    env SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy HOME="$dir" SCUMMVM_POGUE_DATA="$dir/data" SCUMMVM_POGUE_SCRIPT="$dir/script" \
        timeout --foreground $((60 * slower)) "$program" launch "$game" --windowed > "$dir/out" 2> "$dir/err" & pid=$!
    for ((i = 0; i < 300 * slower; i++)); do [ -s "$dir/1.png" ] && break; sleep 0.1; done
    pid=$(pgrep -P $pid); kill -STOP "$pid"; sleep 8; kill -CONT "$pid"; wait
    [ -s "$dir/2.png" ] && ok || bad "stopped: it didn't carry on"
}
# While a scene stands still only the game's own loop and the sound have something to do: how often each other thread wakes up
# (without those that draw, as there is no graphics card here)
still() {
    local dir=$work/still i pid most; mkdir -p "$dir"; echo "2000 quit" > "$dir/script"
    env SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy HOME="$dir" SCUMMVM_POGUE_DATA="$dir/data" SCUMMVM_POGUE_SCRIPT="$dir/script" \
        "$program" launch "$game" --windowed > "$dir/out" 2> "$dir/err" & pid=$!
    for ((i = 0; i < 300 * slower; i++)); do grep -qs "^started" "$dir/data/log.txt" && break; sleep 0.1; done
    sleep 2
    wakes() {
        local task name
        for task in /proc/$pid/task/*; do
            name=$(tr ' ' _ < "$task/comm")
            case $name in SDLAudio* | llvmpipe*) continue;; esac
            [ "${task##*/}" = $pid ] || echo "${task##*/} $name $(awk '/^voluntary/ {print $2}' "$task/status")"
        done | sort
    }
    wakes > "$dir/before"; sleep 5; wakes > "$dir/after"
    kill -TERM $pid; wait $pid
    most=$(join "$dir/before" "$dir/after" | awk '{print $5 - $3, $2}' | sort -rn | head -1)
    [ -n "$most" ] && [ "${most%% *}" -lt 30 ] && ok || bad "still: wake-ups in 5 seconds of the thread with the most: ${most:-none}"
}
hanging() {
    stuck frame 4000 <<< "50 hang frame"; log frame "ended by force"; stuck picture 4000 <<< "50 hang picture"
    # the window is closed while the driver is stuck
    play picture-close "$game" 0 <<< "50 later 0.5 close
51 hang picture"
    log picture-close "ended by force"
}

# A game that is told to end saves itself, on a disk that is slow: all of that is waited for, and what comes after it
slow() {
    local dir=$work/slow; mkdir -p "$dir"
    command -v gcc > /dev/null || { echo "no gcc here: a slow disk isn't tested"; return; }
    gcc -shared -fPIC tests/slow.c -o "$dir/slow.so" -ldl || { bad "tests/slow.c isn't built"; return; }
    SLOW_FILE=$dir/was LD_PRELOAD=$dir/slow.so play slow "$game" 0 <<< "700 term"
    [ -e "$dir/was" ] && ok || bad "slow: nothing was slow"
    log slow "^ended"
    grep -q "by force" "$dir/data/log.txt" && bad "slow: ended by force" || ok
    [ -z "$(find "$dir/data/saves" -name '*.tmp')" ] && [ -n "$(find "$dir/data/saves" -type f -size +0)" ] && ok || bad "slow: the save isn't whole"
}

# As a part of another program's window
inside() {
    command -v xvfb-run > /dev/null || { echo "no xvfb-run here: a part of a screen isn't tested"; return; }
    mkdir "$work/part"
    env SDL_VIDEO_DRIVER=x11 xvfb-run -a -s "-screen 0 1920x1080x24" python3 -I tests/part.py "$program" "$game" "$work/part" "$slower" > "$work/part/said" 2>&1
    grep -v '^[0-9]* [0-9]*$' "$work/part/said"
    read -r passed failed <<< "$(tail -n 1 "$work/part/said")"
    [[ $passed$failed =~ ^[0-9]+$ ]] || passed=0 failed=1
}

# Several copies side by side: each made-up controller (pads.c) is for one of them
players() {
    command -v xvfb-run > /dev/null && command -v cc > /dev/null || { echo "no xvfb-run or no C compiler here: whose the controllers are isn't tested"; return; }
    cc -shared -fPIC -O1 tests/pads.c -o "$work/pads.so" || { bad "tests/pads.c isn't built"; return; }
    mkdir "$work/players"
    SCREEN=1920x1080 timeout -k 5 $((300 * slower)) tests/hidden-desktop.sh x11 python3 -I tests/players.py "$program" "$game" "$work/players" "$work/pads.so" > "$work/players/said" 2>&1
    grep -v '^[0-9]* [0-9]*$' "$work/players/said"
    read -r passed failed <<< "$(grep '^[0-9]* [0-9]*$' "$work/players/said" || echo "0 1")"
}

# The window's first event is read by another thread before libdecor, which draws the window's frame on some desktops, looks for it
late() {
    local dir=$work/late; mkdir -p "$dir"
    command -v gcc > /dev/null && command -v gamescope > /dev/null && ldconfig -p | grep -q libdecor-0 || { echo "no gcc, gamescope or libdecor here: a late libdecor isn't tested"; return; }
    gcc -shared -fPIC tests/late.c -o "$dir/late.so" -ldl || { bad "tests/late.c isn't built"; return; }
    echo "60 quit" > "$dir/script"
    # (gamescope needs a graphics card's own driver)
    env -u LIBGL_ALWAYS_SOFTWARE -u __GLX_VENDOR_LIBRARY_NAME -u __EGL_VENDOR_LIBRARY_FILENAMES -u SCUMMVM_POGUE_PCI SDL_AUDIO_DRIVER=dummy HOME="$dir" SCUMMVM_POGUE_DATA="$dir/data" \
        SCUMMVM_POGUE_SCRIPT="$dir/script" LATE_FILE="$dir/times" timeout -k 5 $((40 * slower)) tests/hidden-desktop.sh wayland env LD_PRELOAD="$dir/late.so" \
        "$program" launch "$game" --windowed > "$dir/out" 2> "$dir/err"
    local got=$?; [ $got = 0 ] && ok || bad "late: exit status $got: $(head -3 "$dir/err")"
    [ -s "$dir/times" ] && ok || bad "late: nothing was late"
    grep -q "another is tried" "$dir/data/log.txt" && bad "late: it waited for the window" || ok
}

# How copies find each other, in a network with nothing else in it
searching() {
    command -v g++ > /dev/null && unshare --map-current-user --keep-caps -mn true 2> /dev/null || { echo "no compiler or no network of its own here: the search isn't tested"; return; }
    local flags="-fsanitize=address,undefined -O1 -Isrc" said
    gcc $flags -D_GNU_SOURCE -c src/peers.c -o "$work/peers.o" && g++ -std=c++17 $flags tests/sessions.cpp src/link.cpp src/net.cpp "$work/peers.o" -o "$work/sessions" || { bad "tests/sessions.cpp isn't built"; return; }
    said=$(unshare --map-current-user --keep-caps -mn bash -c "ip link set lo up; LAN_TEST_TAILSCALE=/nonexistent timeout 60 '$work/sessions'" 2>&1) && ok || bad "${said:0:2000}"
}

part 1 finding; part 2 saving; part 3 menu; part 4 wrong; part 5 twice; part 6 hanging; part 7 searching; part 8 stopped; part 9 inside; part 10 late; part 11 still; part 12 slow; part 13 players
wait
passed=0 failed=0
[ "$(state_of)" = "$before" ] && ok || bad "something was written beside a game"
for each in "$work"/*.log; do cat "$each"; read -r good not < "${each%.log}.count" || good=0 not=1; passed=$((passed + good)) failed=$((failed + not)); done
# The picture of the window and what the desktop knows it by
mkdir -p "$work/icon"
env -u VK_DRIVER_FILES HOME="$work/icon" XDG_CONFIG_HOME="$work/icon" XDG_CACHE_HOME="$work/icon/cache" SDL_AUDIO_DRIVER=dummy SCUMMVM_POGUE_DATA="$work/icon/data" \
    timeout -k 5 $((400 * ${slower:-1})) tests/hidden-desktop.sh x11 python3 -I tests/icon.py "$program" launch "$game" --windowed
case $? in 0) ok ;; 77) echo "(not tried: the window's picture or what the desktop knows it by, which needs an X server with xprop and xwininfo)" ;; *) bad "the window's picture or what the desktop knows it by" ;; esac
echo "$passed passed, $failed failed"
[ $failed = 0 ]
