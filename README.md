# KESTREL // System

A single-player, fictional drone system game built with Unreal Engine 5.8 and C++.
You stand at a launch point with a handheld controller. Somewhere on a freshly generated 3D map, among
guards and hostages in ruined settlements, is one person whose face you have been given. Find them with
the system's camera and strike without harming a hostage.

![The controller: live GPS view, camera feed and the target's face](docs/images/controller.jpg)

![The full-screen drone camera](docs/images/camera.jpg)

| On foot at the launch point | Identifying by eye |
| --- | --- |
| ![The operator beside the system on its launch rail](docs/images/operator.jpg) | ![A close zoom on one person, the target's face in the corner](docs/images/face.jpg) |

Everything in the game is invented: the units, factions, places and coordinates. It models no
real weapon, sensor or doctrine.

## Gameplay

1. **Brief.** The start menu offers **Play** or **Simulation**. A random map is generated and you are shown the **target's face**: a mix of hat, hat
   colour, facial hair, eyewear and skin tone. At least three other guards differ from it by one feature.
2. **Walk.** You control a person on the ground. Press **C** to take out the controller.
3. **Launch.** The controller's GPS screen is a live bird's-eye camera over the real 3D world. Drag to
   pan, scroll to zoom, and **tap the ground**: the system launches, flies there and circles.
   Tap somewhere else to move it.
4. **Fly.** The system cruises at about 112 km/h, dives at about 185 km/h and stays up for 20 minutes.
   Set its height with **Up** and **Down**: 40 to 500 m above the ground at the orbit point, 200 m to start.
5. **Detect.** Whatever is inside the system camera's picture is listed. Guards and hostages are all
   listed as **HUMANOID**. Tanks, jammer trucks, microwave trucks and parked civilian cars are all listed
   as **VEHICLE**. Anyone with a floor overhead is only seen with **thermal**.
6. **Identify by eye.** Select a contact to lock the camera on it, press **Z** until the picture reads
   **CLOSE**, and compare the face you see with the target's. The game never tells you who is who. Hats
   hide faces from straight above, so a low, shallow angle helps. Thermal sees through floors but shows no
   colour. Press **V** to switch between the map, the **full drone camera** and the **target** screen.
7. **Survive.** Armed units notice the system only when it passes close, inside their cone of sight
   (45 degrees either side of the way they face) and in open sky. Above 160 m you are out of everyone's
   reach. Three hits bring it down; a **microwave truck** burns it out with one.

| Armed unit | Notices the system within |
| --- | --- |
| Guard | 120 m |
| Jammer truck (also breaks up your picture within 200 m) | 120 m |
| Tank | 140 m |
| Microwave truck (the flat panel on its back) | 160 m |

Distances are straight lines from the unit to the system, so height counts.

8. **Strike.** Select anyone or any vehicle, press **Q**, check who has been seen inside the blast and
   confirm. The system dives, kills people and disables vehicles within 12 m on every floor, and brings
   down masonry.
9. **Debrief.** The mission ends once the target is down, with a score, a grade and who everyone was.
   A win returns to the start menu on a new map after 10 seconds.

There is one kind of aircraft, about 1.3 m long with a 1.7 m wingspan, and you have 10 of them. A strike
spends one, enemy fire or a flat battery loses it, and the next launches from base toward the same orbit
area.

A contact must be within 700 m of the system to strike it. You succeed when the target is down and no
hostage has been harmed. **Killing a hostage fails the mission at once.** Hostages kneel and wear orange,
which you can see in the camera picture.

## Losses

Each map allows five losses. A loss is a system destroyed (enemy fire or a flat battery), a strike on
the wrong person or on a hostage, spending the last system without getting the target, or an abort.
Striking a vehicle costs a system and is not counted. A retry keeps the count. The fifth loss
generates a new map and target.

## Simulation mode

Choose **Simulation** on the start menu and watch an AI play. It walks, opens the controller, flies to
the towns, switches to the full drone camera and looks at people one at a time up close. It does not
recognise faces: it is allowed to know which person is the target and passes over everyone else. It holds
its strike while a hostage is in or near the blast, retries after a failure and returns to the start menu
after a win. Press **X** or **Stop** to leave.

Simulation can also be streamed to a web page for an audience: see [Stream](Stream/README.md).

## Controls

| Input | Action |
| --- | --- |
| WASD, mouse, Shift | Walk, look, run |
| C | Take out or put away the controller |
| Tap (left click) on the map | Send the system there, or select a listed contact |
| Shift + tap | Add a waypoint |
| Drag / wheel on the map | Pan / zoom |
| F / G | Centre the map on the system / the selected contact |
| 1 2 3, `[` `]` | Orbit pattern (circle, figure-eight, racetrack), radius |
| Tab | Next contact |
| V | Map / drone camera / target screen |
| Z / I | Camera zoom (wide, medium, narrow, close) / thermal |
| Up / Down | Climb / lower the system |
| Q | Strike |
| Enter / Backspace | Confirm / cancel or deselect |
| B | Abort the mission |
| T / P | Time compression x1, x2, x4 / pause |
| H | Help |
| X | Leave simulation mode |

## Installation

Requirements (all free):

- Windows 10 or 11, 64-bit, with a DirectX 12 GPU
- [Unreal Engine 5.8](https://www.unrealengine.com/download)
- Visual Studio 2022 17.14 with the **Game development with C++** workload and a Windows 10/11 SDK
  (10.0.22621 recommended)

```bash
git clone <repository-url> UAVTrainer
```

Then double-click `UAVTrainer.uproject`, accept the prompt to build the module, and press
**Play**. For the full-screen game choose *Play > Standalone Game*.

To build from Git Bash instead: `Tools/build.sh` (set `UE_ROOT` if the engine is installed elsewhere).

To package a standalone build:

```bat
"C:\Program Files\Epic Games\UE_5.8\Engine\Build\BatchFiles\RunUAT.bat" BuildCookRun ^
  -project="%CD%\UAVTrainer.uproject" -platform=Win64 -clientconfig=Shipping ^
  -build -cook -stage -pak -archive -archivedirectory="%CD%\Packaged"
```

There are no paid services, accounts or third-party plugins.

## Development

- [Architecture](docs/ARCHITECTURE.md)
- [Assets and licences](docs/ASSETS.md)

Unit tests:

```bat
"C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "%CD%\UAVTrainer.uproject" ^
  -ExecCmds="Automation RunTests UAVTrainer; Quit" -testexit="Automation Test Queue Empty" -unattended -nullrhi
```

End-to-end check: `Tools/smoke_test.sh 7` has the AI play map seed 7 off screen, through real key presses
and mouse clicks, and writes screenshots to `Saved/Demo`. Start the game with `-MapSeed=7` to fly that map,
or with `-UAVSim` to go straight into simulation mode.

## Licence

Code and original assets: [MIT](LICENSE) (audio is additionally CC0). Unreal Engine is licensed
separately by Epic Games under its EULA.
