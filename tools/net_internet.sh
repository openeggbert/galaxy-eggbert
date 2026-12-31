#!/usr/bin/env bash
# Internet games through a gamer services server (Q-022), on this machine: a disposable server
# (cna-gamer-services-server, built out of its repository: tools/net_internet.sh's caller names the
# tree) on 127.0.0.1 in plain HTTP (--insecure-loopback), the title galaxy-eggbert and the accounts
# ann, ben, cid, dan (gamertags Ann ..., passwords <name>-password), then tools/net_players.sh with
# NET_SERVER: each types his account in and the games go through the server's relay.
#
# Usage: tools/net_internet.sh <build-dir> <server-build-dir> <host-script> <join-script>...
#   e.g. tools/net_internet.sh build build-probe/gss tools/autoplay/net/bomb_host.txt \
#            tools/autoplay/net/bomb_join.txt
# NET_SERVER_PORT=<port> (47931 by default); the other NET_* as tools/net_players.sh.
# NET_TLS=1: the server as on the internet, encrypted, at "localhost" with a certificate made for this run
# (openssl), which the players are told to trust (GALAXY_NET_CERTIFICATES; versions up to 0.5.0 cannot be).
# NET_RESTART="<seconds> <seconds>": that long after its start the server is stopped, that much later
# started again.
set -u
if [[ $# -lt 4 ]]; then
    sed -n '2,18p' "$0" >&2
    exit 2
fi
repo="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
build="$1"
server="$(cd "$2" && pwd)"
shift 2
out="${NET_OUT:-$repo/build-probe/net-internet}"
mkdir -p "$out"
out="$(cd "$out" && pwd)"
port="${NET_SERVER_PORT:-47931}"
db="$out/service.sqlite3"
rm -f "$db" "$db-wal" "$db-shm"
admin="$server/cna-gamer-services-admin"
"$admin" "$db" title galaxy-eggbert "Galaxy Eggbert" > /dev/null || exit 1
for user in ann ben cid dan; do
    echo "$user-password" | "$admin" "$db" user "$user" "${user^}" > /dev/null || exit 1
done
address="127.0.0.1:$port"
security=(--insecure-loopback)
if [[ -n "${NET_TLS:-}" ]]; then
    openssl req -x509 -newkey ec -pkeyopt ec_paramgen_curve:P-256 -nodes -days 2 -subj /CN=localhost \
        -addext "subjectAltName=DNS:localhost" -keyout "$out/key.pem" -out "$out/certificate.pem" 2> /dev/null || exit 1
    security=(--cert "$out/certificate.pem" --key "$out/key.pem")
    address="localhost:$port"
    export GALAXY_NET_CERTIFICATES="$out/certificate.pem"
fi
start() {
    "$server/cna-gamer-services-server" --database "$db" "${security[@]}" --port "$port" >> "$out/server.txt" 2>&1 &
    echo $! > "$out/server.pid"
}
stop() { kill "$(cat "$out/server.pid")" 2>/dev/null; }
: > "$out/server.txt"
start
restarts=""
if [[ -n "${NET_RESTART:-}" ]]; then
    read -r after pause <<< "$NET_RESTART"
    ( sleep "$after"; stop; echo "stopped by NET_RESTART" >> "$out/server.txt"; sleep "$pause"; start; wait ) &
    restarts=$!
fi
trap '[[ -n "$restarts" ]] && kill "$restarts" 2>/dev/null; stop; wait 2>/dev/null' EXIT
for ((t = 0; t < 100; ++t)); do
    (exec 3<>"/dev/tcp/127.0.0.1/$port") 2>/dev/null && break
    sleep 0.1
done
NET_SERVER="$address" NET_OUT="$out" "$repo/tools/net_players.sh" "$build" "$@"
