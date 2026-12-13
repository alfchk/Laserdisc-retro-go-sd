# Core Laserdisc pour Game & Watch Retro-Go SD

> *English version: [README.md](README.md)*

Un core dynamique pour [Game & Watch Retro-Go SD](https://github.com/sylverb/game-and-watch-retro-go-sd)
qui fait tourner les **jeux d'arcade laserdisc** sur la Game & Watch de Nintendo (STM32H7B0) :

- **Jeux vidéo seule** (Dragon's Lair, Space Ace…) pilotés par la logique d'origine du jeu.
- **Cartes d'arcade à ROM** : le programme d'origine tourne sur un processeur émulé
  (Z80, 6502, 6809, 8086/8088, 68000), avec l'incrustation graphique, les puces sonores et le lecteur laserdisc.
- **Jeux Singe** (scripts Lua + vidéo) : jeux American Laser Games (Mad Dog McCree, Crime Patrol…),
  portages Singe et jeux fanmade du dépôt [hypseus_singe_data](https://github.com/DirtBagXon/hypseus_singe_data).

Les vidéos sont réencodées sur PC en 320×240 / 24 i/s avec `tools/gwld_tool.py`, en un seul fichier
`.gwld` par jeu. **Aucune ROM ni aucune vidéo n'est fournie** : il faut posséder ses propres copies des jeux.

---

## Installation

1. Utilisez le firmware Retro-Go SD **v2.0 ou plus récent** (cores dynamiques, firmware non modifié).
2. Copiez `laserdisc.bin` dans `/cores/` sur la carte SD. Le menu affiche un onglet **Laserdisc**
   qui liste `/roms/laserdisc/*.gwld`.
3. Préparez vos jeux avec les outils : voir **[docs/NOTICE_FR.md](docs/NOTICE_FR.md)**.

Organisation de la carte SD :

```
/cores/laserdisc.bin
/roms/laserdisc/Titre.gwld      vidéo convertie
/roms/laserdisc/Titre.gwli      index des clips
/roms/laserdisc/Titre.txt       identifiant du jeu
/roms/laserdisc/Titre.gwlp      paquet Singe (jeux Singe seulement)
/bios/laserdisc/<id>/           ROMs des jeux d'arcade à ROM
/covers/laserdisc/Titre.img     jaquette du menu (facultatif)
```

Les fichiers `laserdisc.bin` compilés sont publiés dans les **Releases** du dépôt quand ils sont disponibles.

---

## Outils (`tools/`)

| Fichier | Rôle |
|---|---|
| `gwld_tool.py` | convertit les vidéos en `.gwld`, fabrique les paquets Singe (`.gwlp`), les jaquettes, répare, liste les jeux connus |
| `luabc.py` | lecture/écriture du bytecode Lua 5.1, pour les jeux Singe compilés |
| `luac_gw.exe` | compilateur Lua pour Windows, identique au Lua de la console (source : `host/luac_gw.c`) |
| `tq_voice.py` | Thayer's Quest : fabrique `tqvoice.bin` (les phrases du jeu dites par la voix de Windows) à partir des ROMs du jeu ; à copier dans `/bios/laserdisc/tq/` |

Il faut Python 3 et ffmpeg/ffprobe dans le PATH ; en option `pip install pillow fonttools`.
Notice complète : [docs/NOTICE_FR.md](docs/NOTICE_FR.md) · [docs/NOTICE_EN.md](docs/NOTICE_EN.md)

---

## Jeux compatibles, par système

**88 jeux** sont jouables :

- **Cinematronics** (6): Dragons Lair, Dragons Lair (Enhancement v1.1), Dragons Lair (Enhancement v2.0), Dragons Lair (Enhancement v2.1), Space Ace, Space Ace (Enhancement)
- **Leland** (2): Dragons Lair II - Time Warp, Space Ace 91
- **Sega** (4): Astron Belt, Galaxy Ranger, GP World, Star Blazer
- **Data East** (3): Begas Battle, Cobra Command, Road Blaster
- **Konami** (1): Badlands
- **Funai** (2): Eshs Aurunmilla, Interstellar
- **Universal** (1): Super Don Quix-ote
- **Stern** (1): Cliff Hanger
- **Gottlieb / Mylstar** (2): M.A.C.H. 3, Us vs. Them
- **Atari** (1): Firefox
- **Simutrek** (1): Cube Quest
- **RDI Video Systems** (1): Thayers Quest
- **Singe (jeux d'arcade et portages)** (20): Chantzes Stone, Cops, Crime Patrol, Crime Patrol 2 - Drug Wars, Fast Draw Showdown, Freedom Fighter, Gallaghers Gallery, Mad Dog II The Lost Gold, Mad Dog McCree, Marbella Vice, Ninja Hayate, Platoon, Space Battleship Yamato, Space Pirates, The Last Bounty Hunter, Tierras Salvajes, Time Gal, Time Traveler, Triad Stone, Who Shot Johnny Rock
- **Singe (jeux fanmade)** (43): A Nightmare on Elm Street, Altered Carbon, Arcade Xperience Vol.1, Arcade Xperience Vol.2, Arcade Xperience Vol.3, Asterix, Astro Boy, BD13, Cliff Hanger HD (Singe), Cracke, Daitarn 3, Danmachi, Dragon Trainer, Dragons Lair Classic, Dragons Lair Enhanced (Singe), Dragons Lair II Enhanced, Dragons Lair TV, FBC, Fire and Ice, Friday the 13th, Future Boy Conan, Johnny Rock Noir, Mazinga, Minesweeper, Oeil pour Oeil, Princess Mononoke, Puss in Boots, Rick, Roller Coaster, Samurai Jack, Scrat, Sonic the Hedgehog (1996), Space Ace Enhanced (Singe), Space Rocks, Starship Troopers, Sucker Punch, Sugar Rush, Survival, The Secret of NIMH, Titan A.E., Tron, Typing MD2, Venus Wars

Le tableau détaillé (identifiants, notes, jeux non pris en charge) est dans le [README.md](README.md#compatible-games-by-system) (en anglais). Les jeux VHS (Action Max, Captain Power, Video Driver) sont lus par le [core VHS](https://github.com/alfchk/Actionmax-retro-go-sd), séparé.

---

## Jeux laserdisc de MAME (CHD)

Les jeux que MAME fournit en **CHD** laserdisc (ex. Cube Quest, Firefox, M.A.C.H. 3, Us vs. Them) doivent d'abord être
convertis en `.m2v` (vidéo), `.ogg` (son) et `.vbi` (numéros d'image lus dans les lignes VBI du disque). `gwld_tool.py`
utilise ensuite le `.vbi` à la place d'un framefile.

Outils : `chdman` (fourni avec MAME) et `ffmpeg` dans le PATH. Mettre ceci dans un fichier `.bat` dans le dossier des `.chd`
et le lancer :

```bat
for /r %%i in (*.chd) do chdman extractld -i "%%i" -o "%%~ni.avi" & chdman dumpmeta -i "%%i" -t AVLD -o "%%~ni.vbi" & ffmpeg -i "%%~ni.avi" -c:v mpeg2video -b:v 6000k -an "%%~ni.m2v" -vn -c:a libvorbis -q:a 5 "%%~ni.ogg"
```

(Tapée directement dans une invite de commandes, remplacer `%%i` / `%%~ni` par `%i` / `%~ni`.)
Garder `jeu.m2v`, `jeu.ogg` et `jeu.vbi` ensemble (le `.avi` peut être supprimé), puis convertir avec `gwld_tool.py`.

---

## Compilation

Avec l'image Docker de Retro-Go SD :

```
docker run --rm -v "%cd%:/opt/workdir" -w /opt/workdir sylverb/retro-go-sd-builder:v1.5 make -j4 PROJECT_KIND=core
```

(ou `make docker`, ou `make` avec `arm-none-eabi-gcc` installé). Le résultat est `laserdisc.bin`.

---

## Crédits et licences

- Auteur : **alfchk**.
- Merci à **sylverb** pour [Game & Watch Retro-Go SD](https://github.com/sylverb/game-and-watch-retro-go-sd), le firmware
  et le modèle de core/homebrew (MIT) sur lequel ce core est construit.
- Merci à **julenvitoria** pour [ScummVM pour Game & Watch (Retro-Go SD)](https://github.com/julenvitoria/scummvm-retro-go-sd).
- Merci au projet **Hypseus Singe** ([github.com/DirtBagXon/hypseus-singe](https://github.com/DirtBagXon/hypseus-singe))
  et à ses données de jeux ([hypseus_singe_data](https://github.com/DirtBagXon/hypseus_singe_data)).
- Code tiers inclus : Lua 5.1 (MIT), cœur Z80 de Nicolas Allemand (MIT, `src/rom/LICENSE.z80`),
  stb_truetype (domaine public), allocateur TLSF de Matthew Conte (BSD).
- Hypseus Singe et MAME ont servi uniquement de **référence de comportement** ; aucun code n'en a été copié.
- Les jeux, ROMs et vidéos appartiennent à leurs propriétaires et ne sont pas distribués ici.
