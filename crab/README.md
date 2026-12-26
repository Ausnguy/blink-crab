# Blink Crab

A pixel crab that lives between Blink's two dials and acts out what Claude Code is doing.

![Sample screens](preview.png)

Swipe left from the crab for two more pages: Codex, with a robot, and local models, with a llama.

![The Codex and Local pages](pages.png)

This is an unofficial fork of [BLINK by Kfir Levy](https://github.com/KfirLevy258/Blink), version 1.5.2. It is not made or endorsed by Anthropic or by Blink's author.

## Set up a crab

Download this repo (**Code > Download ZIP**), open `crab/gift`, and follow **Read me first.txt**. It covers Windows and Mac, and explains everything on the screen.

Setup installs this fork's own Blink app, which the Local page needs. It looks for updates in this repo, not in Blink's, so an official update does not replace the crab.

## Tokens by day, month and year

The line under the dials, `Today 3.1M . Dec 84.2M . 2026 1.3B+`, is every token Claude Code or Codex went through on this computer: read, written, and read again from the cache, which is most of them. Claude on the web is not in it.

The counts come from the logs both programs keep. Claude Code deletes its logs after about a month, so the app keeps the daily totals itself, in `~/.blink/token-days.json`: a number for each day and nothing else. A `+` means the start of that year was already gone when the count began.

## Touch

These touchscreens differ from one to the next, so each board gets its own setup: hold the BOOT button on the back for a second and let go (or Settings > About > Set up touch), then tap five dots. The result stays on the board through updates. `firmware/src/touch_cyd.c` reads the chip in place of Zephyr's driver and says why; `touch_cal.c` is the setup.

## The Local page

It finds these by itself while they run on the same computer:

| Program | Shows |
|---|---|
| Ollama | model, speed, tokens today, CPU and GPU share, time until it unloads |
| llama.cpp (`llama-server`, port 8080) | model, speed, tokens today |
| KoboldCpp (port 5001) | model, speed of the last answer, tokens today |
| vLLM (port 8000) | model, speed, tokens today |
| LM Studio (server on, port 1234) | model and memory only; it does not share its speed |

Graphics card memory, load, heat and power come from NVIDIA cards. On a Mac the page shows memory and load, and on Linux it does the same for AMD cards. AMD and Intel cards on Windows show no card figures.

Ollama on Linux shows no speed, because it keeps its log somewhere else.

For a model on another computer, or another port, make `~/.blink/local-models.json`:

```
{"servers": ["http://192.168.1.20:11434"]}
```

`{"off": true}` turns the page's lookups off. It only reads status, speeds and counts. It never runs a model or keeps anything from a prompt.

## Change it

| To change | Edit |
|---|---|
| What the crab says | the lists `w_calm`, `w_work`, `w_ready`... at the top of `firmware/src/mascot.c` |
| How it looks and moves | `compose()` in `firmware/src/mascot.c` |
| Outfits | `wear_it()` in `firmware/src/mascot.c` |
| Visitors | `draw_visitor()` and `v_name` in `firmware/src/mascot.c` |
| Holidays | `season()` in `firmware/src/mascot.c` |
| The light | `light()` in `firmware/src/mascot.c` |
| The robot and the llama | `firmware/src/friends.c`, and their words `b_...` and `l_...` in `firmware/src/mascot.c` |
| The Local page's layout | `firmware/src/local_page.c` |
| The token line, and how tokens are counted | `firmware/src/token_line.c`, `pc/token_days.py` |
| Which programs it finds, and how | `pc/local_models.py` |
| XP, levels, streaks and forecasts | `firmware/src/crab.c` |
| Dial sizes and text positions | the `STAGE_` values in `firmware/src/usage_view.c` |

Everything is drawn from colored boxes, so you can change it without any image files. Text under the crab must fit in 132 pixels; the preview prints `TOO WIDE` for any listed phrase that does not fit.

## Build it

You need [Docker Desktop](https://www.docker.com/products/docker-desktop/) and Python 3.

```
python crab/build.py preview
```

This draws the screens to `crab/out/preview.png` and `pages.png`, and the front page's pictures to `crab/out/img`, so you can see a change without the board. To update the pictures on GitHub, copy them to `crab/` and `crab/img`. When you like it, build the firmware too:

```
python crab/build.py
```

The first run downloads about 5 GB of tools. Later runs are much faster.

## Put it on the board

1. Install the flasher: `pip install esptool pyserial`
2. Quit Blink, because it holds the USB port. On Windows, end **blink** in Task Manager. On a Mac, run `launchctl bootout gui/$(id -u)/com.blink.bridge`.
3. Run `python crab/flash.py`
4. Hold **BOOT**, tap **RST/EN**, and keep holding **BOOT** for about 10 seconds.
5. Start Blink again: sign out of the computer and back in. On a Mac you can instead run `launchctl bootstrap gui/$(id -u) ~/Library/LaunchAgents/com.blink.bridge.plist`.

If you have not built anything, this installs the ready-made version in `crab/prebuilt`.

It is made for the ESP32-2432S028R "Cheap Yellow Display". If the picture is mirrored, start Blink again and run `~/.blink/bin/blink config panel alternate`.

## Change the app

The computer half is in `pc/`. After a change, open **Actions > crab app > Run workflow** on GitHub. It builds and tries the app for Windows, Mac and Linux, and publishes a release. Put that release's name and checksums at the top of `crab/gift/files/setup.ps1` and `setup-mac.sh`.

## Give one to somebody

Quit Blink, then:

```
python crab/personalize.py PORT --name Sam --birthday 07-04 --note "Merry Christmas!" --wrap --fresh
```

## Get newer Blink changes

```
git remote add upstream https://github.com/KfirLevy258/Blink.git
git fetch upstream
git merge upstream/main
```

If Git reports conflicts, they will most likely be in `firmware/src/usage_view.c` and `README.md`. Blink's own README is kept here as `docs/README-blink.md`.

## Good to know

- **The bootloader checks that firmware is intact, but not who made it.** That is what lets you install your own builds. Only install firmware you trust.
- The fast usage updates are a separate small script in `crab/gift/files`. It runs Claude Code's free `/usage` command every 45 seconds, and turns itself off if a check ever uses the plan.
- `crab/tests` has the tests for the saved progress, the forecasts and the Mac setup.

## License

Blink is licensed under [PolyForm Noncommercial 1.0.0](../LICENSE), with an extra permission described there. This fork is under the same terms: use it, change it and share it for free, but do not sell it.

Required Notice: Copyright 2026 Kfir Levy (https://blink-buddy.com)
