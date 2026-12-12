# Heavy Weight

An addon for [Kerosene](https://kerosene.gg): GTA VI, Xbox Series build 1.0.2.1, story mode, offline only.

The game has four body fat levels. This adds ten more on top for Lucia and Jason: Chubby 1-4, High 1-5 and Max.
Eat too much and sleep, and they go on gaining; train and eat less, and they lose it again, one stage a night.

<p>
  <img src="screenshots/lucia-on-the-couch.jpg" height="300" alt="Lucia on the couch">
  <img src="screenshots/jason.jpg" height="300" alt="Jason in an open shirt">
  <img src="screenshots/lucia-at-the-store.jpg" height="300" alt="Lucia eating a snack at the store">
</p>

## What it does

- Body, face and clothes follow the stage, for the one you play, the companion, the wardrobe and the pause menu.
- Belly physics, arms held out from a wide body, and fit settings for each garment.
- The Fitness app and the pause menu show the stage's name; the pause menu shows a weight to match.
- Stages are kept per save slot.

## You need

- Kerosene 0.10.0 or newer with its ViceHook: https://kerosene.gg
- Game build 1.0.2.1. Made and tested under Vodka. Other layers (larp and its forks, VIctory, darner..) are untested;
  where the layer differs, faces keep the game's own shape.

## Install

1. Close the game. Back up your saves.
2. Copy this zip's "mods" folder over the one that has Kerosene.asi in it.
3. Start the game, open Kerosene's menu: Addons > Heavy Weight.

Don't use Kerosene's own Wardrobe > Body Shape for Jason and Lucia at the same time: both want to shape the same body.

## Remove

Delete HeavyWeight.asi and the folder `mods\Kerosene\addons\heavy-weight`. The game's own level is never set above
what it was, so your saves go on working without the addon.

## Make it yours

The files in `mods\Kerosene\addons\heavy-weight` can be edited while the game runs; then Tools > Reload Settings Files.
- lucia_fat_medium.ini (her Chubby 4), lucia_fat_max.ini, jason_fat_max.ini: the bodies at those stages; the stages between are blended.
  body.* percent, face.* percent, fit.arms_out degrees, fit.shoulder_w cm, physics.belly* percent, stats.weight pounds.
- garments.ini: clothes, made on the addon's Clothes page.

## Problems

Send mods\ViceHook.log and say which layer (emulator) and Kerosene version you use.

## Build

Windows, Visual Studio 2022 with "Desktop development with C++". Clone Kerosene beside this folder, then run `build.bat`:

```
git clone https://github.com/ACDevkit/Kerosene ..\Kerosene
build.bat
```

`settings\` goes into `mods\Kerosene\addons\heavy-weight\`, `build\HeavyWeight.asi` into `mods\`.

## License

MIT, see [LICENSE](LICENSE). Please keep the credits below when you reuse it.

## Credits

See [CREDITS.txt](CREDITS.txt): built on the work of **KLVS and Z-ROX**, Modmee, the Kerosene contributors, letilav0 and 0x000NULL.
Reused code keeps its licences ([LICENCES.txt](LICENCES.txt)).

A fan project, not affiliated with Rockstar Games or Take-Two. No game files are included.
