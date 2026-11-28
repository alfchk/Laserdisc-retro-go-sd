# Core Laserdisc pour Game & Watch Retro-Go SD (v2.0.0-rc1-test)

Ce dossier est un projet de core séparé, basé sur le modèle officiel
`retro-go-sd-templates`. Il produit **`laserdisc.bin`**, à copier dans
`/cores/` sur la carte SD.

## Le firmware n'a pas besoin d'être modifié

Dans la v2.0, les cores ne sont plus intégrés au firmware. Au démarrage, le
firmware lit chaque fichier `/cores/*.bin` et crée un onglet dans le menu à
partir des informations rangées dans le core :

- nom de l'onglet : **Laserdisc**
- dossier des jeux : **/roms/laserdisc/**
- extension : **.gwld**

Utilise donc le firmware officiel de la release v2.0.0-rc1-test
(`retro-go_update.bin`), sans modification.

## Compiler (sous Windows)

### Avec Docker (le plus simple)

1. Installe Docker Desktop.
2. Dans PowerShell, va dans ce dossier puis lance :
   ```
   make docker
   ```
   (Si `make` n'existe pas sous Windows, ouvre un terminal WSL/Ubuntu dans ce
   dossier et lance la même commande.)
3. Le fichier `laserdisc.bin` apparaît dans ce dossier.

### Avec le compilateur ARM installé (WSL/Ubuntu)

```
sudo apt install gcc-arm-none-eabi make python3-pil
make
```

## Carte SD

```
/cores/laserdisc.bin
/roms/laserdisc/Dragon's Lair.gwld   (+ .txt, + .gwli, + .gwls facultatif)
/bios/laserdisc/<identifiant>/      (ROM ou scripts Singe, pour plus tard)
```

- `.txt` : identifiant du jeu (indispensable)
- `.gwli` : index des clips (sinon : 1 image disque = 1 image)
- `.gwls` : fichier de scènes (mode jeu façon DirkSimple). Sans lui, le core
  démarre en mode libre (lecteur avec affichage du temps et de l'image disque).

## Commandes

Mode libre : A lecture/pause, Gauche/Droite ±10 s, Haut/Bas ±1 min,
B (en pause) image suivante.

Mode jeu (.gwls) : GAME pour jouer, croix pour les directions, A ou B épée.

## Ce qui n'a pas été vérifié

Le code a été vérifié avec les en-têtes du SDK, mais n'a pas encore été
compilé avec le compilateur ARM ni testé sur la console. Si la compilation
signale une erreur, envoie-la telle quelle.
