# Heavy Weight for PengVIn

<p align="center">
  <img src="screenshots/lucia-on-the-couch.jpg" width="100%" alt="Lucia on the couch">
</p>
<p align="center">
  <img src="screenshots/jason.jpg" width="48.8%" alt="Jason in an open shirt">
  <img src="screenshots/lucia-at-the-store.jpg" width="50.2%" alt="Lucia eating a snack at the store">
</p>

The game has four body fat levels. Heavy Weight adds ten more on top of them for Lucia and Jason: Chubby 1-4, High 1-5
and Max. Eat too much and sleep, and they keep gaining. Train and eat less, and they lose it again, one stage a night.

This is a native mod for [PengVIn](https://app.radicle.at/nodes/seed.radicle.at/rad:z2K8fticzSEZb5PF9YDFk2GHY3V3b),
with its own menu in the game. It runs on its own: no Kerosene or other loader needed.

## What it does

- The body, face and clothes follow the stage. That covers the character you play, the companion, the wardrobe and the
  pause menu.
- A body editor with ready-made bodies: Apple, Hourglass and Pear for Lucia, and one for Jason.
- Belly physics, arms that rest against the hips instead of going through them, and fit settings for each garment.
- Muscle shows on top of the fat, as the game has it for your level.
- The Fitness app and the pause menu show the stage's name, and the pause menu shows a weight to match.
- Stages are kept for each save.

## Install

1. Download the zip from the latest [release](https://github.com/Blixifyyy/heavy-weight-PengVIn/releases/latest),
   or a build from the [builds](builds) folder.
2. Close the game and back up your saves.
3. Unzip it and copy the `heavy-weight` folder into your PengVIn mods folder, the one chosen on the Launcher's Mods page.
4. Switch Heavy Weight on there. It takes effect the next time you start the game.

You need PengVIn with mod ABI 1.4 or newer, running game build 1.0.2.1.

Don't use another body shape editor on Jason and Lucia at the same time: both want to shape the same body.

## The menu

Press **=** (the equals key) in the game, or **RB + D-pad Right** on a controller. Both can be changed under Pause > Settings > PengVIn >
Mods, in Heavy Weight's section.

The menu opens at the side of the screen and the game keeps running behind it, so you see the body change as you move a
slider. The top shows who is shaped, their stage on a meter from Low to Max, their weight and the other character's
stage.

| Keyboard | Controller | Does |
| --- | --- | --- |
| Up / Down | D-pad Up / Down | Choose a row |
| Left / Right | D-pad Left / Right | Change it (hold to keep going) |
| Shift + Left / Right | LB + D-pad Left / Right | Change it in bigger steps |
| Enter | A | Open a page, press a button, flip a switch |
| Backspace or Esc | B | Back (closes the menu on the first page) |
| Page Up / Page Down | | Jump a screen of rows |

The sticks and the other buttons still reach the game, so you can walk and turn the camera while the menu is open.

- **First page:** switch the mod, the stage names, Clothes Fit, Belly Physics and Arms Avoid Hips on or off.
- **Body Shapes:** shapes the body at Max (below).
- **Clothes Now Worn:** a size for each garment you have on, remembered for that garment.
- **Tools:** gain or lose a stage by hand, preview any stage, and reload the settings files. **Menu Style** picks how the
  menu looks (Heavy Weight, Classic, Compact, Glass or Bold) and **Menu Side** puts it on the left or right.

The same settings are also in PengVIn's own menu, under Pause > Settings > PengVIn > Mods > Heavy Weight.

## Body Shapes

Body Shapes sets the body at Max for the character you play: chest, belly, hips, butt, legs, arms, back, neck and face,
how the arms hang, how the belly swings, and the weight the pause menu shows. The stages below grow evenly towards it.

- While one of its pages is open, the character has that body, whatever their stage, so you see every change at once.
  The weight at the top of the menu follows the Weight slider. Leaving the page saves it.
- **Load a Default** starts from a ready-made body. **Undo Changes** takes back everything since you opened the page.

## Make it yours

The files in your mods folder's `.pengvin/data/heavy-weight/` can be edited while the game runs; then use Tools > Reload
Settings Files.
- `presets`: your own bodies at Max, written by Body Shapes. Delete one to go back to the ready-made body.
- `defaults`: the ready-made bodies. Lucia starts as `lucia_apple.ini`, Jason as `jason_default.ini`. A file of your own
  here, such as `lucia_very_round.ini`, shows up under Load a Default as "Very Round". The values: `body.*` percent,
  `face.*` percent, `fit.arms_out` degrees, `fit.arm_gap` and `fit.arm_gap_no_muscle` cm, `fit.shoulder_w` cm,
  `physics.belly*` percent, `stats.weight` pounds.
- `garments.ini`: clothes sizes, made on the Clothes Now Worn page.

## Remove

Switch Heavy Weight off on PengVIn's Launcher > Mods page, or delete its `heavy-weight` folder from your mods folder.
The game's own level is never set above what it was, so your saves go on working without the mod.

## Problems

- **Saves:** stages follow your saves by watching PengVIn's save folder, `~/.local/share/PengVIn/<title>/saves`,
  profiles included. If your saves are somewhere else, start the game with `HEAVY_WEIGHT_SAVES=/path/to/saves`.
- **The menu key does nothing:** pick another key for Open Heavy Weight Menu in PengVIn's Mods settings. If you rebound it
  before, that choice stays in place of =. The log says when the key reaches the mod ("keys: the menu's key = reached
  the mod"). The = key is also PengVIn's next radio track; while it opens the menu, it doesn't skip tracks.
- **Arms go through the hips:** Arms Avoid Hips works from Chubby 1 on, with Clothes Fit on, and needs an arm gap in the
  body at Max (Body Shapes > Pose, Physics, Weight; -11 means never pushed).
- **Anything else:** send `.pengvin/logs/heavy-weight.log` from your mods folder, and say which PengVIn version you use.

## How it works

Nothing in the game's files is changed. The mod works in memory, through hooks that PengVIn places for it.

### More stages than the game has

The game knows four fat levels: Low, Medium, High and Max. Once a night its fitness script works out whether a character
gains or loses one. The mod listens in on that:

- Below High nothing changes: the game moves its own levels.
- At **High**, a night that would go to Max is put back to High, and one of the mod's stages is added instead. So the game
  stays at High while the stages go on above it: Chubby 1-4, High 1-5, Max.
- A night of losing takes the mod's stages off first, one at a time. When none are left, the game's own loss happens.

The body itself is a set of named controls (belly fat, hip width, calf muscle..), each a number. Whenever the game writes
its own body, the mod puts the stage's numbers in their place. The game's own Max is the start and the body from Body
Shapes (or the ready-made one) is the end; the stages between are blended evenly. Fat and shape are replaced, muscle is
added to what the game has for your muscle level. The wardrobe's and the pause menu's copies of a character are found
and shaped the same way.

### The face

The body controls don't reach the face, so it has shapes of its own. A face in the game is a list of small offsets on a
shared head mesh. Three soft shapes were modelled on Lucia's and Jason's heads, for each level of detail: fuller
**cheeks**, **jowls** along the jaw, and a **double chin** that also hangs a little. They keep away from the mouth, so
speech still looks right. A stage adds so much percent of each to the offsets in memory, and the changed face is sent to
the GPU through the game's own memory writeback, which PengVIn watches. `faces.bin` holds only those three shapes; the
original faces are read from your own game.

### Belly physics

The game has springs for breasts and butt, none for the belly. The mod adds two per character, for the upper and the
lower belly: a weight on a damped spring that follows the place the animation gives the belly, so it lags behind,
overshoots and settles. The belly's skin bones take a share of that swing each, and the front of the clothes takes the
same, fading out towards the chest, sides and thighs. It grows with the stage, and the swing is limited softly to 6 cm.

### Arms and hips

The mod knows where the skin of the hips, butt and thighs is: 72 points on each side, in rings from just above the hip to
mid-thigh, each carried by the same bones as the skin. So they follow both the body's shape and its movement. In every
frame, and for each arm by itself, it works out the angle at which the forearm and hand would just touch that surface. If
the arm hangs closer than that, it is turned out to there; a hip that swings away lets it come back. `fit.arm_gap` leaves
more room, or less. The angle is evened out over about a tenth of a second, so it looks like a soft push. The more the
elbow is bent, or the arm reaches forward or back, the less it does: a hand on the hip stays there. `fit.arms_out` sets a
least angle besides.

## Build

You need g++ (GCC 9 or newer). The build needs Kerosene's sources beside this folder for their headers:

```
git clone https://github.com/ACDevkit/Kerosene ../Kerosene
./build.sh
```

The mod's folder is written to `build/pengvin/heavy-weight/`. More on the PengVIn side, such as the Mods page text, is in
[pengvin/README.md](pengvin/README.md).

## Credits

Built on the work of **KLVS and Z-ROX** (the body controls) and of **Modmee** (the Modmee Character Editor), by way of
Kerosene's Body Shape, and on that of the Kerosene contributors, NaVAWU, letilav0 and 0x000NULL. The full list is in
[CREDITS.txt](CREDITS.txt).

## License

GPL-3.0-or-later, see [LICENSE](LICENSE), as the work the body shaping goes back to. Reused code keeps its own licences:
[LICENCES.txt](LICENCES.txt).

A fan project, not affiliated with Rockstar Games or Take-Two. No game files are included.
