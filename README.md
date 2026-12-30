# Dodonpachi Resurrection HD for PlayStation Vita

<img width="2975" height="2844" alt="Github 1" src="https://github.com/user-attachments/assets/a668e73e-af05-4c47-8ae8-f72b85899edf" />

An unofficial PlayStation Vita port of iOS **Dodonpachi Resurrection HD** (Dodonpachi Daifukkatsu, CAVE, version 1.0.0).

The port runs the original iOS game code on the Vita through a custom loader that recreates the parts of iOS the game needs. You can play in landscape (YOKO) with physical buttons and side wallpapers, or in portrait (TATE) with the touch screen or with buttons. It adds an options menu, separate records for every difficulty, an optional Unlock All, the arcade's slowdown and bullet limit, and support for the soundtracks of the PC games.

> This project contains **no game files** and **no music**. You need your own copy of the iOS game.

## Features

<p align="center">
  <img width="255" alt="shot_009" src="https://github.com/user-attachments/assets/15f6993d-3704-4998-8aad-d5288ce214c8" />
  <img width="255" alt="shot_000" src="https://github.com/user-attachments/assets/ee59176d-a1b6-4f58-93f4-76600abef872" />
  <img width="255" alt="shot_015" src="https://github.com/user-attachments/assets/5983bf0e-20ac-4c9a-bfa7-c56c3ffaaa69" />
</p>

* **Full game:** Arcade Mode with both loops, the hidden route, Taisabachi, and Hibachi; Smartphone Mode with Hibachi as playable ship; Practice mode; the three ships and their styles; the three difficulties (Novice, Normal and Hard).
* **60 FPS.** During gameplay the CPU runs at **444 MHz** and the GPU at 222 MHz, without any overclocking plugin. Menus run at 333 MHz and go up to 444 MHz while they need it.
* **YOKO (Landscape):**

  * Physical controls that move each ship at the arcade game's own speed.
  * The playfield fills the screen height during play.
  * **Side wallpapers that change with the stage and the last bosses**, in three styles, plus seven for the menus.
