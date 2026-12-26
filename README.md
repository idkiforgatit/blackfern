# BLACKFERN

A solo night mission seen through a body camera. Unreal Engine 5.9, C++.

## Download

**[Download Blackfern.exe](https://github.com/idkiforgatit/blackfern/raw/refs/heads/main/Blackfern.exe)** (under 1 MB, Windows)

It downloads the rest of the game by itself (393 MB) the first time you run it. To get everything in one go instead, choose
**Code > Download ZIP** at the top of this page, extract the whole ZIP, and run `Blackfern.exe` from the extracted folder.

1. Install Unreal Engine 5.9 from the Epic Games Launcher, and Visual Studio 2022 (17.14 or newer) or 2026 with
   **Game development with C++** ticked.
2. Run `Blackfern.exe`. If the browser says the file is not commonly downloaded, choose **Keep**. If Windows warns about
   an unknown publisher, choose **More info > Run anyway**: the file is not signed.
3. Leave it running. The first run downloads the game files, compiles the code and builds the map in Unreal, which takes a
   long time. Then the game opens at the main menu. Later runs are much faster.

If a step fails, press **Copy errors** in the launcher: it copies what Unreal reported.

## The game

You are Camera four, a search and rescue volunteer. Fourteen people went into Blackfern forest and did not come out.
Find their three body cameras, get the relay under the mast running, boot the terminal in the ranger station to call
the recovery car, then drive it out along the forest road with the Mired King behind you. Smash through the barrier at
the edge of the trees and keep going: the sun comes up over the moor, and he will not follow you into the light.

This is an original game. No footage, art, sound, name or code from any other game was used.

## Not tested yet: please read

This project was made on a cloud machine without Unreal Engine or a graphics card.

- The C++ was compiled with Unreal 5.9 for the first time by its first player. The compiler stopped at one name clash, which
  is fixed now. A complete build has **not been confirmed yet**, so expect that something may still need fixing.
- The build script has only run against a mock of Unreal's Python module. The materials have never been seen in Unreal.
- The game has **never been played**. Balance, driving feel, lighting and performance all need tuning.
- What was tested: the engine-free game logic and car model (`Tests/`), the map data (every place can be reached; the
  driverless car follows the road to the station, and on to the end of the moor road), and the syntax of all 43 shader
  snippets.
- The preview video is **not Unreal footage**. It was drawn by a small separate renderer from this project's models, map,
  animations and sounds, with a script playing by the same rules. Unreal will light the game differently.
- The models were checked in preview renders. Nobody has listened to the sounds.

## Set up

You need Windows, Unreal Engine 5.9, the Visual Studio version its release notes ask for (with "Game development with
C++"), about 30 GB of free space, and a strong DirectX 12 graphics card. How fast it runs has not been measured.

### The easy way: Blackfern.exe

Run `Blackfern.exe`. It holds the whole project and does everything in order: unpacks it to
`%LOCALAPPDATA%\Blackfern` (or `C:\Blackfern` if that path has a space in it), finds Unreal Engine 5.9, compiles the code, lets Unreal import the content and build the map
once, and opens the game at the main menu. It needs Unreal and Visual Studio to be installed: it is not a finished,
standalone game. The first run takes a long time. Later runs go almost straight to the menu.

- Windows may warn that the publisher is unknown, because the file is not signed: **More info > Run anyway**.
- If a step fails, the window says which one, and **Copy errors** copies what Unreal reported.
- The logs are in `Saved/LauncherLogs` and `Saved/Logs` in the unpacked folder.
- Running a newer `Blackfern.exe` updates the project files. Small files that you changed are copied to
  `Saved/LauncherBackup` first. The same version never overwrites your edits.
- The launcher was tested only with a stand-in for Unreal, not with the real engine.

### By hand

The models, textures and sounds are packed in `data`, and `Blackfern.exe` unpacks them: run it once, and the whole project is
in `%LOCALAPPDATA%\Blackfern`. Then:

1. Right-click `Blackfern.uproject` and choose **Generate Visual Studio project files**.
2. Open `Blackfern.sln` and build **Development Editor / Win64**.
3. Open `Blackfern.uproject`. The first time, it imports everything and builds the map.
   To run it again, use **Tools > Build Blackfern**.
4. Read `Saved/BlackfernBuildReport.txt`. Every step that did not work is listed there as PROBLEM.
5. Open `Content/Blackfern/Maps/L_Blackfern` and press Play.

## Controls

| On foot | Key |
|---|---|
| Move, look | WASD, mouse |
| Sprint, crouch | Shift, Ctrl |
| Fire, aim | Left mouse, right mouse |

| In the car | Key |
|---|---|
| Throttle, brake and reverse | W, S or the triggers |
| Steer | A, D or the left stick |
| Handbrake | Space |
| Look around | Mouse |

The other keys are listed on the controls page of the main menu.

If the picture makes you feel sick, lower **Camera movement** and **Lens and compression** in the options.

## The body camera look

Two post-process materials run one after the other, in the order a real camera works. Both are written in
`Content/Python/build_blackfern.py` and driven every frame by `ABFCharacter::UpdateLens`.

- **M_BodycamLens** is the lens and sensor: wide barrel bend, soft corners, colour fringes, drops and scuffs that catch
  the light, shadow lift with halos, grain, whites that clip, and drifting white balance. The sensor is read row by row,
  so fast turns lean the picture and a muzzle flash can light only part of the frame.
- **M_BodycamCodec** is the video encoder: blocky shadows, smeared fine detail and weak colour detail. It gets worse
  while you move, recovers at each key frame, and tears for a moment when you are hit.

The game camera is wider than the picture you see, because the lens bends it inwards. If you change the bend (0.42) in
the shader, change it in `BFAssets::LensFov` too. To rebuild the materials after an edit, run **Tools > Build Blackfern**.

## How the fear is built

`BFCore::FDirector` runs the pacing in tides: a long uneasy build, a short peak, then real quiet with no new enemies.

- Waiting and not knowing frighten more than the attack itself, so false alarms (steps behind you, a branch, a torch
  that flickers) only happen in the build phase and never at a regular interval.
- Quiet after a peak is part of the design. Constant pressure wears off.

Sources: [BPS Research Digest](https://www.bps.org.uk/research-digest/how-do-horror-video-games-work-and-why-do-people-play-them),
[A Climate of Fear](https://vbn.aau.dk/ws/files/61576216/climateOfFear_MG.pdf),
[Press Start](https://press-start.gla.ac.uk/press-start/article/download/340/180/2120). The exact timings are guesses to
be tuned by playing.

## Run the tests

They need only a C++20 compiler, not Unreal:

```bash
g++ -std=c++20 -ISource/Blackfern Tests/core_tests.cpp -o core_tests && ./core_tests
```

```bash
g++ -std=c++20 -ISource/Blackfern Tests/car_tests.cpp -o car_tests && ./car_tests
```

## Credits

- Forest scans and ground materials: Poly Haven and ambientCG (CC0).
- Human base meshes: MakeHuman (CC0).
- Motion capture: this project uses data from mocap.cs.cmu.edu, created with funding from NSF EIA-0196217.
- Sound recordings: CC0 packs. Authors and links are in `ImportAssets/sound_credits.txt`.
- Everything else was modelled, painted or generated for this game. The sources are in `SourceArt/tools`.
