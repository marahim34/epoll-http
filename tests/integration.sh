#!/usr/bin/env bash
# End-to-end tests: start the real server and talk to it over TCP.
set -euo pipefail

BIN=${1:-./epoll-http}
MODEL=${MODEL:-blocking}
PORT=${PORT:-18080}
failures=0
echo "== model: $MODEL"

"$BIN" -m "$MODEL" "$PORT" >/dev/null &
server=$!
trap 'kill $server 2>/dev/null || true' EXIT

# Wait until the server accepts connections.
for _ in $(seq 50); do
    if curl -s -o /dev/null --max-time 1 "http://127.0.0.1:$PORT/"; then break; fi
    sleep 0.1
done

expect_status() { # description, expected status, then the raw request
    local desc=$1 want=$2 got
    got=$(printf '%b' "$3" | timeout 5 nc -q 1 127.0.0.1 "$PORT" | head -1 | cut -d' ' -f2 || true)
    if [[ "$got" == "$want" ]]; then
        echo "ok   $desc"
    else
        echo "FAIL $desc: expected $want, got '${got}'"
        failures=$((failures + 1))
    fi
}

expect_status "GET / returns 200"          200 'GET / HTTP/1.1\r\nHost: x\r\n\r\n'
expect_status "unknown path returns 404"   404 'GET /missing HTTP/1.1\r\nHost: x\r\n\r\n'
expect_status "POST returns 405"           405 'POST / HTTP/1.1\r\nHost: x\r\n\r\n'
expect_status "garbage returns 400"        400 'not http at all\r\n\r\n'
expect_status "HTTP/2.0 returns 400"       400 'GET / HTTP/2.0\r\n\r\n'

# A request split across several TCP writes must still be read as one.
got=$( (printf 'GET / HT'; sleep 0.2; printf 'TP/1.1\r\nHo'; sleep 0.2; printf 'st: x\r\n\r\n') \
       | nc -q 1 127.0.0.1 "$PORT" | head -1 | cut -d' ' -f2)
if [[ "$got" == 200 ]]; then echo "ok   request split across writes"; else
    echo "FAIL request split across writes: got '$got'"; failures=$((failures + 1)); fi

# Headers larger than the 8 KiB buffer are rejected instead of overflowing it.
big=$(head -c 9000 /dev/zero | tr '\0' 'a')
expect_status "oversized headers return 400" 400 "GET / HTTP/1.1\r\nX-Big: $big\r\n\r\n"

# A client that disconnects without reading the response must not kill the server.
printf 'GET / HTTP/1.1\r\n\r\n' | nc -q 0 127.0.0.1 "$PORT" >/dev/null || true
expect_status "server survives an early disconnect" 200 'GET / HTTP/1.1\r\n\r\n'

body=$(curl -s --max-time 5 "http://127.0.0.1:$PORT/" || true)
if [[ "$body" == "hello from epoll-http" ]]; then echo "ok   response body"; else
    echo "FAIL response body: '$body'"; failures=$((failures + 1)); fi

# --- Concurrency ---------------------------------------------------------
# A client that connects and then sends nothing. In the blocking model the
# server is stuck in read() on it, so nobody else is served until it leaves.
exec {idle}<>"/dev/tcp/127.0.0.1/$PORT"
sleep 0.2
if curl -s -o /dev/null --max-time 2 "http://127.0.0.1:$PORT/"; then served=yes; else served=no; fi
exec {idle}>&-
if [[ "$MODEL" == blocking ]]; then
    if [[ $served == no ]]; then echo "ok   an idle client blocks everyone (the blocking model's known limit)"
    else echo "FAIL blocking model served a client while another was idle?"; failures=$((failures + 1)); fi
else
    if [[ $served == yes ]]; then echo "ok   an idle client does not block others"
    else echo "FAIL an idle client blocked other clients"; failures=$((failures + 1)); fi
fi

# Thread pool with 1 worker and room for 1 queued client: the first idle
# client occupies the worker, the second waits in the queue, so a third must
# get an immediate 503 instead of waiting.
if [[ "$MODEL" == pool ]]; then
    port2=$((PORT + 1))
    "$BIN" -m pool -w 1 -q 1 "$port2" >/dev/null &
    small=$!
    for _ in $(seq 50); do (exec 3<>"/dev/tcp/127.0.0.1/$port2") 2>/dev/null && break; sleep 0.1; done
    sleep 1.2   # let the probe connection above be served and closed
    exec {a}<>"/dev/tcp/127.0.0.1/$port2"; sleep 0.2
    exec {b}<>"/dev/tcp/127.0.0.1/$port2"; sleep 0.2
    code=$(curl -s -o /dev/null -w '%{http_code}' --max-time 2 "http://127.0.0.1:$port2/" || true)
    exec {a}>&- {b}>&-
    kill $small 2>/dev/null || true
    if [[ "$code" == 503 ]]; then echo "ok   full queue answers 503 at once"
    else echo "FAIL full queue: expected 503, got '$code'"; failures=$((failures + 1)); fi
fi

# Event-loop models: one thread holds hundreds of idle clients and still
# serves a new request. (The thread model passes too, at one thread each.)
case "$MODEL" in poll|epoll|epoll-et)
    fds=()
    for _ in $(seq 300); do exec {f}<>"/dev/tcp/127.0.0.1/$PORT"; fds+=("$f"); done
    sleep 0.3
    code=$(curl -s -o /dev/null -w '%{http_code}' --max-time 3 "http://127.0.0.1:$PORT/" || true)
    threads=$(awk '/^Threads:/ {print $2}' "/proc/$server/status")
    for f in "${fds[@]}"; do exec {f}>&-; done
    if [[ "$code" == 200 ]]; then echo "ok   served while 300 clients sit idle"
    else echo "FAIL with 300 idle clients: expected 200, got '$code'"; failures=$((failures + 1)); fi
    if [[ "$threads" == 1 ]]; then echo "ok   event loop runs on a single thread"
    else echo "FAIL expected 1 thread, found '$threads'"; failures=$((failures + 1)); fi
    ;;
esac

if ((failures)); then echo "$failures integration test(s) failed"; exit 1; fi
echo "all integration tests passed"
