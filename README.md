# Heavy Weight

An addon for [Kerosene](https://kerosene.gg): GTA VI, Xbox Series build 1.0.2.1, story mode, offline only.

<p>
  <img src="screenshots/lucia-on-the-couch.jpg" height="300" alt="Lucia on the couch">
  <img src="screenshots/jason.jpg" height="300" alt="Jason in an open shirt">
  <img src="screenshots/lucia-at-the-store.jpg" height="300" alt="Lucia eating a snack at the store">
</p>

The game has four body fat levels. This adds ten more on top for Lucia and Jason: Chubby 1-4, High 1-5 and Max.
Eat too much and sleep, and they go on gaining; train and eat less, and they lose it again, one stage a night.

It does the same for muscle: past the game's top strength level, every full workout ring is one more muscle level, up to
Level 10 for Jason and Level 11 for Lucia.

## What it does

- Body, face and clothes follow the stage, for the one you play, the companion, the wardrobe and the pause menu.
- A body editor in the menu for both fat and muscles, with presets: Apple, Hourglass and Pear for Lucia, Default and
  Beer Belly for Jason; The Juice and Buffed for their muscles.
- Muscle levels 1-11 (see below), with the skin detail of the game's strongest bodies, steroids included.
- Belly physics, arms that rest against the hips instead of going through them, and fit settings for each garment.
- Muscle shows on top of the fat, as the game has it for your level.
- The Fitness app, the workout popup and the pause menu show the stage and the muscle level; the pause menu shows a weight to match.
- Stages are kept per save slot.
- Lucia's training mission ("Making Gainz"): the added fat stages go down scene by scene as the game takes her fat, and her
  muscles grow by three levels through the montage (from Low, as in the game: to Level 5).

## You need

- Kerosene with its ViceHook: https://kerosene.gg. Tested with 0.14.1; 0.10.0 or newer should do.
- Game build 1.0.2.1. Made and tested under Vodka and larp-more-better. Other layers (larp and its other forks, VIctory,
  darner..) are untested; where the layer differs, faces keep the game's own shape.

## Install

1. Close the game. Back up your saves.
2. Download the zip from Releases and copy what is in its "mods" folder into your own "mods" folder, the one that has Kerosene.asi in it.

   ![Copy the Kerosene folder and HeavyWeight.asi from the zip into your mods folder](screenshots/install.png)

3. Start the game, open Kerosene's menu: Addons > Heavy Weight.
   Belly Physics, Arms Avoid Hips, Clothes Fit and the stage names can be switched off there.

Don't use Kerosene's own Wardrobe > Body Shape for Jason and Lucia at the same time: both want to shape the same body.

### Updating

Copy the new zip's `mods` folder over yours. Your own bodies in `presets` stay; `garments.ini` is replaced, so back it up first if you changed it.
From 0.25: Lucia and Jason keep the bodies from the old lucia_fat_max.ini and jason_fat_max.ini as long as those files are there.

## Muscle levels

<p>
  <img src="screenshots/lucia-at-the-gym.jpg" height="300" alt="Lucia at a high muscle level, training at the gym">
  <img src="screenshots/jason-muscles.jpg" height="300" alt="Jason at a high muscle level in the wardrobe">
</p>

The game has four strength levels (five for Lucia once the story gives her the fifth). Here they are Level 1 to 4, and the added ones go on from there:

- At the game's top level a full workout ring gives one level more, and the ring starts again at 0/3. Jason goes to Level 10, Lucia to 11.
- Skipped workouts take the added levels first, one at a time, as the game would take its own.
- The game stays at its Max underneath, so fat can still come and go. Lucia's Level 5 is the game's own steroid-era body,
  and from 5 on her strength and health are the game's top values.
- In Lucia's training mission she gains three levels, a scene at a time as the game raises its own: Medium ends at Level 5, High at 6,
  Max at 7, Level 5 at 8 and so on up to 11. From Low it's the game's own way, to Level 5.
- During the mission and the two weeks after it, the game holds her at its fifth level: levels can still be gained there, not lost.
- Kerosene's Training Levels > Lock Current Strength holds the game's level itself and doesn't go with these: keep it off. The mod
  notices it and leaves the level alone while it is on.
- Each level is a share of the muscles you set in Edit Max Muscles; Replace Fat sets how much of the fat body the muscles take away, its weight
  included, and Weight Added what they add in the pause menu.

## Editing the bodies

Addons > Heavy Weight has two editors for the character you play:

- **Edit Max Fat**: the body at the top fat stage. Chest, belly, hips, butt, legs, arms, back, neck and face, how the arms hang, how the belly
  swings, and the weight the pause menu shows. The stages below grow evenly towards it.
- **Edit Max Muscles**: the muscles at the top level, on top of whatever fat she or he has, plus Replace Fat, Weight Added and Skin Detail
  Texture (which of the game's skin detail maps each level gets, on its own and with fat).

While you are on a page the character has that body, so you see every change at once; going back saves it. Load Preset starts from a
ready-made one (Default Vanilla: nothing added), and Undo Changes takes back everything since you opened the page.

Tools has previews of every fat stage and muscle level, buttons to add or take one (Extra Fat +1/-1, Extra Muscle +1/-1), and the game's own levels,
for testing.

## Remove

Delete HeavyWeight.asi and the folder `mods\Kerosene\addons\heavy-weight`. The game's own level is never set above
what it was, so your saves go on working without the addon.

## Make it yours

The files in `mods\Kerosene\addons\heavy-weight` can be edited while the game runs; then Tools > Reload Settings Files.
- `presets`: your own bodies, written by the editors (`<who>_14.ini` fat, `<who>_muscle.ini` muscles). Delete one to go back to the default.
- `defaults` and `defaults\muscle`: the presets. Lucia starts as lucia_pear.ini and lucia_the_juice.ini, Jason as jason_default.ini and jason_buffed.ini.
  A file of your own here, such as lucia_very_round.ini, shows up under Load Preset as "Very Round".
  body.* percent, face.* percent, fit.arms_out degrees, fit.arm_gap and fit.arm_gap_no_muscle cm, fit.shoulder_w cm, physics.belly* percent, stats.weight pounds,
  mix.less_fat (Replace Fat) percent, skin.* the muscle levels' skin detail.
- garments.ini: clothes, made on the addon's Clothes page.

## How it works

Nothing in the game's files is changed. The addon works in memory, with a handful of hooks, and takes them out again when it unloads.

### More stages than the game has

The game knows four fat levels: Low, Medium, High and Max. Once a night its fitness script works out whether a character gains or loses one.
The addon listens in on that:

- Below High nothing changes: the game moves its own levels.
- At **High**, a night that would go to Max is put back to High, and one of our stages is added instead. So the game stays at High while the stages go on
  above it: Chubby 1-4, High 1-5, Max.
- A night of losing takes our stages off first, one at a time. When none are left, the game's own loss happens.
- A character found at the game's own Max (an old save, another mod) is put to High with one stage added: the same stage.

Muscles work the same way: the fitness script's ring and level are watched, and at the top a full ring becomes one of our levels while the game
stays at its Max. A level the game takes for a skipped workout is given back and one of ours goes instead.

The body itself is a set of named controls (belly fat, hip width, calf muscle..), each a number. Whenever the game writes its own body, the addon puts the
stage's numbers in their place. The game's own Max is the start and the body from Edit Max Fat (or the preset) is the end; the stages between are blended evenly. Fat and shape are replaced, muscle is added to what the game has for your muscle level. The wardrobe's and the pause menu's copies of a
character are found and shaped the same way.

### The face

The body controls don't reach the face, so it has shapes of its own. A face in the game is a list of small offsets on a shared head mesh. Three soft shapes were
modelled on Lucia's and Jason's heads, for each level of detail: fuller **cheeks**, **jowls** along the jaw, and a **double chin** that also hangs a little. They keep
away from the mouth, so speech still looks right. A stage adds so much percent of each to the offsets in memory. `faces.bin` holds only those three shapes;
the original faces are read from your own game and put back when the addon is switched off.

### Belly physics

The game has springs for breasts and butt, none for the belly. The addon adds two per character, for the upper and the lower belly: a weight on a damped spring that
follows the place the animation gives the belly, so it lags behind, overshoots and settles. The belly's skin bones take a share of that swing each, and the front of the
clothes takes the same, fading out towards the chest, sides and thighs. It grows with the stage, and the swing is limited softly to 6 cm.

### Arms and hips

The addon knows where the skin of the hips, butt and thighs is: 72 points on each side, in rings from just above the hip to mid-thigh, each carried by the same bones
as the skin. So they follow both the body's shape and its movement. In every frame, and for each arm by itself, it works out the angle at which the forearm and hand would
just touch that surface. If the arm hangs closer than that, it is turned out to there; a hip that swings away lets it come back. `fit.arm_gap` leaves more room, or less. The angle is evened out over about a tenth of a second, so it looks like a soft push.
The more the elbow is bent, or the arm reaches forward or back, the less it does: a hand on the hip stays there. `fit.arms_out` sets a least angle besides.

## Problems

The addon finds each character's fitness record a few seconds after a save is loaded. If it can't, nights don't add stages and workouts no
muscle levels: the log's "Game Record" lines tell where it was looked for.

Send mods\ViceHook.log and say which layer (emulator) and Kerosene version you use.

## Build

Windows, Visual Studio 2022 with "Desktop development with C++". Clone Kerosene beside this folder, then run `build.bat`:

```
git clone https://github.com/ACDevkit/Kerosene ..\Kerosene
build.bat
```

`settings\` goes into `mods\Kerosene\addons\heavy-weight\`, `build\HeavyWeight.asi` into `mods\`.

## Credits

Built on the work of **KLVS and Z-ROX** (the body controls) and of **Modmee** (the Modmee Character Editor), by way of Kerosene's Body Shape, and on that of
the Kerosene contributors, NaVAWU, letilav0 and 0x000NULL. The full list is in [CREDITS.txt](CREDITS.txt).

## License

GPL-3.0-or-later, see [LICENSE](LICENSE), as the work the body shaping goes back to. Reused code keeps its own licences: [LICENCES.txt](LICENCES.txt).

A fan project, not affiliated with Rockstar Games or Take-Two. No game files are included.
