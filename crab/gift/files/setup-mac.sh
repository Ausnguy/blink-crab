#!/bin/bash
src="$(cd "$(dirname "$0")" && pwd)"
dir="$HOME/.claude-crab"
label="local.claude-crab.live-usage"
plist="$HOME/Library/LaunchAgents/$label.plist"
domain="gui/$(id -u)"
blink="$HOME/.blink/bin/blink"
# The crab's own build of Blink 1.5.2. The standard one leaves the crab's local
# models page empty, so that one is replaced.
base="https://github.com/Ausnguy/blink-crab/releases/download/crab-app-3"
sha_arm=2966b7e30fb20fde982f3dd4fed02a3988fc8f8c8e9395deb59d3ff842495b67
sha_intel=33bbc130f63002f405e86ad5bf15e8ef223102533e88d03857b7f6da4fd6cea6
tmp=""
trap '[ -n "$tmp" ] && rm -rf "$tmp"' EXIT

stop() { printf '\n  %s\n' "$1"; exit 1; }
yes_to() { local a; read -r -p "$1 [Y/n] " a; case "$a" in [Nn]*) return 1 ;; esac; return 0; }
get_claude() {
    local p
    for p in "$HOME/.local/bin/claude" /opt/homebrew/bin/claude /usr/local/bin/claude "$(command -v claude)"; do
        [ -n "$p" ] && [ -x "$p" ] && { echo "$p"; return 0; }
    done
    return 1
}
crab_blink() { [ -x "$blink" ] && "$blink" --version 2>/dev/null | grep -q crab; }
signed_in() { "$1" auth status 2>/dev/null | grep -Eq '"loggedIn": *true'; }

[ "$(uname -s)" = Darwin ] || stop "This one is for a Mac. On Windows, use Setup for Windows."
[ "$(id -u)" -ne 0 ] || stop "Please run this without sudo."

if [ "$1" = remove ]; then
    launchctl bootout "$domain/$label" 2>/dev/null
    rm -f "$plist" "$dir/live-usage.sh" "$dir/live-usage.log" "$dir/turned-off.txt" "$dir/claude-path"
    echo "Live updates removed. Blink still works, with slower usage updates."
    exit 0
fi

printf '\n  Merry Christmas! Let'"'"'s wake up your Claude crab.\n\n'
echo "1 of 4  Claude Code"
if ! c="$(get_claude)"; then
    yes_to "  The crab needs Claude Code, from Anthropic. Install it now?" ||
        stop "Claude Code is needed. Run Setup again when you are ready."
    tmp="$(mktemp -d)"
    curl -fsSL https://claude.ai/install.sh -o "$tmp/install.sh" && bash "$tmp/install.sh"
    c="$(get_claude)" || stop "Claude Code did not install. Check the internet connection and run Setup again."
fi
echo "  Ready."

echo "2 of 4  Your Claude account"
if ! signed_in "$c"; then
    echo "  Your browser will open. Sign in with YOUR Claude account."
    "$c" auth login
    signed_in "$c" || stop "Not signed in yet. Run Setup again to retry."
fi
echo "  Signed in."

echo "3 of 4  Blink, the app that talks to the crab"
if ! crab_blink; then
    had=""; [ -x "$blink" ] && had=1
    read -r -p "  Plug the crab into this Mac with its USB cable, then press Return. " _
    [ -n "$tmp" ] || tmp="$(mktemp -d)"
    # hw.optional.arm64 is right even when Terminal runs under Rosetta.
    if [ "$(sysctl -n hw.optional.arm64 2>/dev/null)" = 1 ]; then kind=arm64; want=$sha_arm
    else kind=x86_64; want=$sha_intel; fi
    echo "  Downloading..."
    curl -fsSL "$base/blink-macos-$kind.tar.gz" -o "$tmp/blink.tar.gz" ||
        stop "Blink did not download. Check the internet connection and run Setup again."
    [ "$(shasum -a 256 "$tmp/blink.tar.gz" | cut -d' ' -f1)" = "$want" ] ||
        stop "The Blink download was damaged. Run Setup again."
    tar xzf "$tmp/blink.tar.gz" -C "$tmp" || stop "Blink did not unpack. Run Setup again."
    echo "  Say yes to its questions."
    "$tmp/blink/blink"
    crab_blink || stop "Blink did not finish installing. Run Setup again."
    if [ -z "$had" ] && yes_to "  Show an alert on the crab when Claude is having an outage? (checks the public status page)"; then
        "$blink" config status-page on
    fi
fi
"$blink" config usage-refresh on || stop "Blink could not turn on usage updates. Run Setup again."
echo "  Ready."

echo "4 of 4  Live usage updates"
mkdir -p "$dir" "$HOME/Library/LaunchAgents" &&
    cp "$src/live-usage.sh" "$dir/live-usage.sh" &&
    echo "$c" > "$dir/claude-path" || stop "Could not copy the helper. Run Setup again."
rm -f "$dir/turned-off.txt"
cat > "$plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
  <key>Label</key><string>$label</string>
  <key>ProgramArguments</key>
  <array>
    <string>/bin/bash</string>
    <string>-c</string>
    <string>exec /bin/bash "\$HOME/.claude-crab/live-usage.sh"</string>
  </array>
  <key>RunAtLoad</key><true/>
</dict>
</plist>
PLIST
launchctl bootout "$domain/$label" 2>/dev/null
ok=""
for i in 1 2 3 4 5; do          # an old copy can take a moment to unload
    launchctl bootstrap "$domain" "$plist" 2>/dev/null && { ok=1; break; }
    sleep 1
done
[ -n "$ok" ] || stop "Could not start live updates. Run Setup again."
echo "  On."
printf '\n  All done! The dials should show your own usage within about two minutes.\n'