* **TATE (Portrait):** turn the Vita either way (SELECT + L) and play with the touch screen, or with buttons: the Vita's stick and d-pad turn with the screen, and a Bluetooth controller works held upright. A portrait bezel is shown above and below the game.
* **The ship follows your finger 1:1**, with any screen size of the game's options, as in the iPad version.
* **Options Menu** (press SELECT): assign the six actions to any of × ○ □ △ L R, and change [graphics, wait control, density, music, wallpaper, operator and unlock all](#options-menu).
* **Local Score by difficulty**, showing how far each run got ([see below](#local-score)).
* **Touch screen always works.** The on-screen touch buttons hide while you use the physical ones and come back when you touch the screen.
* **Screenshots:** **L + R + SELECT** saves a PNG to `ux0:data/daifukkatsu/shots/`.
* **LiveArea Manual:** 32 pages in English.

## Controls

<img width="4096" height="2732" alt="IMG_20261230_135308" src="https://github.com/user-attachments/assets/1d5038dd-d5cb-43c4-abf2-ff2735db4657" />

Default buttons. All of them except START and SELECT can be changed in the options menu.

|Button|In play|
|-|-|
|Left stick / D-pad|Move|
|×|Tap: shot. Hold: laser|
|○|Bomb (Power style: change of shot)|
|□|Rapid shot (hold)|
|△|Auto Shot on / off|
|R|Shot Change: shot / laser (with Auto Shot on)|
|L|Hyper|
|START|Pause|
|SELECT|Options Menu (pauses the game first)|
|SELECT + R|Next wallpaper (changes WALLPAPER to MANUAL)|
|SELECT + L|Screen: YOKO → TATE 1 → TATE 2|
|SELECT + △|TATE: turn the Vita's stick and d-pad with the screen, or not (see below)|
|L + R + SELECT|Screenshot|

|Screen|Buttons|
|-|-|
|Menus|Stick or d-pad: move the pointer; × touches where it points. SELECT + R: next menu wallpaper.|
|Local Score|L / R: difficulty. △: density (Arcade Mode).|
|Stage results|×: continue.|
|SKIP|START.|
|Pause|START or ○: resume.|
|Questions|○: No.|
|"Continue?"|START: Yes.|

* **Hyper:** it follows the game's own option. In Manual it comes out with L; in Auto (default option) the game uses it by itself.
* **Smartphone Mode:** when the Hyper keeps the ship still, turn either stick around, as you would with the finger on the iPhone. Rotate (spin) the ship to charge the Hyper Cannon.
* **Type B:** with buttons, its shots slant as in the arcade: by the direction you hold, also against the edge of the screen, and up to 45 degrees. With the finger they slant as on the iPhone.
* **TATE 1:** the Vita is turned right, with the d-pad on top. **TATE 2:** the Vita is turned left. Move the ship by dragging anywhere on the screen, or with buttons:

  * The Vita's own **left stick and d-pad are turned with the screen**. × ○ □ △ are not turned; assign them as you like in the options menu.
  * A **Bluetooth controller** added by a plugin as an extra controller (ds34vita, VitaControl, X1Vita...) is never turned, so it can be held upright.
  * If your plugin merges the controller into the Vita's own buttons and your ship moves sideways when you push up, press **SELECT + △** once (and again to go back). The choice is saved.
* **Auto Shot** turns **ON** when you change to TATE and **OFF** when you go back to YOKO.

## Options Menu

<img width="960" height="544" alt="shot_016" src="https://github.com/user-attachments/assets/28e06c16-fef9-4d88-bb87-0c61fcab1721" />

Press and release SELECT. Up / down: choose a row. ×: assign a button (the action that had it takes the old one). Left / right: change a setting. ○: back. **Default Setting** restores the defaults. The menu does not open during "Continue?".

### GRAPHICS

|Setting|Picture|Needs|
|-|-|-|
|**HD**|The HD version. Default.|Nothing|
|**SD**|The play at 240x320, the resolution of the arcade, with the pictures of the SD version and sharp pixels. Menus and texts stay in HD.|[42 files of the SD version](#sd-graphics-optional)|

It can be changed at any time and takes some seconds.

### WAIT CONTROL

|Setting|Slowdown|
|-|-|
|**OFF**|None: always at full speed, as the HD version. Default.|
|**ON**|The slowdowns of the arcade.|

ON brings back two things that the HD version lacks: the slowdown when there is too much on the screen, calculated with the formula of arcade version 1.5, and the slow motion when a boss or mid-boss is destroyed and in a few other scenes. The sound goes on at its normal speed.

### DENSITY

<img width="960" height="544" alt="shot_006" src="https://github.com/user-attachments/assets/7ac9706c-f339-46ff-8ab1-cd6d2b0a8838" />

|Setting|Bullets at the same time|
|-|-|
|**IPHONE**|Up to 500. Default.|
|**ARCADE**|Up to 1500, as in the arcade.|

With 500, the densest attacks (Hibachi, Taisabachi, the last one of the Stage 3 boss) come out incomplete. ARCADE completes them: it is harder and, with WAIT CONTROL, slows down more.

It is only for Arcade Mode, and is chosen in the menus, not during a run. Each setting has its own records. Smartphone Mode always has its 500 bullets.

### MUSIC

|Setting|Soundtrack|Needs|
|-|-|-|
|**GAME**|The music of the iOS game. Default.|Nothing|
|**ARCADE HQ**|The arcade soundtrack of the PC game|[Your PC copy](#pc-music-optional)|
|**BLACK LABEL**|The Black Label soundtrack|Your PC copy|
|**BL ARRANGE**|The Black Label arranged soundtrack|Your PC copy|
|**REIGNITE**|The soundtrack of *Reignite*|Your PC copy|

Only the soundtracks found on your memory card are offered. They replace the music that the game calls "Arcade": if the game's own Sound option is set to Smartphone, MUSIC is not heard.

### WALLPAPER

<img width="3072" height="2761" alt="IMG_20261230_134942" src="https://github.com/user-attachments/assets/d905b244-0a50-4607-86f3-80656fd4729f" />

|Setting|Side wallpapers|
|-|-|
|**RESURRECTION**|One for each stage and for each of the two last bosses. Default.|
|**REIGNITE 1**, **REIGNITE 2**|The same, with other artwork for the stages|
|**MANUAL**|Always the one you choose with SELECT + R, or none (OFF)|

### OPERATOR

**ENGLISH** or **JAPANESE** voice for the operator, with the texts in English. The change takes effect the next time the game starts.

### UNLOCK ALL

* **ON** opens in the menus every stage of Arcade Practice in both loops and its hidden route, Hibachi as a ship in Smartphone Mode, and the sound options.
* Your save data is **never changed** by this option: turn it **OFF** and your real progress comes back.

## Local Score

<img width="960" height="544" alt="shot_004" src="https://github.com/user-attachments/assets/a36fdc70-86a8-4c46-922d-60c92c8727c2" />

* Records are kept **separately for every difficulty, ship and style**. In Arcade Mode there is also a separate set for each DENSITY. They are saved in `ux0:data/daifukkatsu/Documents/records.dat`.
* **L / R** change the difficulty; the title shows which one you are looking at. In Arcade Mode, **△** changes the density: the dot in the title is **white for IPHONE and red for ARCADE**.
* **Only the first credit counts.** A record keeps the score of your first credit and where that credit ended. CONTINUE says how many continues you used afterwards in the same run.
* A record is stored when you answer "Continue?" or at the ending. Arcade Practice and runs left from the pause menu are not stored.
* The HI-SCORE seen in play is the record for that ship, style, difficulty and density.
* The table starts empty: the port does not read the records of the iOS game's own save.
* To erase all the records at once, close the game and delete `records.dat`. Your progress and options are not affected.

## Second Loop

The conditions are the ones of the iOS game, always **without a continue**:

|Route|Normal and Hard|Novice|
|-|-|-|
|**Omote**|35 bees or more, or 2 bombs at most (auto-bombs count)|35 bees or more|
|**Ura**|All 45 bees|Not available|

## Requirements

* A PlayStation Vita with HENkaku / Ensō. Tested on PCH-2000 and PCH-1000, both on firmware 3.60 with Ensō.
* **kubridge v0.3.1 Hotfix by bythos14** installed (`ur0:tai/kubridge.skprx` listed under `*KERNEL` in `ur0:tai/config.txt`).
* **libshacccg.suprx** extracted to `ur0:data/` (required by vitaGL).
* About **750 MB** free on the memory card, without the optional music and SD graphics.
* Your own copy of **DoDonPachi Resurrection HD 1.0.0 for iOS** (`.ipa`). Other versions do not work. The game executable inside it must be decrypted.

  * Apps downloaded from the App Store are locked to the Apple account that bought them (FairPlay encryption), and that locked code cannot run on the Vita.
  * The port checks this on first launch and tells you if your copy is encrypted or a different version.

## Installation

<p align="center">
<img width="3072" height="3823" alt="IMG_20261230_134739" src="https://github.com/user-attachments/assets/84cdef3b-4d5e-4159-8131-baf9693e6133" />
  </a>
  <br>
  <em>If you can't beat Hibachi, then BEE Hibachi.</em>
</p>

No PC tools are needed: the port prepares the game files by itself on the first launch.

1. **Extract the IPA.** It is a ZIP file: rename it to `.zip` if needed and extract it. Inside, open `Payload/ddprHD.app/`.
2. **Copy the game data.** Copy the whole contents of `ddprHD.app/` to `ux0:data/daifukkatsu/app/` on your Vita (for example with VitaShell over USB or FTP). **Important:** if using FTP with apps like FileZilla go to Transfer → Transfer type → Binary (or Settings → Transfers → File Types → uncheck "Treat files without extension as ASCII file").
3. **Install the VPK.** Install `DodonpachiResurrection_1.0.vpk` with VitaShell.
4. **Launch** Dodonpachi Resurrection from the LiveArea. On the first launch the port converts the game executable and the graphics. This takes **two or three minutes** and only happens once. Do not close the game meanwhile.

The port checks every file of graphics while it converts it. If one was damaged in the copy (it can happen with FTP), it tells you which one: copy it again to `app/` and open the game. Only that file is converted again.

The final layout on your memory card should be:

```
ux0:data/daifukkatsu/
├── app/            (contents of ddprHD.app, copied by you)
├── app_sd/         (optional, SD graphics)
├── music/          (optional, music of the PC games)
├── game.bin        (created on the first launch)
├── cache/          (converted graphics, about 240 MB, created on the first launch)
├── Documents/      (save data and records, created automatically)
├── shots/          (screenshots)
├── options.txt     (created automatically)
└── log.txt         (created automatically, new on every launch)
```

If something goes wrong, the error is shown on screen and saved in `ux0:data/daifukkatsu/log.txt`.

## PC Music (Optional)

The files come from your own copy of the PC games on Steam: **DoDonPachi Resurrection** (it includes Black Label) and **DoDonPachi Resurrection Reignite**.

1. In Steam, right click on the game → *Manage* → *Browse local files*.
2. Open the folder of the soundtrack you want (see the table).
3. Copy its files as they are, without converting or renaming them, to `ux0:data/daifukkatsu/music/`. All the soundtracks go together in that folder.
4. Start the game, press SELECT and choose the soundtrack in **MUSIC**.

|Soundtrack|Game|Folder|Files|Size|
|-|-|-|-|-|
|**ARCADE HQ**|Resurrection|`res/DISKDATA/F`|16|245 MB|
|**BLACK LABEL**|Resurrection|`res_BL/DISKDATA/F`|16|235 MB|
|**BL ARRANGE**|Resurrection|`res_BL/DISKDATA/F`|16|440 MB|
|**REIGNITE**|Reignite|`res/DISKDATA/F`|9|187 MB|

The exact names of the files (some tunes have two versions, `a` and `b`):

```
ARCADE HQ
  m01.bin    m02.bin    m03.bin    m04.bin    m05.bin    m06.bin
  m07a.bin   m07b.bin   m08a.bin   m08b.bin   m09a.bin   m09b.bin
  m10.bin    m11.bin    m12.bin    m13.bin

BLACK LABEL
  mb01.bin   mb02.bin   mb03.bin   mb04.bin   mb05.bin   mb06.bin
  mb07a.bin  mb07b.bin  mb08a.bin  mb08b.bin  mb09a.bin  mb09b.bin
  mb10.bin   mb11.bin   mb12.bin   mb13.bin

BL ARRANGE
  mk01.bin   mk02.bin   mk03.bin   mk04.bin   mk05.bin   mk06.bin
  mk07a.bin  mk07b.bin  mk08a.bin  mk08b.bin  mk09a.bin  mk09b.bin
  mk10.bin   mk11.bin   mk12.bin   mk13.bin

REIGNITE
  ms02.bin   ms03.bin   ms07a.bin  ms07b.bin  ms08a.bin  ms08b.bin
  ms09a.bin  ms09b.bin  ms10.bin
```

* If a file is missing, the game's own music is heard in its place.
* REIGNITE has music for the stages and one tune for the bosses, except the last two. The rest comes from ARCADE HQ if you have it, or from the game.
* Optional with REIGNITE: `m14.bin` and `m14_2.bin` of the same folder (29 MB), for the second half of Stage 5.
* The soundtrack albums sold separately are different files and do not work.

## SD Graphics (Optional)

You need your own decrypted copy of **Dodonpachi Resurrection 1.1.7 for iOS**, the SD version. From its `DoDonPachiR.app/` folder, copy these 42 files (80 MB) to `ux0:data/daifukkatsu/app_sd/`:

```
data0000.bin   data0004.bin   data0007.bin
data0020.bin to data0040.bin
data0044.bin to data0047.bin
data0052.bin to data0054.bin
data0058.bin
data0296.bin to data0303.bin
data0308.bin   data0309.bin
```

The next launch prepares them once (`cache_sd/`, about 85 MB). After that you can delete `app_sd/`. Then choose **SD** in **GRAPHICS**.

## Custom Bezels (Optional)

The bezels are included in the VPK. To use your own artwork, place a PNG with the same name in `ux0:data/daifukkatsu/`; it takes priority over the built-in one.

* `bezel1.png` … `bezel16.png`: free for your own, chosen with SELECT + R in play. 960×544; the game covers x 276–683, leaving 276 px of artwork on each side.
* `bezel_stage1.png` … `bezel_stage5.png`, `bezel_taisabachi.png` and `bezel_hibachi.png`: the ones that change by themselves (RESURRECTION). For the stages of the other styles add `R` (REIGNITE 1) or `R2` (REIGNITE 2), as in `bezel_stage1R.png`. Same size.
* `bezel_menu1.png` … `bezel_menu7.png`: YOKO menus. 960×544, with 299 px of artwork on each side.
* `bezel_vertical.png`: TATE. 544×960 (portrait). Only the top and bottom 72 px are shown.

## How the port works

<p align="center">
  <a href="https://www.youtube.com/watch?v=NOw39xFyBHQ">
    <img width="640" alt="Watch Gameplay Video on YouTube" src="https://github.com/user-attachments/assets/e78d96de-d43e-4404-b33e-72f4e5683513" />
  </a>
  <br>
  <em>Click the image above to watch 60 FPS gameplay on YouTube</em>
</p>

DoDonPachi Resurrection HD for iOS is an ARMv7 program that uses Objective-C, OpenGL ES 1.1, OpenAL and UIKit. The Vita has the same CPU architecture (32-bit ARMv7), so the original machine code runs natively. The port rebuilds the environment around it.

* **Loader.** On the first launch the port converts the iOS executable into a simple image (`game.bin`). This version of the game was built to run at one fixed address, so the port carries a table of the 46,957 addresses that have to be moved. The loader maps the image into executable memory through kubridge and connects its imports to Vita implementations.
* **Objective-C runtime.** A small Objective-C runtime reads the game's own classes, methods and selectors and handles message sending, retain/release and autorelease pools.
* **iOS frameworks.** The parts of Foundation, UIKit, CoreGraphics and QuartzCore that the game uses are reimplemented in C.
* **Graphics.** The game's OpenGL ES 1.1 calls go through **vitaGL**. The sprites are drawn and sorted by native code, and the game's sheets are converted once to formats of the Vita that need less memory.
* **Physical controls.** The port feeds the buttons into the game's own input and moves the ship with the arcade speed.
* **Audio.** Music and sound effects are mixed at 48 kHz in software on their own CPU core, costing well under 1 ms per frame. The PC music is read from the memory card while it plays.
* **Loading.** The next stage is read in the background while you play the current one.
* **Save data.** Saves are written atomically to `ux0:data/daifukkatsu/Documents/`; `save.dat` also keeps a backup copy. The iOS game saved only when it was closed; the port also saves at the end of every run.

## Building

VitaSDK with vitaGL and kubridge:

```
cmake -S . -B build -DTEST_BUILD=OFF
cmake --build build
```

`-DTEST_BUILD=ON` makes a test build, with a detailed log, three cheats in the options menu and separate saves (`Documents_test`).

## Known limitations

* Online features (rankings, news, OpenFeint, Game Center) do not work.
* Loading between stages takes about half a second. Starting a run takes about four seconds, and going back to the menus up to seven.
* WAIT CONTROL uses the arcade's formula on what the iOS version draws, so some moments can differ a little from the arcade.
* Taking a screenshot pauses the game for about two seconds while the PNG is saved.

## Changelog

### 1.0

* First release.

## Credits

* **DoDonPachi Dai-Fukkatsu / DoDonPachi Resurrection** © CAVE Interactive CO., LTD. All rights reserved. This is an unofficial, non-commercial fan project, not affiliated with or endorsed by CAVE.
* The LiveArea manual is based on the Japanese *DoDonPachi Daifukkatsu Official DVD Guide*.
* **VitaSDK** and the Vita homebrew community.
* **vitaGL** by Rinnegatamante.
* **kubridge** by bythos14.
* **stb\_image, stb\_truetype and stb\_image\_write** by Sean Barrett (public domain / MIT).
* **Fonts:** Liberation Sans Bold (SIL Open Font License) and IPAGothic (IPA Font License); license files are included in the VPK.
* **touchHLE**, used as a reference to compare the port's behaviour with the original game.
* Port by nahucirujano.
