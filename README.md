<div align="center">

# Blink Crab

**A pixel crab that sits on your desk and shows how much of your Claude Code plan is left.**<br>
With a robot for Codex and a llama for the models you run yourself.

<img src="crab/img/demo.gif" alt="The crab types while Claude Code works and cheers when it finishes. Then the screen moves on to the Codex robot and the local models llama." width="640">

<a href="https://github.com/Ausnguy/blink-crab/releases/latest"><img alt="Latest release" src="https://img.shields.io/github/v/release/Ausnguy/blink-crab?style=for-the-badge&labelColor=171B22&color=D97757&label=app"></a>
<img alt="Board: ESP32 Cheap Yellow Display" src="https://img.shields.io/badge/board-ESP32%20%C2%B7%20CYD-3D444D?style=for-the-badge&labelColor=171B22">
<img alt="Setup for Windows and Mac" src="https://img.shields.io/badge/setup-Windows%20%C2%B7%20Mac-3D444D?style=for-the-badge&labelColor=171B22">
<a href="LICENSE"><img alt="License: PolyForm Noncommercial 1.0.0" src="https://img.shields.io/badge/license-noncommercial-3D444D?style=for-the-badge&labelColor=171B22"></a>

</div>

> [!NOTE]
> This is an unofficial fork of **[BLINK by Kfir Levy](https://github.com/KfirLevy258/Blink)**, version 1.5.2. It is not made or endorsed by Kfir Levy, Anthropic or OpenAI. The original README is [here](docs/README-blink.md).

## Three pages, one swipe apart

<table>
  <tr>
    <td width="33%"><img src="crab/img/claude.png" alt="The Claude page: the 5-hour dial at 38%, the weekly dial at 52%, a crab in a Santa hat between them, and token totals underneath."></td>
    <td width="33%"><img src="crab/img/codex.png" alt="The Codex page: the same two dials with a robot between them."></td>
    <td width="33%"><img src="crab/img/local.png" alt="The Local page: a llama, the model's name, 46 tokens per second, and graphics card memory and load."></td>
  </tr>
  <tr>
    <td align="center"><b>Claude</b></td>
    <td align="center"><b>Codex</b></td>
    <td align="center"><b>Local models</b></td>
  </tr>
</table>

- **Claude and Codex:** your 5-hour and weekly limits, the time left, and the time each one resets. The line at the bottom is your tokens today, this month and this year.
- **Local models:** the model, its speed, tokens today, and how full and busy your graphics card is. It finds Ollama, LM Studio, llama.cpp, KoboldCpp and vLLM while they run. LM Studio shows no speed, because it does not share it.

## It tells you things

<table>
  <tr>
    <td width="33%"><img src="crab/img/fuel.png" alt="The crab says Fuel: about 3 hours 10 minutes."></td>
    <td width="33%"><img src="crab/img/waiting.png" alt="The crab turns red and says Waiting 7 min."></td>
    <td width="33%"><img src="crab/img/done.png" alt="The crab says Done in 14 min."></td>
  </tr>
  <tr>
    <td align="center">About how much work you have left</td>
    <td align="center">Claude is waiting on you</td>
    <td align="center">A long prompt just finished</td>
  </tr>
</table>

It also warns you when you will run out before the reset, and when a chat is getting too long. The light on the board pulses amber when Claude needs you, turns green when it finishes, and glows red near your limit.

## It dresses for the day

<table>
  <tr>
    <td width="25%"><img src="crab/img/newyear.png" alt="December 31: a party hat and confetti."></td>
    <td width="25%"><img src="crab/img/valentine.png" alt="February 14: hearts."></td>
    <td width="25%"><img src="crab/img/summer.png" alt="An ordinary day in July: a crown earned by leveling up."></td>
    <td width="25%"><img src="crab/img/halloween.png" alt="October 31: a wizard hat and a pumpkin."></td>
  </tr>
  <tr>
    <td align="center">New Year</td>
    <td align="center">Valentine's Day</td>
    <td align="center">Any other day</td>
    <td align="center">Halloween</td>
  </tr>
</table>

Finished prompts earn XP, and levels unlock outfits. Twelve visitors pass by now and then: tap the crab before one leaves to collect it. Tap the crab at any other time to pet it.

*The pictures come from the crab's own drawing code, with made-up numbers.*

## Set one up

You need an ESP32-2432S028R "Cheap Yellow Display" with the crab on it, and a paid Claude plan with Claude Code.

1. Download this repo: **Code > Download ZIP**, then unzip it.
2. Open `crab/gift` and follow **[Read me first.txt](crab/gift/Read%20me%20first.txt)**. It covers Windows and Mac, and explains everything on the screen.

Starting with a blank board? [Put the crab on it](crab/README.md#put-it-on-the-board) first. The ready-made firmware is in this repo, so you do not have to build it.

## Make it yours

What the crab says, how it moves, its outfits, the holidays and the pages are all in this repo. **[The crab guide](crab/README.md)** says which file to edit for each, and how to see a change on your computer before it goes on the board.

## Privacy

The crab reads usage numbers from files Claude Code and Codex already keep on your computer. For the token totals it goes through their logs, and keeps only a number for each day. The Local page reads status, speeds and counts, never what you ask. None of it is sent to this project or its authors.

Setup also turns on a small script that asks your own Claude Code for its `/usage` figures while you are at the computer. The checks are free. The [original README](docs/README-blink.md#privacy) lists what Blink itself reads.

## License

[PolyForm Noncommercial 1.0.0](LICENSE), the same as Blink: use it, change it and share it for free, but do not sell it.

Required Notice: Copyright 2026 Kfir Levy (https://blink-buddy.com)
