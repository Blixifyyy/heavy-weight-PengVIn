# Heavy Weight

Heavy Weight makes the range of bodies in the game wider, for Lucia and Jason. The game has 4 body fat levels; here
there are 18, ten above the game's heaviest and four below its thinnest. The game stops at strength level 4, or 5 for
Lucia; here Jason goes up to 10 and Lucia to 11. You get there by playing: eat, train and sleep.

This is the native PengVIn build. It runs on its own and doesn't need Kerosene.

## What it does

- The body, face and clothes follow the level. That covers the character you play, the companion, the wardrobe and the
  pause menu.
- Body editors for the heaviest body, the thinnest body and the muscles, each with presets.
- Muscle levels 1-11 (below), with the skin detail of the game's strongest bodies.
- Heavier weights in the gym, one for each muscle level, and a belly that grows with every bite for a while.
- Belly physics, arms that rest against the hips instead of going through them, and fit settings for each garment.
- Muscle shows on top of the fat, as the game has it for your level.
- The Fitness app and the pause menu show the level, and the pause menu shows a weight to match.
- Stages are kept for each save.

## The menu

Press **=** (the equals key) in the game, or **RB + D-pad Right** on a controller. You can change both under Pause > Settings >
PengVIn > Mods, in Heavy Weight's section.

The menu opens at the left edge of the screen and the game keeps running behind it, so you see the body change as you
move a slider. The top always shows who is shaped, their fat level on a meter from Min to Max, their weight and the other
character's level. While a Heaviest Body page is open it shows the body at Max, so the Weight slider moves the number live.

| Keyboard | Controller | Does |
| --- | --- | --- |
| Up / Down | D-pad Up / Down | Choose a row |
| Left / Right | D-pad Left / Right | Change it (hold to keep going) |
| Shift + Left / Right | LB + D-pad Left / Right | Change it in bigger steps |
| Enter | A | Open a page, press a button, flip a switch |
| Backspace or Esc | B | Back (closes the menu on the first page) |
| Page Up / Page Down | | Jump a screen of rows |

The sticks and the other buttons still reach the game, so you can walk and turn the camera while the menu is open.

- **Change Level:** gain or lose a fat or muscle level now, or just try one on without saving anything.
- **Shape the Body:** the editors for the heaviest body, the thinnest body, the biggest muscles and the full belly. While one
  of their pages is open, the character you play shows that body. Your changes are saved when you leave the page.
- **Fit the Clothes:** fix what pokes through or puffs out on the clothes you have on, remembered for each garment.
- **Options:** switch the mod or parts of it on and off. **Menu Style** picks how the menu looks (PengVIn, Heavy Weight,
  Classic, Compact, Glass or Bold) and **Menu Side** puts it on the left or right.
- **Details and Testing:** what the mod knows now, the game's own levels, and **Write Status to Log** for a bug report.

The switches in Options are also under Pause > Settings > PengVIn > Mods > Heavy Weight, with the menu's keys. Everything else is
in the menu in the game only, where you can see what it does.

## Install

1. Close the game and back up your saves.
2. Copy the `heavy-weight` folder into your PengVIn mods folder, the one chosen on the Launcher's Mods page.
3. Switch Heavy Weight on there. It takes effect the next time you start the game.

You need PengVIn with mod ABI 1.4 or newer and game build 1.0.2.1.

## Good to know

- **Saves:** levels are kept in the save itself, so they follow it to another playthrough or page. That needs PengVIn
  0.3.1 or newer; on older versions the mod watches PengVIn's save folder, `~/.local/share/PengVIn/saves/<title>/saves`, profiles
  included. If your saves are somewhere else there, start the game with `HEAVY_WEIGHT_SAVES=/path/to/saves`.
- **Your files:** settings, presets and bodies are in the mods folder's `.pengvin/data/heavy-weight/`.
- **Faces:** the changed face is sent to the GPU through the game's own writeback, which PengVIn watches. If faces
  keep their normal shape, the log says why.
- **The key does nothing:** pick another key for Open Heavy Weight Menu under Pause > Settings > PengVIn > Mods. The
  log says when the key reaches the mod ("keys: the menu's key = reached the mod"). The key also skips to the next radio
  track in PengVIn's keyboard controls; while it opens the menu, it doesn't do that.
- **Problems:** send `.pengvin/logs/heavy-weight.log` from the mods folder, and say which PengVIn version you use.

## Build

You need g++ (GCC 9 or newer). Clone Kerosene beside this folder for its headers, then run `build.sh`:

```
git clone https://github.com/ACDevkit/Kerosene ../Kerosene
./build.sh
```

The package folder is written to `build/pengvin/heavy-weight/`.
