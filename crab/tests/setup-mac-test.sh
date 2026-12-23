# Fake Mac: real scripts under bash 3.2 (what macOS ships), stubbed Apple tools.
S=/s; B=/stub; mkdir -p $B; PASS=0; FAIL=0
mk(){ printf '#!/usr/local/bin/bash\n%s\n' "$2" > "$B/$1"; chmod +x "$B/$1"; }
[ -e /bin/bash ] || ln -s /usr/local/bin/bash /bin/bash
/bin/bash --version | head -1
mk uname 'echo Darwin'; mk id 'echo 501'; mk sysctl 'echo 1'; mk launchctl 'echo "$*" >> /tmp/launch; [ "$1" = bootstrap ]'
mk pgrep '[ ! -e /tmp/noblink ]'; mk ioreg 'echo "    \"HIDIdleTime\" = $(cat /tmp/idle)"'; mk shasum 'shift 2; sha256sum "$@"'
mk sleep 'exec /bin/busybox sleep 0.05'
cat > $B/fakeinstall <<'E'
mkdir -p "$HOME/.local/bin"; cp /stub/fakeclaude "$HOME/.local/bin/claude"
E
mk curl 'for a in "$@"; do case $a in *install.sh) k=i;; *blink-macos*) k=b; echo "$a" >> /tmp/urls;; esac; o=$a; done
if [ $k = i ]; then cp /stub/fakeinstall "$o"; else cp "${BADZIP:-/m/arm64.tar.gz}" "$o"; fi'
mk fakeclaude 'case "$1 $2" in "auth status") [ -e /tmp/in ] && echo "{\"loggedIn\": true}" || echo "{\"loggedIn\": false}";; "auth login") touch /tmp/in;; "-p /usage") echo "$*" > /tmp/args; cat /tmp/ans;; esac'
cat > $B/fakeblink <<'E'
#!/bin/bash
mkdir -p "$HOME/.blink/bin"; printf '#!/bin/bash\necho "blink 1.5.2 (crab) $*"\n' > "$HOME/.blink/bin/blink"; chmod +x "$HOME/.blink/bin/blink"
E
mk tar 'while [ $# -gt 0 ]; do [ "$1" = -C ] && d=$2; shift; done; mkdir -p "$d/blink"; cp /stub/fakeblink "$d/blink/blink"; chmod +x "$d/blink/blink"'
export PATH=$B:$PATH HOME="/tmp/Home With Space"; mkdir -p "$HOME"; echo 0 > /tmp/idle
t(){ if eval "$2"; then PASS=$((PASS+1)); else FAIL=$((FAIL+1)); echo "FAIL: $1"; fi; }
for f in $S/files/*.sh $S/*.command; do t "syntax $f" '/bin/bash -n "$f"'; done
BADZIP=/etc/passwd /bin/bash "$S/Setup for Mac.command" <<< $'y\n\n' > /tmp/o 2>&1; bad=$?; t "damaged download refused" '[ $bad = 1 ] && grep -q damaged /tmp/o && [ ! -e "$HOME/.blink" ]'
rm -rf "$HOME"/.local /tmp/in /tmp/urls
/bin/bash "$S/Setup for Mac.command" <<< $'y\n\n' > /tmp/o 2>&1; rc=$?; cat /tmp/o
t "setup finishes" '[ $rc = 0 ] && grep -q "All done" /tmp/o'; t "arm url" 'grep -q blink-crab/releases/download/crab-app-.*/blink-macos-arm64 /tmp/urls'
t "helper + plist" '[ -s "$HOME/.claude-crab/live-usage.sh" ] && [ -s "$HOME/Library/LaunchAgents/local.claude-crab.live-usage.plist" ]'
cp "$HOME"/Library/LaunchAgents/*.plist /out/test.plist
t "started" 'grep -q "bootstrap gui/501" /tmp/launch'
/bin/bash "$S/Setup for Mac.command" < /dev/null > /tmp/o 2>&1; t "second run asks nothing" 'grep -q "All done" /tmp/o'
printf '#!/bin/bash\necho "blink 1.5.2"\n' > "$HOME/.blink/bin/blink"
/bin/bash "$S/Setup for Mac.command" <<< $'\n' > /tmp/o 2>&1; t "standard Blink is replaced" 'grep -q "All done" /tmp/o && grep -q crab "$HOME/.blink/bin/blink" && ! grep -q outage /tmp/o'
H="$HOME/.claude-crab"; r(){ rm -f "$H/live-usage.log" "$H/turned-off.txt"; /bin/bash "$H/live-usage.sh" $1; }
echo '{"type":"result","is_error":false,"num_turns":0,"result":"x \"num_turns\": 5","total_cost_usd":0,"modelUsage":{}}' > /tmp/ans
r 2; t "free check ok" 'grep -q " ok" "$H/live-usage.log"'; t "args" 'grep -q "^-p /usage --output-format json" /tmp/args'
for a in '"num_turns":1,"total_cost_usd":0' '"num_turns":0,"total_cost_usd":0.1498' '"num_turns":0,"total_cost_usd":0.0004' '"num_turns":0,"total_cost_usd":2.5'; do echo "{\"type\":\"result\",\"is_error\":false,$a}" > /tmp/ans; r 3; t "cost stops: $a" '[ -e "$H/turned-off.txt" ]'; done
echo garbage > /tmp/ans; r 4; t "garbage fails, stays on" 'grep -q failed "$H/live-usage.log" && [ ! -e "$H/turned-off.txt" ]'
rm /tmp/args; echo 2000000000000 > /tmp/idle; r 1; t "idle pauses" '[ ! -e /tmp/args ] && grep -q nobody "$H/live-usage.log"'
echo 0 > /tmp/idle; touch /tmp/noblink; r 1; t "no Blink pauses" '[ ! -e /tmp/args ]'
/bin/bash "$S/Remove live updates (Mac).command"; t "removed" '[ ! -e "$H/live-usage.sh" ] && [ -z "$(ls "$HOME/Library/LaunchAgents")" ]'
echo "$PASS passed, $FAIL failed"
