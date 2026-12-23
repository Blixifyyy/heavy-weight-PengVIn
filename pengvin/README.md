# Heavy Weight

The game has four body fat levels. Heavy Weight adds ten more on top of them for Jason and Lucia: Chubby 1-4, High 1-5
and Max. Eat too much and sleep, and they keep gaining. Train and eat less, and they lose it again, one stage a night.
It does the same for muscle: past the game's top strength level, every full workout ring is one more muscle level.

This is the native PengVIn build. It runs on its own and doesn't need Kerosene.

## What it does

- The body, face and clothes follow the stage. That covers the character you play, the companion, the wardrobe and the
  pause menu.
- Body editors for both fat and muscles, with presets: Apple, Hourglass and Pear for Lucia, Default and Beer Belly for
  Jason, and The Juice and Buffed for their muscles.
- Muscle levels 1-11 (below), with the skin detail of the game's strongest bodies.
- Belly physics, arms that rest against the hips instead of going through them, and fit settings for each garment.
- Muscle shows on top of the fat, as the game has it for your level.
- The Fitness app and the pause menu show the stage's name, and the pause menu shows a weight to match.
- Stages are kept for each save.

## The menu

Press **=** (the equals key) in the game, or **RB + D-pad Right** on a controller. You can change both under Pause > Settings >
PengVIn > Mods, in Heavy Weight's section.

The menu opens at the left edge of the screen and the game keeps running behind it, so you see the body change as you
move a slider. The top always shows who is shaped, their stage on a meter from Low to Max, their weight and the other
character's stage. While an Edit Max Fat page is open it shows the body at Max, so the Weight slider moves the number live.

| Keyboard | Controller | Does |
| --- | --- | --- |
| Up / Down | D-pad Up / Down | Choose a row |
| Left / Right | D-pad Left / Right | Change it (hold to keep going) |
| Shift + Left / Right | LB + D-pad Left / Right | Change it in bigger steps |
| Enter | A | Open a page, press a button, flip a switch |
| Backspace or Esc | B | Back (closes the menu on the first page) |
| Page Up / Page Down | | Jump a screen of rows |

The sticks and the other buttons still reach the game, so you can walk and turn the camera while the menu is open.

- **Edit Max Fat** and **Edit Max Muscles:** shape the body at the top fat stage and the muscles at the top level. While
  one of their pages is open, the character you play shows that body. Your changes are saved when you leave the page.
- **Clothes Now Worn:** a size for each garment you have on, remembered for that garment.
- **Tools:** add or take a fat stage or a muscle level by hand, preview any of them, and reload the settings files. **Menu Style** changes
  how this menu looks (PengVIn, Heavy Weight, Classic, Compact, Glass or Bold) and **Menu Side** puts it on the left or right.

The same settings are also under Pause > Settings > PengVIn > Mods > Heavy Weight. There, **Edit Max Fat** and **Edit Max
Muscles** stand in for having an editor's page open, and **Show Status** shows the status lines as a message.

## Install

1. Close the game and back up your saves.
2. Copy the `heavy-weight` folder into your PengVIn mods folder, the one chosen on the Launcher's Mods page.
3. Switch Heavy Weight on there. It takes effect the next time you start the game.

You need PengVIn with mod ABI 1.4 or newer and game build 1.0.2.1.

## Good to know

- **Saves:** stages follow your saves by watching PengVIn's save folder, `~/.local/share/PengVIn/<title>/saves`,
  profiles included. If your saves are somewhere else, start the game with `HEAVY_WEIGHT_SAVES=/path/to/saves`.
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
