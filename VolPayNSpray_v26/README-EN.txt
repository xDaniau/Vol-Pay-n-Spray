# Vol Pay'n'Spray


A single-player mod for GTA VI on PC. It lets you steal the vehicles the game refuses to give you, using the game's own break-in, key cloning and mounting animations. No teleporting and no fake cutscene.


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

