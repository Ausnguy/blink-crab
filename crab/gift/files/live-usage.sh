#!/bin/bash
# Keeps the desk crab's usage dials current. Every 45 seconds, while someone is
# at the Mac and Blink is running, it asks this Mac's own Claude Code for
# /usage: a free command that sends no message. Blink reads the answer itself.
# If a check ever reports using the plan, this turns itself off for good.
# Usage: live-usage.sh [rounds]     (a number of rounds is for testing)
here="$(cd "$(dirname "$0")" && pwd)"
off="$here/turned-off.txt"; log="$here/live-usage.log"; work="$here/work"
rounds="${1:-0}"
[ -e "$off" ] && exit 0
mkdir -p "$work" && cd "$work" || exit 1

note() {
    [ -f "$log" ] && [ "$(wc -c < "$log")" -gt 100000 ] && rm -f "$log"
    echo "$(date '+%Y-%m-%d %H:%M:%S') $1" >> "$log"
}
find_claude() {
    local p saved=""
    [ -f "$here/claude-path" ] && saved="$(cat "$here/claude-path")"
    for p in "$saved" "$HOME/.local/bin/claude" /opt/homebrew/bin/claude /usr/local/bin/claude; do
        [ -n "$p" ] && [ -x "$p" ] && { echo "$p"; return 0; }
    done
    return 1
}
idle_minutes() {
    local ns
    ns="$(ioreg -c IOHIDSystem -d 4 -k HIDIdleTime -r 2>/dev/null | sed -n 's/.*"HIDIdleTime" *= *\([0-9][0-9]*\).*/\1/p' | head -n 1)"
    echo $(( ${ns:-0} / 60000000000 ))
}
# Sets $result to ok, cost or failed. Figures are never written to the log.
check() {
    local out="$work/answer" pid i code
    BLINK_REFRESH=1 PATH="$(dirname "$1"):$PATH" "$1" -p /usage --output-format json \
        --no-session-persistence --strict-mcp-config --mcp-config '{"mcpServers":{}}' \
        --settings '{"disableAllHooks":true}' < /dev/null > "$out" 2>/dev/null &
    pid=$!; i=0
    while kill -0 "$pid" 2>/dev/null; do
        i=$((i + 1))
        if [ "$i" -gt 60 ]; then
            kill "$pid" 2>/dev/null; wait "$pid" 2>/dev/null
            rm -f "$out"; result=failed; return
        fi
        sleep 1
    done
    wait "$pid"; code=$?
    result=failed
    if grep -Eq '"num_turns": *[1-9]|"total_cost_usd": *(0*[1-9]|0?\.0*[1-9])' "$out"; then
        result=cost
    elif [ "$code" -eq 0 ] && grep -Eq '"num_turns": *0[,}]' "$out" &&
         grep -Eq '"is_error": *false' "$out"; then
        result=ok
    fi
    rm -f "$out"
}

note started
fails=0; n=0; last=""
while true; do
    pause=45
    if ! exe="$(find_claude)"; then result="no Claude Code found"; pause=300
    elif ! pgrep -x blink > /dev/null; then result="Blink is not running"
    elif [ "$(idle_minutes)" -ge 30 ]; then result="nobody at the computer"
    else check "$exe"; fi
    if [ "$result" = cost ]; then
        echo "A usage check used the plan, so live updates turned themselves off. Run Setup again to turn them back on." > "$off"
        note "a check used the plan; turned off"
        exit 0
    fi
    if [ "$result" = failed ]; then fails=$((fails + 1)); else fails=0; fi
    [ "$fails" -ge 3 ] && pause=600
    [ "$result" != "$last" ] && { note "$result"; last="$result"; }
    n=$((n + 1))
    [ "$rounds" -gt 0 ] && [ "$n" -ge "$rounds" ] && exit 0
    sleep "$pause"
done
