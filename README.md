# Laserdisc core for Game & Watch Retro-Go SD

> *Version française : [LISEZMOI.md](LISEZMOI.md)*

A dynamic core for [Game & Watch Retro-Go SD](https://github.com/sylverb/game-and-watch-retro-go-sd)
that plays **laserdisc arcade games** on the Nintendo Game & Watch (STM32H7B0):

- **Video-only games** (Dragon's Lair, Space Ace…) driven by the original game logic.
- **ROM-based arcade boards**: the original game program runs on an emulated CPU
  (Z80, 6502, 6809, 8086/8088, 68000) together with the video overlay, sound chips and laserdisc player.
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
| `tq_voice.py` | Thayer's Quest: builds `tqvoice.bin` (the game's sentences spoken by the Windows voice) from the game ROMs; copy it to `/bios/laserdisc/tq/` |

Requirements: Python 3, ffmpeg/ffprobe in the PATH; optional `pip install pillow fonttools`.
Full guide: [docs/NOTICE_EN.md](docs/NOTICE_EN.md) · [docs/NOTICE_FR.md](docs/NOTICE_FR.md)

---

## Compatible games, by system

**88 games** are playable. **ID** = identifier written in the `.txt` file next to the `.gwld` and name of the ROM folder (`/bios/laserdisc/<ID>/`). VHS games (Action Max, Captain Power, Video Driver) are played by the separate [VHS core](https://github.com/alfchk/Actionmax-retro-go-sd).

### Cinematronics

Z80 board, Pioneer PR-7820 player.

| Game | ID | Year | Manufacturer | Status | Notes |
|---|---|---|---|---|---|
| Dragons Lair | lair | 1983 | Cinematronics | ✅ Playable | boots with the RAM test / diagnostic screens like the arcade |
| Dragons Lair (Enhancement v1.1) | dle11 | 2000 | Dave Hallock (hack) | ✅ Playable | same driver as Dragon's Lair |
| Dragons Lair (Enhancement v2.0) | dle20 | 2004 | Dave Hallock (hack) | ✅ Playable | same driver as Dragon's Lair |
| Dragons Lair (Enhancement v2.1) | dle21 | 2008 | Dave Hallock (hack) | ✅ Playable | same driver as Dragon's Lair |
| Space Ace | ace | 1983 | Cinematronics | ✅ Playable | boots like the arcade |
| Space Ace (Enhancement) | sae | 2005 | Dave Hallock (hack) | ✅ Playable |  |

### Leland

8088 board, Sony LDP-1450 player.

| Game | ID | Year | Manufacturer | Status | Notes |
|---|---|---|---|---|---|
| Dragons Lair II - Time Warp | lair2 | 1991 | Leland | ✅ Playable | LDP-1450 text overlay shown |
| Space Ace 91 | ace91 | 1991 | Leland | ✅ Playable |  |

### Sega

Z80 board, Pioneer LD-V1000 player.

| Game | ID | Year | Manufacturer | Status | Notes |
|---|---|---|---|---|---|
| Astron Belt | astron | 1983 | Sega | ✅ Playable | sound effects synthesized (no samples) |
| Galaxy Ranger | galaxy | 1983 | Bally Midway / Sega | ✅ Playable | sound effects synthesized |
| GP World | gpworld | 1984 | Sega | ✅ Playable | sound effects synthesized; rival cars may drift slightly off the road |
| Star Blazer | blazer | 1983 | Sega | ✅ Playable | needs a video containing disc frames 600-999 |

### Data East

6502 boards (and the Sega/Hitachi board of Cobra Command).

| Game | ID | Year | Manufacturer | Status | Notes |
|---|---|---|---|---|---|
| Begas Battle | bega | 1983 | Data East | ✅ Playable | hold A to fire |
| Cobra Command | cobra | 1984 | Data East | ✅ Playable | cobraab ROM set |
| Road Blaster | roadblaster | 1985 | Data East | ✅ Playable |  |

### Konami

6809 board, Pioneer LD-V1000 player.

| Game | ID | Year | Manufacturer | Status | Notes |
|---|---|---|---|---|---|
| Badlands | badlands | 1984 | Konami | ✅ Playable |  |

### Funai

Z80 boards.

| Game | ID | Year | Manufacturer | Status | Notes |
|---|---|---|---|---|---|
| Eshs Aurunmilla | esh | 1984 | Funai / Gakken | ✅ Playable | video must start at disc frame 0 |
| Interstellar | interstellar | 1983 | Funai | ✅ Playable |  |

### Universal

Z80 board.

| Game | ID | Year | Manufacturer | Status | Notes |
|---|---|---|---|---|---|
| Super Don Quix-ote | sdq | 1984 | Universal | ✅ Playable |  |

### Stern

Z80 board, Pioneer PR-8210 player.

| Game | ID | Year | Manufacturer | Status | Notes |
|---|---|---|---|---|---|
| Cliff Hanger | cliff | 1983 | Stern | ✅ Playable |  |

### Gottlieb / Mylstar

8088 board, Pioneer PR-8210 player.

| Game | ID | Year | Manufacturer | Status | Notes |
|---|---|---|---|---|---|
| M.A.C.H. 3 | mach3 | 1983 | Mylstar | ✅ Playable | SP0250 speech not emulated |
| Us vs. Them | uvt | 1984 | Mylstar | ✅ Playable | SP0250 speech not emulated |

### Atari

6809 board, Philips VP-931 player.

| Game | ID | Year | Manufacturer | Status | Notes |
|---|---|---|---|---|---|
| Firefox | firefox | 1984 | Atari | ✅ Playable | TMS5220 speech emulated; A/B/X/START2 = the 4 stick buttons |

### Simutrek

68000 + bit-slice processors.

| Game | ID | Year | Manufacturer | Status | Notes |
|---|---|---|---|---|---|
| Cube Quest | cubeqst | 1983 | Simutrek | ✅ Playable | FM sound; in the busiest tunnels the 3D graphics update less often than the video |

### RDI Video Systems

Z80 + COP421, Pioneer LD-V1000 player.

| Game | ID | Year | Manufacturer | Status | Notes |
|---|---|---|---|---|---|
| Thayers Quest | tq | 1984 | RDI Video Systems | ✅ Playable | speech: `tqvoice.bin` made by `tools/tq_voice.py` (Windows voice), English subtitles; D-pad = choice keys 1-4, B = keyboard |

### Singe (arcade games and ports)

Lua script + video.

| Game | ID | Year | Manufacturer | Status | Notes |
|---|---|---|---|---|---|
| Chantzes Stone | chantze | 1985 | unreleased arcade prototype (Cashing Stone) | ✅ Playable |  |
| Cops | cops | 1994 | Atari Games / Nova | ✅ Playable | light-gun and driving scenes; the CD music is included in the Singe pack |
| Crime Patrol | crimepatrol | 1993 | American Laser Games | ✅ Playable | light-gun game |
| Crime Patrol 2 - Drug Wars | drugwars | 1993 | American Laser Games | ✅ Playable | light-gun game |
| Fast Draw Showdown | fastdraw | 1995 | American Laser Games | ✅ Playable | hold B to holster, release at DRAW, fire with A |
| Freedom Fighter | freedomfighter | 1987 | Millennium Games | ✅ Playable | aim with the D-pad, A = fire |
| Gallaghers Gallery | gallagher | 1992 | American Laser Games | ✅ Playable | light-gun game |
| Mad Dog II The Lost Gold | maddog2 | 1992 | American Laser Games | ✅ Playable | light-gun game |
| Mad Dog McCree | maddog | 1990 | American Laser Games | ✅ Playable | light-gun game: D-pad = sight, A = fire, B = reload |
| Marbella Vice | marbvice | 1994 | Picmatic | ✅ Playable | light-gun game |
| Ninja Hayate | hayate | 1984 | Taito | ✅ Playable | Singe 1 version recommended (Framework version is memory heavy) |
| Platoon | platoon | 1995 | Nova | ✅ Playable | light-gun game |
| Space Battleship Yamato | starblazers | 1985 | Taito | ✅ Playable | level choice with the sight and A |
| Space Pirates | spacepirates | 1992 | American Laser Games | ✅ Playable | light-gun game |
| The Last Bounty Hunter | lbh | 1994 | American Laser Games | ✅ Playable | light-gun game; memory is tight |
| Tierras Salvajes | tierras | 1995 | Picmatic | ✅ Playable | light-gun game |
| Time Gal | timegal | 1985 | Taito | ✅ Playable | Singe 1 version recommended |
| Time Traveler | timetrav | 1991 | Virtual Image / Sega | ✅ Playable | Singe version |
| Triad Stone | triad | 1995 | Pioneer LaserActive MegaLD (also Strahl, 3DO/Saturn) | ✅ Playable |  |
| Who Shot Johnny Rock | johnnyrock | 1991 | American Laser Games | ✅ Playable | light-gun game |

### Singe (fan-made games)

Lua script + video, from hypseus_singe_data.

| Game | ID | Year | Manufacturer | Status | Notes |
|---|---|---|---|---|---|
| A Nightmare on Elm Street | elmstreet |  | Singe homebrew | ✅ Playable |  |
| Altered Carbon | altered_carbon |  | Singe homebrew | ✅ Playable |  |
| Arcade Xperience Vol.1 | arcadex1 |  | Singe homebrew | ✅ Playable |  |
| Arcade Xperience Vol.2 | arcadex2 |  | Singe homebrew | ✅ Playable |  |
| Arcade Xperience Vol.3 | arcadex3 |  | Singe homebrew | ✅ Playable |  |
| Asterix | asterix |  | Singe homebrew | ✅ Playable |  |
| Astro Boy | astroboy |  | Singe homebrew | ✅ Playable |  |
| BD13 | bd13 |  | Singe homebrew (Kimmy) | ✅ Playable |  |
| Cliff Hanger HD (Singe) | cliff_singe |  | Singe homebrew | ✅ Playable |  |
| Cracke | cracke |  | Singe homebrew | ✅ Playable |  |
| Daitarn 3 | daitarn |  | Singe homebrew | ✅ Playable |  |
| Danmachi | danmachi |  | Singe homebrew | ✅ Playable |  |
| Dragon Trainer | dragontrainer |  | Singe homebrew | ✅ Playable |  |
| Dragons Lair Classic | dlclassic |  | Singe homebrew | ✅ Playable |  |
| Dragons Lair Enhanced (Singe) | dle_singe |  | Singe homebrew | ✅ Playable |  |
| Dragons Lair II Enhanced | dl2e |  | Singe homebrew | ✅ Playable |  |
| Dragons Lair TV | dltv |  | Singe homebrew | ✅ Playable |  |
| FBC | fbc |  | Singe homebrew (Kimmy) | ✅ Playable |  |
| Fire and Ice | fireandice |  | Singe homebrew | ✅ Playable |  |
| Friday the 13th | friday13 |  | Singe homebrew | ✅ Playable |  |
| Future Boy Conan | conan |  | Singe homebrew | ✅ Playable |  |
| Johnny Rock Noir | johnnyrocknoir |  | Singe homebrew | ✅ Playable |  |
| Mazinga | mazinga |  | Singe homebrew (Kimmy) | ✅ Playable |  |
| Minesweeper | minesweeper |  | Singe homebrew (non-QTE) | ✅ Playable |  |
| Oeil pour Oeil | oeil |  | Singe homebrew | ✅ Playable |  |
| Princess Mononoke | mononoke |  | Singe homebrew | ✅ Playable |  |
| Puss in Boots | pussinboots |  | Singe homebrew | ✅ Playable |  |
| Rick | rick |  | Singe homebrew (non-QTE) | ✅ Playable |  |
| Roller Coaster | rollercoaster |  | Singe homebrew (non-QTE) | ✅ Playable |  |
| Samurai Jack | samuraijack |  | Singe homebrew | ✅ Playable |  |
| Scrat | scrat |  | Singe homebrew | ✅ Playable |  |
| Sonic the Hedgehog (1996) | sonic1996 |  | Singe homebrew | ✅ Playable |  |
| Space Ace Enhanced (Singe) | sae_singe |  | Singe homebrew | ✅ Playable |  |
| Space Rocks | spacerocks |  | Singe homebrew (non-QTE) | ✅ Playable |  |
| Starship Troopers | starshiptroopers |  | Singe homebrew | ✅ Playable |  |
| Sucker Punch | suckerpunch |  | Singe homebrew | ✅ Playable |  |
| Sugar Rush | sugarrush |  | Singe homebrew | ✅ Playable |  |
| Survival | survival |  | Singe homebrew (non-QTE) | ✅ Playable |  |
| The Secret of NIMH | secretofnimh |  | Singe homebrew | ✅ Playable |  |
| Titan A.E. | titanae |  | Singe homebrew | ✅ Playable |  |
| Tron | tron |  | Singe homebrew | ✅ Playable |  |
| Typing MD2 | typingmd2 |  | Singe homebrew (non-QTE) | ✅ Playable |  |
| Venus Wars | venuswars |  | Singe homebrew | ✅ Playable |  |

### Not supported

Dumped games whose hardware is not emulated (the video can still be watched), games with no known emulator, and games whose disc was never found.

| Game | ID | Year | Manufacturer | Hardware | Status |
|---|---|---|---|---|---|
| Dragons Lair (Atari Europe) | laireuro | 1983 | Atari / Cinematronics | Atari Europe board | Not emulated |
| Goal to Go | gtg | 1983 | Stern | Stern | Not emulated |
| Inter Stellar Zangus (Laser Fantasy vol. 2) | istellar2 | 1984 | Funai / Gakken | Funai | Not emulated |
| Laser Grand Prix | lgp | 1983 | Taito | Taito | Not emulated |
| Project Dragoon | gal3 | 1990 | Namco | Namco | Not emulated |
| Revelations | revlatns | 1991 | Nova Productions | Nova | Not emulated |
| Space Ace (Atari Europe) | aceeuro | 1984 | Atari / Cinematronics | Atari Europe board | Not emulated |
| Star Rider | starrider | 1983 | Williams | Williams | Not emulated |
| Vision Quest | visnqust | 1992 | Kramer Manufacturing / Nova | Kramer / Nova | Not emulated |
| Zorton Brothers | zorton | 1993 | Web Picmatic | Picmatic | Not emulated |
| Albegas / Cybernaut | albegas | 1983 | Sega | Not dumped | Not dumped |
| Atomic Castle | atomiccastle | 1984 | Laserdisc Computer Systems | Not dumped | Not dumped |
| Battlestar Galactica | bsg | 1984 | Atari | Not dumped | Not dumped |
| Captain Zapp | captainzapp | 1985 | Universal | Not dumped | Not dumped |
| Cosmos Circuit | cosmoscircuit | 1984 | Taito | Not dumped | Not dumped |
| Eon and the Time Tunnel | eon | 1983 | Laserdisc Computer Systems | Not dumped | Not dumped |
| Genma Taisen | genmataisen | 1983 | Data East | Not dumped | Not dumped |
| Gold Medal with Bruce Jenner | goldmedal | 1984 | Stern | Not dumped | Not dumped |
| Max Mile | maxmile | 1984 | Konami | Not dumped | Not dumped |
| Pitchman | pitchman | 1983 | Laserdisc Computer Systems | Not dumped | Not dumped |
| Road Runner (laserdisc) | roadrunnerld | 1984 | Atari | Not dumped | Not dumped |
| Shootout at Old Tucson | oldtucson | 1994 | American Laser Games | Not dumped | Not dumped |
| The Spectre Files - Deathstalker | spectrefiles | 1987 | Midway | Not dumped | Not dumped |
| Top Gear | topgear | 1984 | Universal | Not dumped | Not dumped |
| Attack of the Zolgear | zolgear | 1994 | Namco | Video only | Video only |
| Casino Strip | casinostrip | 1984 | Status Games | Video only | Video only |
| LD Mahjong 4 Shabon-Dama | ldmahjong4 | 1990 | Nichibutsu | Video only | Video only |
| NFL Football | nflfoot | 1983 | Bally Midway | Video only | Video only |
| Quarter Horse | quarterh | 1983 | Electro-Sport | Video only | Video only |
| Street Viper | streetviper | 1994 | Nova | Video only | Video only |
| Thunder Storm | thunderstorm | 1984 | Data East | Video only | Video only |

---

## MAME laserdisc games (CHD)

Games that MAME stores as a laserdisc **CHD** (e.g. Cube Quest, Firefox, M.A.C.H. 3, Us vs. Them) must first be converted
to `.m2v` (video), `.ogg` (audio) and `.vbi` (frame numbers read from the disc's VBI lines). `gwld_tool.py` then uses the `.vbi`
file instead of a framefile to know which disc frame each picture is.

Tools: `chdman` (comes with MAME) and `ffmpeg` in the PATH. Put this in a `.bat` file in the folder holding the `.chd` files and run it:

```bat
for /r %%i in (*.chd) do chdman extractld -i "%%i" -o "%%~ni.avi" & chdman dumpmeta -i "%%i" -t AVLD -o "%%~ni.vbi" & ffmpeg -i "%%~ni.avi" -c:v mpeg2video -b:v 6000k -an "%%~ni.m2v" -vn -c:a libvorbis -q:a 5 "%%~ni.ogg"
```

(Typed directly in a command prompt instead of a `.bat`, use `%i` / `%~ni` instead of `%%i` / `%%~ni`.)
Keep `game.m2v`, `game.ogg` and `game.vbi` together (the `.avi` can be deleted), then convert with `gwld_tool.py` as usual.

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
- Thanks to **sylverb** for [Game & Watch Retro-Go SD](https://github.com/sylverb/game-and-watch-retro-go-sd), the firmware
  and the core/homebrew template (MIT) this core is built on.
- Thanks to **julenvitoria** for [ScummVM for Game & Watch (Retro-Go SD)](https://github.com/julenvitoria/scummvm-retro-go-sd).
- Thanks to the **Hypseus Singe** project ([github.com/DirtBagXon/hypseus-singe](https://github.com/DirtBagXon/hypseus-singe))
  and its game data ([hypseus_singe_data](https://github.com/DirtBagXon/hypseus_singe_data)).
- Third-party code included: Lua 5.1 (MIT), Z80 core by Nicolas Allemand (MIT, `src/rom/LICENSE.z80`),
  stb_truetype (public domain), TLSF allocator by Matthew Conte (BSD).
- Hypseus Singe and MAME were used only as **behaviour references**; no code was copied from them.
- Game data, ROMs and videos belong to their respective owners and are not distributed here.
