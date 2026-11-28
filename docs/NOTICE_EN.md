# Laserdisc core for Game & Watch (retro-go SD) — User guide

This guide explains how to prepare laserdisc games for the console yourself: arcade games
(Dragon's Lair, Space Ace, Cobra Command…) and **Singe** games, including the **fan-made** games
from the [hypseus_singe_data](https://github.com/DirtBagXon/hypseus_singe_data) repository.

Videos are not provided: you need the original game videos.

---

## 1. What to install on the PC

| Software | Required | Purpose |
|---|---|---|
| Python 3 (python.org) | yes | runs `gwld_tool.py` |
| ffmpeg and ffprobe (ffmpeg.org), available in the PATH | yes | video and sound conversion |
| Pillow and fontTools: `pip install pillow fonttools` | recommended | smaller images and fonts in Singe packs |

These files are in the `tools/` folder of the repository; keep them **in the same folder**:

- `gwld_tool.py`: the tool;
- `luabc.py`: required for Singe games whose program is compiled (`.bin` files);
- `luac_gw.exe` (Windows): precompiles Singe scripts for the console. Without it, scripts are kept
  as text and compiled when the game starts on the console (slower, uses more memory).

To check the installation: `python gwld_tool.py --help`

---

## 2. SD card layout

```
/cores/laserdisc.bin                 the core
/roms/laserdisc/Title.gwld           the converted video
/roms/laserdisc/Title.gwli           the clip index (made with the video)
/roms/laserdisc/Title.txt            the game identifier
/roms/laserdisc/Title.gwlp           the Singe pack (Singe games only)
/bios/laserdisc/<identifier>/        arcade game ROMs (e.g. /bios/laserdisc/lair/)
/covers/laserdisc/Title.img          the cover (optional)
```

All files of one game share **the same name** (Title). That name is what links them together.

---

## 3. Singe and fan-made games (Tron, Asterix, Sucker Punch…)

### a) Prepare the folders

1. Download the `hypseus_singe_data` repository (*Code > Download ZIP* on GitHub) and unzip it.
2. Keep the `00-singe2` folder structure: the **`Framework`** folder must stay **next to** the
   game folders (many games need it).
3. Open the game's text file (e.g. `Tron\Tron.txt`): it gives the expected video name
   (e.g. `tron.m2v`). Put the video (and its `.ogg` sound if separate) in the game's `Video`
   sub-folder (e.g. `Tron\Video\tron.m2v` and `Tron\Video\tron.ogg`).

### b) Convert the video

Open a command prompt **in the game folder** (or in `00-singe2` to convert every game that
has its video), then:

```
python <path>\gwld_tool.py
```

The tool writes `gwld_output\Tron.gwld`, `Tron.gwli` and `Tron.txt`. Conversion takes a while
(several minutes per game). A report is shown at the end.

### c) Build the Singe pack

From **the same folder** as step b (so the `.gwli` index is included in the pack):

```
python <path>\gwld_tool.py --singe <path>\00-singe2\Tron --title "Tron"
```

The title must be **exactly the name of the .gwld** (without `.gwld`). The pack is written to
`gwld_output\Tron.gwlp`.

If the game folder has several start `.singe` files, pick one with `--script`
(e.g. `--script Triad_HD.singe`).

### d) Copy to the SD card

Copy `Tron.gwld`, `Tron.gwli`, `Tron.txt` and `Tron.gwlp` to `/roms/laserdisc/`.

### Known limits

- The console has little memory (about 470 KB for the program, images and fonts).
  The repository games are expected to fit, but a game with many large images
  (e.g. *Sonic the Hedgehog 1996*) may run out of memory.
- *Cops* (modified program format) does not work.
- Sounds, even very long ones, are fine: they are streamed from the SD card.

---

## 4. Arcade games (Dragon's Lair, Space Ace, Cobra Command…)

1. Put the game video and its framefile (the `.txt` file shipped with Hypseus/Daphne games)
   in one folder, then run `python gwld_tool.py` in that folder.
2. Copy the created `.gwld`, `.gwli` and `.txt` to `/roms/laserdisc/`.
3. Copy the game ROMs to `/bios/laserdisc/<identifier>/`. The identifier is written in the
   `.txt`. List of known games and their identifiers: `python gwld_tool.py --list`.

---

## 5. Other useful commands

| Command | Use |
|---|---|
| `python gwld_tool.py --list` | known laserdisc games and their status |
| `python gwld_tool.py --covers <SD>\roms\laserdisc` | menu covers, from `.png`/`.jpg` pictures named like the game, placed next to the `.gwld` files |
| `python gwld_tool.py --fix <SD>\roms\laserdisc` | repairs videos that show a blue screen |
| `python gwld_tool.py --link "New.gwld" "Existing.gwld" identifier` | two games on the same video (e.g. Space Ace '91) |
| `python gwld_tool.py --extract "Game.gwld" 300 60` | extracts 60 s from 300 s as `.mp4` to check on PC |
| `python gwld_tool.py --cadence <SD>\roms\laserdisc` | creates missing `.gwli` files for old conversions |

`<SD>` is the drive letter of the SD card on the PC (for example `E:`).

---

## 6. Troubleshooting

- **"ffmpeg" not found**: ffmpeg is not in the PATH. Install it and reopen the command prompt.
- **Singe game does not start**: check that the `.gwlp` has exactly the same name as the `.gwld`,
  and that the `Framework` folder was next to the game folder during step c.
- **Blue screen during the video**: run `--fix` on the SD card folder.
- **Video out of sync with the game**: the `.gwli` is missing or misnamed; redo step b.
