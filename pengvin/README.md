# Heavy Weight for PengVIn

Heavy Weight as a native PengVIn mod for Linux. It gives Jason and Lucia the same 14 stages as the Windows addon. PengVIn's
own Kerosene does not load addons, so this mod runs by itself: it does not need Kerosene.

Untested in the game so far. If something is off, send the log (see Problems).

## You need

- PengVIn with mod ABI 1.4 or newer, running game build 1.0.2.1.
- An x86-64 Linux with glibc 2.38 or newer (Ubuntu 24.04, Fedora 39, Arch and newer).

## Install

1. Close the game. Back up your saves.
2. Copy the `heavy-weight` folder (with `mod.toml`, `libheavy_weight.so` and `settings/` in it) into your PengVIn mods
   folder. That is the folder chosen in Launcher > Mods, or `title.mods`.
3. In Launcher > Mods, switch Heavy Weight on. New mods start switched off. The change takes effect at the next launch.
4. In the game, open Pause > Settings > PengVIn > Mods > Heavy Weight.

The Windows menu pages are flattened into this one list:

- Rows from the Tools, Clothes and Body Shapes pages start with "Tools:", "Clothes:" and "Body Shapes:".
- Jason's and Lucia's sliders are both listed.
- **Show Status** shows the status lines from the top of the Windows menu, as a message on screen and in the log.
- **Edit Body at Max** lets you shape the body at the top stage while you move the sliders. It switches itself off when
  the game is restarted.

## What's different from Windows

- **Faces:** faces keep the game's own shape. The face code depends on Windows-only parts.
- **Saves:** stages follow your saves by watching PengVIn's save folder,
  `~/.local/share/PengVIn/<title>/saves`, including profiles. If you keep your saves somewhere else, start the game with
  `HEAVY_WEIGHT_SAVES=/path/to/that/saves/folder`.
- **Files:** settings, presets and bodies are in the mods folder's `.pengvin/data/heavy-weight/`. They are copied from
  `settings/` on first load, and `defaults/` is copied fresh at every launch.

## Problems

Send `.pengvin/logs/heavy-weight.log`, which is in the mods folder. Also say your PengVIn version.

## Build

On Linux you need g++ (GCC 9 or newer). Clone Kerosene beside this folder for its headers, then run `build.sh`:

```
git clone https://github.com/ACDevkit/Kerosene ../Kerosene
./build.sh
```

The package folder is written to `build/pengvin/heavy-weight/`.
