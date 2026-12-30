#!/usr/bin/env bash
# Every scenario of tools/autoplay/net/, one after another, each with the settings it is meant for
# (docs/handbook/09-multiplayer.md): one line each, PASS or FAIL. About 20 minutes, 10 more with the
# long match.
#
# Usage: tools/net_all.sh <build-dir> [scenario...]
#   e.g. tools/net_all.sh build
#        tools/net_all.sh build bomb four
#        NET_OTHER=<released build> NET_OTHER_PLAYERS=Ann tools/net_all.sh build
# "soak" (the long match) is played only when it is named.
# NET_OUT=<dir> the logs (build-probe/net-all by default); the other variables as tools/net_players.sh.
set -u
if [[ $# -lt 1 ]]; then
    sed -n '2,12p' "$0" >&2
    exit 2
fi
repo="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
build="$(cd "$1" && pwd)"
shift
scenarios=("$@")
[[ ${#scenarios[@]} == 0 ]] && scenarios=(start bomb laid shot vehicle cloud rematch three four time watch custom rejoin)
out="${NET_OUT:-$repo/build-probe/net-all}"
net="$repo/tools/autoplay/net"
mkdir -p "$out"

status=0
play() { # <name> <player>... with the settings in the environment
    local name="$1" scripts=()
    shift
    for player in "$@"; do scripts+=("$net/${name}_$player.txt"); done
    local expect=()
    [[ -f "$net/$name.expect" ]] && expect=(NET_EXPECT="$net/$name.expect")
    if env ${expect[@]+"${expect[@]}"} NET_OUT="$out/$name" "$repo/tools/net_players.sh" "$build" "${scripts[@]}" > "$out/$name.txt" 2>&1; then
        echo "PASS  $name"
    else
        echo "FAIL  $name  ($out/$name.txt)"
        grep '^FAIL' "$out/$name.txt" | sed 's/^/      /'
        status=1
    fi
}

for scenario in "${scenarios[@]}"; do
    case "$scenario" in
    bomb) NET_LIVES=1 play bomb host join ;;
    cloud) NET_WORLD=205 play cloud host join ;;
    rematch) NET_WORLD=205 NET_LIVES=0 play rematch host join ;;
    start | laid | shot | vehicle) play "$scenario" host join ;;
    three | watch) NET_LIVES=0 play "$scenario" ann ben cid ;;
    four) NET_LIVES=0 play four ann ben cid dan ;;
    time) NET_SECONDS=40 play time ann ben cid ;;
    custom) NET_CUSTOM="$repo/worlds3d/world011.vwr" play custom host join ;;
    rejoin) NET_TIMEOUT=360 NET_REJOIN="70 $net/rejoin_cid2.txt" play rejoin ann ben cid ;;
    soak) NET_TIMEOUT=780 play soak ann ben cid dan ;;
    *) echo "FAIL  $scenario  (no such scenario)"; status=1 ;;
    esac
done
exit $status
