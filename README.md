# Vol Pay'n'Spray

**English** | [Français](#français)

A single-player mod for GTA VI on PC. It lets you steal the vehicles the game refuses to give you, using the game's own break-in, key cloning and mounting animations. No teleporting and no fake cutscene.

![Icon of the phone app](images/icon.png)

<p>
  <img src="images/phone.png" height="420" alt="Home screen of the in-game phone with the Vol auto icon">
  <img src="images/app.png" height="420" alt="The Vol auto app: steal this vehicle, automatic mode, surcharge and shortcut">
</p>

## What it does

- Steal protected vehicles at the Pay 'n' Spray, at Randy's and in the rental area, motorcycles included.
- Adds a **Vol auto** app to the in-game phone. Nothing else is drawn on screen.
- Stolen rentals can be registered at the garage, for a surcharge of 75% of the price (adjustable in the app).
- Police and military vehicles can be registered too. Their tracker is removed in front of the garage.
- Registered vehicles stay customizable after a restart.
- Trackers on ordinary cars are untouched: you still need to unlock Randy's service.

## Requirements

- GTA VI Xbox Series build **1.0.2.1**, launched with **Suspect**
- **ViceHook** (tested with 0.38.0; the phone app needs 0.33 or newer)
- Single-player only

No game file, ViceHook file or launcher is included here.

## Install

1. Back up your save.
2. Download the zip from the **Releases** page.
3. Copy `VolPayNSpray.asi` into `%LOCALAPPDATA%\VIctorySuspect\mods`.
4. Start the game with Suspect. If it is already running, press **Insert**.

To uninstall, delete `VolPayNSpray.asi` from that folder.

## Use

The app is in French for now.

1. Stand near the vehicle, take out the phone and open **Vol auto**.
2. Press **A** on **Voler ce véhicule** ("Steal this vehicle").
3. Put the phone away with **B**, then steal the vehicle as you would in the street.
4. **Motorcycles:** stand right next to the seat, press **Y** once and don't move.

| In the app | Meaning |
|---|---|
| Automatique | Prepares vehicles as you approach. Paused during missions. Turns off renting near rental vehicles. |
| Supplément | Surcharge for registering a stolen rental |
| Raccourci J | Shortcut: J, or LB + D-pad right (off by default) |

## Known limits

- The mod relies on this exact game build. Other builds may not work.
- It has only been tested in game on one PC.
- A motorcycle sometimes needs a second press of **Y**.

If something fails, open an issue with the `[Vol Pay'n'Spray]` lines of `ViceHook.log`. Remove anything personal first.

## Build

Run `source\compiler.bat` (Visual Studio 2019 Community, C++).

## Credits

Uses the ViceHook SDK by Ethan Aldrich (MIT, see `source/sdk/LICENSE-ViceHook.txt`). The code was written with the help of Claude (AI).

Unofficial fan project, not affiliated with Rockstar Games or Take-Two.

---

## Français

Un mod solo pour GTA VI sur PC. Il permet de voler les véhicules que le jeu refuse, avec les animations du jeu : forcer la serrure, cloner la clé, monter sur la moto. Pas de téléportation ni de fausse scène.

<p>
  <img src="images/phone.png" height="420" alt="Accueil du téléphone du jeu avec l'icône Vol auto">
  <img src="images/app.png" height="420" alt="L'appli Vol auto : voler ce véhicule, mode automatique, supplément et raccourci">
</p>

### Ce qu'il fait

- Vol des véhicules protégés au Pay 'n' Spray, chez Randy et dans la zone de location, motos comprises.
- Ajoute l'appli **Vol auto** au téléphone du jeu. Rien d'autre ne s'affiche à l'écran.
- Les locations volées s'enregistrent au garage, avec un supplément de 75 % du prix (réglable dans l'appli).
- Les véhicules de police et militaires s'enregistrent aussi. Leur traceur est retiré devant le garage.
- Les véhicules enregistrés restent personnalisables après un redémarrage.
- Les traceurs des voitures ordinaires ne changent pas : il faut débloquer le service de Randy.

### Il te faut

- GTA VI Xbox Series **1.0.2.1**, lancé avec **Suspect**
- **ViceHook** (testé avec la 0.38.0 ; l'appli demande la 0.33 ou plus récent)
- Solo uniquement

Aucun fichier du jeu, de ViceHook ou du lanceur n'est fourni ici.

### Installer

1. Sauvegarde ta partie.
2. Télécharge le zip dans **Releases**.
3. Copie `VolPayNSpray.asi` dans `%LOCALAPPDATA%\VIctorySuspect\mods`.
4. Lance le jeu avec Suspect. S'il tourne déjà, appuie sur **Insert**.

Pour le retirer, supprime `VolPayNSpray.asi` de ce dossier.

### Utiliser

1. Près du véhicule, sors le téléphone et ouvre **Vol auto**.
2. Appuie sur **A** sur **Voler ce véhicule**.
3. Range le téléphone avec **B**, puis vole le véhicule comme dans la rue.
4. **Motos :** colle-toi à la selle, appuie une fois sur **Y** et ne bouge pas.

### Limites connues

- Le mod dépend de cette version précise du jeu.
- Il n'a été testé en jeu que sur un seul PC.
- Une moto demande parfois un deuxième appui sur **Y**.

Projet de fan non officiel, sans lien avec Rockstar Games ou Take-Two. Code écrit avec l'aide de Claude (IA).
