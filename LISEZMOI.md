# Core Laserdisc pour Game & Watch Retro-Go SD

> **Projet en cours.** Beaucoup de jeux tournent déjà, certains ont encore des défauts connus,
> et quelques-uns ne sont pas encore émulés. Voir le tableau détaillé dans le [README](README.md#game-status).
>
> *English version: [README.md](README.md)*

Un core dynamique pour [Game & Watch Retro-Go SD](https://github.com/sylverb/game-and-watch-retro-go-sd)
qui fait tourner les **jeux d'arcade laserdisc** sur la Game & Watch de Nintendo (STM32H7B0) :

- **Jeux vidéo seule** (Dragon's Lair, Space Ace…) pilotés par la logique d'origine du jeu.
- **Cartes d'arcade à ROM** : le programme d'origine tourne sur un processeur émulé
  (Z80, 6502, 6809, 8086/8088), avec l'incrustation graphique, les puces sonores et le lecteur laserdisc.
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

Il faut Python 3 et ffmpeg/ffprobe dans le PATH ; en option `pip install pillow fonttools`.
Notice complète : [docs/NOTICE_FR.md](docs/NOTICE_FR.md) · [docs/NOTICE_EN.md](docs/NOTICE_EN.md)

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
- Basé sur le modèle de core/homebrew Retro-Go SD (MIT) et sur
  [Game & Watch Retro-Go SD](https://github.com/sylverb/game-and-watch-retro-go-sd) de sylverb.
- Code tiers inclus : Lua 5.1 (MIT), cœur Z80 de Nicolas Allemand (MIT, `src/rom/LICENSE.z80`),
  stb_truetype (domaine public), allocateur TLSF de Matthew Conte (BSD).
- Hypseus Singe et MAME ont servi uniquement de **référence de comportement** ; aucun code n'en a été copié.
- Les jeux, ROMs et vidéos appartiennent à leurs propriétaires et ne sont pas distribués ici.
