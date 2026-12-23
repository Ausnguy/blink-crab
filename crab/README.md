# Blink Crab

A pixel crab that lives between Blink's two dials and acts out what Claude Code is doing.

![Sample screens](preview.png)

This is an unofficial fork of [BLINK by Kfir Levy](https://github.com/KfirLevy258/Blink), version 1.5.2. It is not made or endorsed by Anthropic or by Blink's author.

## Set up a crab

Download this repo (**Code > Download ZIP**), open `crab/gift`, and follow **Read me first.txt**. It covers Windows and Mac, and explains everything on the screen.

If the crab offers an official Blink update, choose **Later**. The update would replace the crab with the standard screen. You can put the crab back with the steps under "Put it on the board".

## Change it

| To change | Edit |
|---|---|
| What the crab says | the lists `w_calm`, `w_work`, `w_ready`... at the top of `firmware/src/mascot.c` |
| How it looks and moves | `compose()` in `firmware/src/mascot.c` |
| Outfits | `wear_it()` in `firmware/src/mascot.c` |
| Visitors | `draw_visitor()` and `v_name` in `firmware/src/mascot.c` |
| Holidays | `season()` in `firmware/src/mascot.c` |
| The light | `light()` in `firmware/src/mascot.c` |
| XP, levels, streaks and forecasts | `firmware/src/crab.c` |
| Dial sizes and text positions | the `STAGE_` values in `firmware/src/usage_view.c` |

Everything is drawn from colored boxes, so you can change it without any image files. Text under the crab must fit in 128 pixels; the preview prints `TOO WIDE` for any listed phrase that does not fit.

## Build it

You need [Docker Desktop](https://www.docker.com/products/docker-desktop/) and Python 3.

```
python crab/build.py preview
```

This draws the screens to `crab/out/preview.png`, so you can see a change without the board. When you like it, build the firmware too:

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

If Git reports conflicts, they will most likely be in `firmware/src/usage_view.c`.

## Good to know

- **The bootloader checks that firmware is intact, but not who made it.** That is what lets you install your own builds. Only install firmware you trust.
- The fast usage updates are a separate small script in `crab/gift/files`. It runs Claude Code's free `/usage` command every 45 seconds, and turns itself off if a check ever uses the plan.
- `crab/tests` has the tests for the saved progress, the forecasts and the Mac setup.

## License

Blink is licensed under [PolyForm Noncommercial 1.0.0](../LICENSE), with an extra permission described there. This fork is under the same terms: use it, change it and share it for free, but do not sell it.

Required Notice: Copyright 2026 Kfir Levy (https://blink-buddy.com)
