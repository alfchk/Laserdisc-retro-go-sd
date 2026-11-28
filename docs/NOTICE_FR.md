# Core Laserdisc pour Game & Watch (retro-go SD) — Notice

Cette notice explique comment préparer soi-même les jeux laserdisc pour la console :
les jeux d'arcade (Dragon's Lair, Space Ace, Cobra Command…) et les jeux **Singe**,
y compris les jeux **fanmade** du dépôt [hypseus_singe_data](https://github.com/DirtBagXon/hypseus_singe_data).

Les vidéos ne sont pas fournies : il faut posséder les vidéos d'origine des jeux.

---

## 1. Ce qu'il faut installer sur le PC

| Logiciel | Obligatoire | Rôle |
|---|---|---|
| Python 3 (python.org) | oui | lance `gwld_tool.py` |
| ffmpeg et ffprobe (ffmpeg.org), accessibles dans le PATH | oui | conversion des vidéos et des sons |
| Pillow et fontTools : `pip install pillow fonttools` | conseillé | images et polices plus légères dans les paquets Singe |

Ces fichiers sont dans le dossier `tools/` du dépôt ; gardez-les **dans le même dossier** :

- `gwld_tool.py` : l'outil ;
- `luabc.py` : indispensable pour les jeux Singe dont le programme est compilé (fichiers `.bin`) ;
- `luac_gw.exe` (Windows) : précompile les scripts Singe pour la console. Sans lui, les scripts
  sont gardés en texte et compilés au démarrage du jeu sur la console (plus lent, plus de mémoire).

Pour vérifier l'installation : `python gwld_tool.py --help`

---

## 2. Organisation de la carte SD

```
/cores/laserdisc.bin                 le core
/roms/laserdisc/Titre.gwld           la vidéo convertie
/roms/laserdisc/Titre.gwli           l'index des clips (créé avec la vidéo)
/roms/laserdisc/Titre.txt            l'identifiant du jeu
/roms/laserdisc/Titre.gwlp           le paquet Singe (jeux Singe seulement)
/bios/laserdisc/<identifiant>/       les ROMs des jeux d'arcade (ex. /bios/laserdisc/lair/)
/covers/laserdisc/Titre.img          la jaquette (facultatif)
```

Tous les fichiers d'un même jeu portent **le même nom** (Titre). C'est ce nom qui les relie.

---

## 3. Jeux Singe et jeux fanmade (Tron, Asterix, Sucker Punch…)

### a) Préparer les dossiers

1. Téléchargez le dépôt `hypseus_singe_data` (bouton *Code > Download ZIP* sur GitHub) et décompressez-le.
2. Gardez la structure du dossier `00-singe2` : le dossier **`Framework`** doit rester **à côté** des
   dossiers des jeux (beaucoup de jeux en ont besoin).
3. Ouvrez le fichier texte du jeu (ex. `Tron\Tron.txt`) : il indique le nom de la vidéo attendue
   (ex. `tron.m2v`). Posez la vidéo (et son son `.ogg` s'il est séparé) dans le sous-dossier `Video`
   du jeu (ex. `Tron\Video\tron.m2v` et `Tron\Video\tron.ogg`).

### b) Convertir la vidéo

Ouvrez une invite de commandes **dans le dossier du jeu** (ou dans `00-singe2` pour convertir
tous les jeux qui ont leur vidéo), puis :

```
python <chemin>\gwld_tool.py
```

L'outil crée `gwld_output\Tron.gwld`, `Tron.gwli` et `Tron.txt`. La conversion est longue
(plusieurs minutes par jeu). Un compte rendu s'affiche à la fin.

### c) Fabriquer le paquet Singe

Depuis **le même dossier** que l'étape b (pour que l'index `.gwli` soit repris dans le paquet) :

```
python <chemin>\gwld_tool.py --singe <chemin>\00-singe2\Tron --title "Tron"
```

Le titre doit être **exactement le nom du .gwld** (sans `.gwld`). Le paquet est créé dans
`gwld_output\Tron.gwlp`.

Si le dossier du jeu contient plusieurs fichiers `.singe` de lancement, choisissez-le avec
`--script` (ex. `--script Triad_HD.singe`).

### d) Copier sur la carte SD

Copiez `Tron.gwld`, `Tron.gwli`, `Tron.txt` et `Tron.gwlp` dans `/roms/laserdisc/`.

### Limites connues

- La console a peu de mémoire (environ 470 Ko pour le programme, les images et les polices).
  Les jeux du dépôt sont prévus pour passer, mais un jeu très chargé en grandes images
  (ex. *Sonic the Hedgehog 1996*) peut manquer de mémoire.
- Le jeu *Cops* (programme au format modifié) ne fonctionne pas.
- Les sons, même très longs, ne posent pas de problème : ils sont lus depuis la carte SD.

---

## 4. Jeux d'arcade (Dragon's Lair, Space Ace, Cobra Command…)

1. Posez la vidéo du jeu et son framefile (le fichier `.txt` fourni avec les jeux Hypseus/Daphne)
   dans un même dossier, puis lancez `python gwld_tool.py` dans ce dossier.
2. Copiez le `.gwld`, le `.gwli` et le `.txt` créés dans `/roms/laserdisc/`.
3. Copiez les ROMs du jeu dans `/bios/laserdisc/<identifiant>/`. L'identifiant est écrit dans le
   `.txt`. La liste des jeux reconnus et de leurs identifiants : `python gwld_tool.py --list`.

---

## 5. Autres commandes utiles

| Commande | Usage |
|---|---|
| `python gwld_tool.py --list` | liste des jeux laserdisc connus et de leur état |
| `python gwld_tool.py --covers <SD>\roms\laserdisc` | jaquettes du menu, à partir d'images `.png`/`.jpg` portant le nom du jeu, posées à côté des `.gwld` |
| `python gwld_tool.py --fix <SD>\roms\laserdisc` | répare les vidéos qui donnent un écran bleu |
| `python gwld_tool.py --link "Nouveau.gwld" "Existant.gwld" identifiant` | deux jeux sur la même vidéo (ex. Space Ace '91) |
| `python gwld_tool.py --extract "Jeu.gwld" 300 60` | extrait 60 s à partir de 300 s en `.mp4` pour vérifier sur PC |
| `python gwld_tool.py --cadence <SD>\roms\laserdisc` | crée les `.gwli` manquants de vieilles conversions |

`<SD>` est la lettre de la carte SD sur le PC (par exemple `E:`).

---

## 6. En cas de problème

- **« ffmpeg » introuvable** : ffmpeg n'est pas dans le PATH. Installez-le et rouvrez l'invite de commandes.
- **Le jeu Singe ne démarre pas** : vérifiez que le `.gwlp` a exactement le même nom que le `.gwld`,
  et que le dossier `Framework` était bien à côté du dossier du jeu lors de l'étape c.
- **Écran bleu pendant la vidéo** : lancez `--fix` sur le dossier de la carte SD.
- **Images décalées par rapport au jeu** : le `.gwli` manque ou n'a pas le bon nom ; refaites l'étape b.
