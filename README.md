# Laserdisc core for Game & Watch Retro-Go SD

> **Work in progress.** Many games already run, some still have known issues, and a few are not
> emulated yet. See the [game status](#game-status) table below.
>
> *Version française : [LISEZMOI.md](LISEZMOI.md)*

A dynamic core for [Game & Watch Retro-Go SD](https://github.com/sylverb/game-and-watch-retro-go-sd)
that plays **laserdisc arcade games** on the Nintendo Game & Watch (STM32H7B0):

- **Video-only games** (Dragon's Lair, Space Ace…) driven by the original game logic.
- **ROM-based arcade boards**: the original game program runs on an emulated CPU
  (Z80, 6502, 6809, 8086/8088) together with the video overlay, sound chips and laserdisc player.
- **Singe games** (Lua scripts + video): American Laser Games titles (Mad Dog McCree, Crime Patrol…),
  Singe ports and fan-made games from [hypseus_singe_data](https://github.com/DirtBagXon/hypseus_singe_data).

Videos are re-encoded on a PC to 320×240 / 24 fps with `tools/gwld_tool.py` into a single `.gwld` file
per game. **No ROMs and no videos are provided** — you need your own copies of the games.

---

## Installation

1. Use the Retro-Go SD firmware **v2.0 or later** (dynamic cores; the firmware does not need to be modified).
2. Copy `laserdisc.bin` to `/cores/` on the SD card. The launcher shows a **Laserdisc** tab
   listing `/roms/laserdisc/*.gwld`.
3. Prepare your games with the tools: see **[docs/NOTICE_EN.md](docs/NOTICE_EN.md)**.

SD card layout:

```
/cores/laserdisc.bin
/roms/laserdisc/Title.gwld      converted video
/roms/laserdisc/Title.gwli      clip index
/roms/laserdisc/Title.txt       game identifier
/roms/laserdisc/Title.gwlp      Singe pack (Singe games only)
/bios/laserdisc/<id>/           ROMs of ROM-based arcade games
/covers/laserdisc/Title.img     menu cover (optional)
```

Pre-built `laserdisc.bin` files are published in the repository **Releases** when available.

---

## Tools (`tools/`)

| File | Purpose |
|---|---|
| `gwld_tool.py` | converts videos to `.gwld`, builds Singe packs (`.gwlp`), covers, repairs, lists known games |
| `luabc.py` | Lua 5.1 bytecode reader/writer used to pack compiled Singe games |
| `luac_gw.exe` | Windows Lua compiler matching the console's Lua (source: `host/luac_gw.c`) |

Requirements: Python 3, ffmpeg/ffprobe in the PATH; optional `pip install pillow fonttools`.
Full guide: [docs/NOTICE_EN.md](docs/NOTICE_EN.md) · [docs/NOTICE_FR.md](docs/NOTICE_FR.md)

---

## Game status

Tested on the console. "Playable" means the game starts and can be played; known issues are listed.

### ROM-based and video games

| Game | Status | Known issues |
|---|---|---|
| Dragon's Lair (+ Enhancement v1.1 / v2.1) | Playable | |
| Dragon's Lair II – Time Warp | Playable | no attract-mode sound, LDP-1450 text overlay missing |
| Space Ace, Space Ace '91, Space Ace (Enhancement) | Playable | Space Ace: distorted voice on the small speaker |
| Astron Belt | Playable | hiss during loading |
| Bega's Battle | Playable | |
| Badlands | Playable (to be checked) | sound not verified yet |
| Cliff Hanger | Playable | colours to check |
| Cobra Command | Playable | cockpit colours / partial boxes |
| Esh's Aurunmilla | Playable | short glimpse of the death clip after a successful move |
| Firefox | Playable (to be checked) | sound not verified, TMS5220 speech not emulated |
| Galaxy Ranger | Playable | |
| GP World | Playable | multi-speed playback (LD-V1000) incomplete |
| Interstellar | Playable | |
| M.A.C.H. 3, Us vs. Them | Playable | SP0250 speech not emulated, sound to check |
| Road Blaster | Playable | stage sequence issue under investigation |
| Star Blazer | Playable | sound to check |
| Super Don Quix-ote | Playable | |
| Thayer's Quest | Playable | on-screen keyboard (B); SSI-263 speech shown as subtitles |
| Cube Quest | Not yet | runs on a PC test bench; too slow for the console so far |

### Singe games

| Game | Status | Known issues |
|---|---|---|
| Mad Dog McCree, Mad Dog II, Crime Patrol, Crime Patrol 2, Space Pirates, Who Shot Johnny Rock | Playable | |
| The Last Bounty Hunter | Playable | memory is tight |
| Gallagher's Gallery, Fast Draw Showdown, Marbella Vice, Tierras Salvajes | Playable | Fast Draw: hold B to holster, release at DRAW, fire with A |
| Platoon, Freedom Fighter, Time Traveler | Playable | |
| Chantze's Stone, Triad Stone | Playable | short sound stutter when the death clip starts |
| Time Gal, Ninja Hayate | Playable | scene order / game logic issues |
| Cops | Not supported | modified Lua bytecode format |
| Fan-made Singe 2 games | Expected to work | not all tested; very image-heavy games may run out of memory |

---

## Building

The core is built with the same Docker image as Retro-Go SD:

```
docker run --rm -v "%cd%:/opt/workdir" -w /opt/workdir sylverb/retro-go-sd-builder:v1.5 make -j4 PROJECT_KIND=core
```

(or `make docker`, or `make` with `arm-none-eabi-gcc` installed). The result is `laserdisc.bin`.

Layout of the sources:

- `src/main.c` — player, video/audio streaming, scenes, Singe and ROM board glue
- `src/rom/` — CPU cores (Z80, 6502, 6809, 8086, 68000), sound chips, arcade boards
- `src/singe/` — Singe engine (Lua 5.1, TrueType text, sprites, sounds)
- `host/` — PC build for testing, and `luac_gw.c`
- `sdk/` — Retro-Go SD core SDK (see [docs/SDK_TEMPLATE.md](docs/SDK_TEMPLATE.md))

---

## Credits and licences

- Author: **alfchk**.
- Built on the Retro-Go SD core/homebrew template (MIT) and
  [Game & Watch Retro-Go SD](https://github.com/sylverb/game-and-watch-retro-go-sd) by sylverb.
- Third-party code included: Lua 5.1 (MIT), Z80 core by Nicolas Allemand (MIT, `src/rom/LICENSE.z80`),
  stb_truetype (public domain), TLSF allocator by Matthew Conte (BSD).
- Hypseus Singe and MAME were used only as **behaviour references**; no code was copied from them.
- Game data, ROMs and videos belong to their respective owners and are not distributed here.
