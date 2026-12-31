#!/usr/bin/env bash
# Scripted live run of GalaxyEggbert under its own Xvfb display, for visual checks.
#
# Usage: tools/qa_live.sh <build-dir> <out-dir> <steps-file> [game arguments...]
#   e.g. tools/qa_live.sh build build-probe/qa-shots/pause steps.txt --mission 999
#
# The game runs from build-probe/qa-run/, whose asset directories are symlinks to the
# repository's Content/, avatars3d/, textures3d/ and worlds3d/: savedata.txt and customworlds/
# are written there, never into the build directory, where they are the player's own data.
#
# QA_LIVE_AVATARS=<dir> uses that directory as avatars3d/ (to look at re-exported models before
# they replace the committed ones). QA_LIVE_RUN=<dir> runs from that directory instead of
# build-probe/qa-run/ (its own savedata.txt), so two sessions can run checks at once.
# QA_SOUND=1 lets the game play sound (default: silent, SDL_AUDIODRIVER=dummy).
# QA_LIVE_WORLDS=<dir> uses that directory as worlds3d/ (probe worlds beside symlinks to the
# shipped ones).
#
# Steps, one per line ("#" comments allowed):
#   sleep <seconds>          wait
#   shot <name>              save <out-dir>/<name>.png, cropped to the game window
#   key <keysym...>          press and release (xdotool names: Escape, Up, F3, ...)
#   keydown <keysym> / keyup <keysym>
#   click <x> <y>            left click at window coordinates
#   mousedown <x> <y> / mouseup   hold the left button at window coordinates / let it go
#   rightdown <x> <y> / rightup   the same with the right button
#   move <x> <y>             move the mouse to window coordinates
#   moveby <dx> <dy>         move the mouse by that much (what a captured mouse gives)
#   focus                    give the game window the keyboard focus again
#   type <word>              type the word's letters (xdotool type: a typed cheat)
#   resize <w> <h>           resize the game window (QA_LIVE_SCREEN=<w>x<h> enlarges the display,
#                            default 1280x720)
set -u

if [[ $# -lt 3 ]]; then
    sed -n '2,31p' "$0" >&2
    exit 2
fi
repo="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
build="$(cd "$1" && pwd)"
out="$(mkdir -p "$2" && cd "$2" && pwd)"
steps="$(cd "$(dirname "$3")" && pwd)/$(basename "$3")"
shift 3

if [[ -z "${QA_LIVE_INNER:-}" ]]; then
    QA_LIVE_INNER=1 exec xvfb-run -a -s "-screen 0 ${QA_LIVE_SCREEN:-1280x720}x24" "$0" "$build" "$out" "$steps" "$@"
fi

run="${QA_LIVE_RUN:-$repo/build-probe/qa-run}"
mkdir -p "$run"
for d in Content avatars3d textures3d worlds3d; do
    ln -sfn "$repo/$d" "$run/$d"
done
if [[ -n "${QA_LIVE_AVATARS:-}" ]]; then
    ln -sfn "$(cd "$QA_LIVE_AVATARS" && pwd)" "$run/avatars3d"
fi
if [[ -n "${QA_LIVE_WORLDS:-}" ]]; then
    ln -sfn "$(cd "$QA_LIVE_WORLDS" && pwd)" "$run/worlds3d"
fi
# A hard link: the program runs from the run folder, as it does from a player's folder. Relinked
# every run, since the linker replaces the binary with a new file.
rm -f "$run/GalaxyEggbert"
ln "$build/GalaxyEggbert" "$run/GalaxyEggbert"

# The player's files in the run folder, not the system's per-user one (UserFolder.hpp).
run="$(cd "$run" && pwd)" # absolute: the game runs from it
export GALAXY_USER_DIR="$run"
cd "$run"
# Silent unless QA_SOUND=1: the run would otherwise play through the desktop's speakers.
audio_driver=dummy
[[ "${QA_SOUND:-}" == 1 ]] && audio_driver="${SDL_AUDIODRIVER:-}"
SDL_AUDIODRIVER="$audio_driver" SDL_VIDEODRIVER=x11 ./GalaxyEggbert "$@" > "$out/game.log" 2>&1 &
pid=$!
wid=""
for _ in $(seq 50); do
    wid=$(xdotool search --pid "$pid" 2>/dev/null | tail -1)
    [[ -n "$wid" ]] && break
    sleep 0.1
done
[[ -n "$wid" ]] && xdotool windowfocus "$wid" 2>/dev/null
geometry() { xdotool getwindowgeometry --shell "$wid" 2>/dev/null; }

while read -r cmd a b; do
    case "$cmd" in
        sleep) sleep "$a" ;;
        shot)
            eval "$(geometry)"
            import -window root -crop "${WIDTH}x${HEIGHT}+${X}+${Y}" +repage "$out/$a.png" ;;
        key) xdotool key --delay 80 $a ;;
        keydown) xdotool keydown "$a" ;;
        keyup) xdotool keyup "$a" ;;
        click)
            eval "$(geometry)"
            xdotool mousemove $((X + a)) $((Y + b)); sleep 0.2
            xdotool mousedown 1; sleep 0.15; xdotool mouseup 1 ;;
        move)
            eval "$(geometry)"
            xdotool mousemove $((X + a)) $((Y + b)) ;;
        mousedown)
            eval "$(geometry)"
            xdotool mousemove $((X + a)) $((Y + b)); sleep 0.2
            xdotool mousedown 1 ;;
        mouseup) xdotool mouseup 1 ;;
        rightdown)
            eval "$(geometry)"
            xdotool mousemove $((X + a)) $((Y + b)); sleep 0.2
            xdotool mousedown 3 ;;
        rightup) xdotool mouseup 3 ;;
        moveby) xdotool mousemove_relative -- "$a" "$b" ;;
        focus) xdotool windowfocus "$wid" 2>/dev/null ;;
        resize) xdotool windowsize "$wid" "$a" "$b" 2>/dev/null ;;
        type) xdotool type --delay 150 "$a" ;;
        "#"*|"") ;;
        *) echo "qa_live.sh: unknown step '$cmd'" >&2 ;;
    esac
done < "$steps"

kill "$pid" 2>/dev/null
sleep 1
kill -9 "$pid" 2>/dev/null
grep -E "ERROR|exception|Abort" "$out/game.log" && exit 1
exit 0
