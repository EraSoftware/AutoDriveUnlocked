# Auto Drive Unlocked

**Version 1.0.0** · Created by **Polaris** · [MIT License](LICENSE)

Auto Drive Unlocked is a mod that lets your vehicle drive itself to a place you mark on the map.

The game already has a basic auto-drive, but it is limited. This mod makes it work from any camera and in land vehicles, boats, helicopters and planes. It also adds a fourth, much faster speed and a way to skip the trip entirely.

The most important thing to understand is this: **the mod does not steer.** The game already contains an AI driver. The mod tells that driver where to go, how fast, and which rules to follow. The driver does the rest.

## Contents

- [What it does](#what-it-does)
- [What you need](#what-you-need)
- [Installing](#installing)
- [How to use it](#how-to-use-it)
- [The four speeds](#the-four-speeds)
- [How it works](#how-it-works)
- [Settings](#settings)
- [Files it creates, and privacy](#files-it-creates-and-privacy)
- [Known limits](#known-limits)
- [Troubleshooting](#troubleshooting)
- [Removing it](#removing-it)
- [For developers](#for-developers)
- [Version history](#version-history)
- [Credits](#credits)
- [License](#license)

## What it does

| Feature | In plain words |
|---|---|
| Auto-drive from any camera | You no longer have to stay in the cinematic camera. |
| Many kinds of vehicle | Land vehicles, boats, helicopters and planes. Trains are not supported. |
| Speeds 1 to 3 | Careful driving that obeys traffic laws. |
| Speed 4 | Racing: as fast as the car can go, ignoring traffic laws. |
| Trip skip | Fades the screen out and puts your vehicle at the destination. |
| Off-road finish | Leaves the road at the end to reach parking lots, yards and fields. |
| Stuck recovery | Tries again, backs up or goes around when the vehicle can't move. |
| Drive recorder | Saves details of your drives to a file on your own computer, for finding bugs. |

## What you need

- Game version **1.0.2.1**. Some features read lists that sit in a fixed place in that version. On another version those features switch themselves off.
- **Larp More Better**, the mod loader.
- **[VISE](https://github.com/letilav0/vise)**, the script extender. It lets mods talk to the game, and comes with `ViceHook.dll` and `vise_core.dll`.

## Installing

**You don't need to build anything.** The finished mod is a single file, `AutoDriveUnlocked.asi`.

1. Download `AutoDriveUnlocked-1.0.0.zip` from the [Releases page](https://github.com/EraSoftware/AutoDriveUnlocked/releases) and unzip it. The green **Code** button only gives you the source code, not the finished mod.
2. Close the game.
3. Open the `bin\plugins` folder of Larp More Better.
4. Delete any older copy of this mod. Two copies must not run together.
5. Drag `AutoDriveUnlocked.asi` into that folder.
6. Check that `ViceHook.dll` and `vise_core.dll` are in the `bin` folder, one level up.
7. Start the game. The message **"Auto Drive Unlocked 1.0.0 is on"** means it is working.

**Recommended:** use the game's own auto-drive in the cinematic camera once, for about a minute at each of its three speeds. The mod watches and learns how fast each speed should be.

If you use Kerosene, turn off its own auto-drive so the two don't compete. If you use villain_fpv, leave its gearbox on AUTO during auto-drive.

## How to use it

1. Get in a vehicle and set a waypoint on the map. For a plane, take off first.
2. When **"Hold: Enable Auto Drive"** appears, hold the button shown.
3. The vehicle starts driving at Speed 2.

| Action | PlayStation | Xbox | Keyboard |
|---|---|---|---|
| Start or stop auto-drive | Hold Circle | Hold B | Hold your duck key |
| Next speed (after 4 comes 1) | R2 | RT | W |
| One speed down | L2 | LT | S |
| Skip the trip while auto-drive is on | Triangle | Y | F |
| Skip the trip at any time | | | Hold `\` |
| Take back control | Steer | Steer | Steer |

The keyboard column assumes the default keys. In the cinematic camera, steering does not take back control; hold the start button instead.

While **"Skip Trip"** is on screen, the skip button does not let you out of the vehicle. Stop auto-drive first if you want to get out.

## The four speeds

### Speeds 1 to 3: careful

The driver stops at red lights, keeps to its own side of the road, stops for people, and waits behind other cars. Until the mod has learned the game's own speeds, it uses these:

| Speed | Share of the road's speed limit | Never asks for less than |
|---|---|---|
| 1 | 70% | 20 km/h |
| 2 | 85% | 30 km/h |
| 3 | 100% | 40 km/h |

### Speed 4: racing

> **Warning:** at Speed 4 the driver ignores traffic laws **and people on foot**. It will not brake for them or steer around them.

In a car, Speed 4 also:

- looks for gaps in traffic up to 600 metres ahead
- uses any lane, including oncoming lanes when nobody is coming
- slows down for bends, blocked roads and the end of the trip
- uses nitrous on clear, straight stretches, if the car has it
- briefly loosens the tires in sharp bends, so that the car drifts

## How it works

This section explains what the mod does behind the scenes. You don't need it to use the mod.

### 1. Starting up

The mod is one file, `AutoDriveUnlocked.asi`, which is a Windows plugin. When the game loads it, it looks for `ViceHook.dll`, the piece that lets plugins call the game's own functions. If it isn't there within a minute, the mod shows a message saying what is missing and does nothing else.

### 2. Giving the driver a job

When you start auto-drive, the mod reads your waypoint and works out what kind of vehicle you are in. It then gives your character one of the game's built-in driving tasks, along with a speed and a set of rules, such as "stop at red lights". It also turns off the game's own auto-drive while it is active, so the two never fight over the car.

### 3. Checking the trip

The mod checks the trip 4 times a second, or 10 times a second at Speed 4 in a car. Each time it asks questions such as: Is the waypoint still there? Are we close? Are we stuck? Should the speed change? It then updates the driver's instructions.

### 4. Learning Speeds 1 to 3

While the game's own auto-drive runs, the mod notes how fast it goes on roads with different speed limits. It saves these numbers and asks for the same speeds later. That is why its Speeds 1 to 3 feel like the game's own.

### 5. Finding gaps in traffic at Speed 4

The game only tells mods about vehicles within roughly 60 metres, which is too short at high speed. So the mod reads the game's own list of all vehicles and measures how fast each one is moving. It then works out whether there is room to pass each car in the way. If there is, it asks for more speed. If there isn't, it asks the driver to slow down smoothly and wait for an opening.

### 6. Slowing for bends

The mod reads the GPS line drawn to your waypoint and measures how sharp each bend ahead is. From that it works out how fast the car can safely enter, and lowers the requested speed in time.

### 7. Choosing its own route

At Speed 4 the GPS line is a guide. Where the road simply continues, the driver gets a point far ahead, up to 2.4 km, and finds its own way there in any lane. For sharp turns it returns to the GPS line. If its own route goes wrong, it follows the GPS line for the rest of the trip.

### 8. Drifting

In a sharp bend, at about 30 to 55 km/h, the mod asks the game to reduce the tires' grip for up to half a second. The back of the car slides out and the AI driver catches it. This only happens when nobody is near and there is room to run wide. If a drift goes badly, there are no more on that trip.

### 9. Getting unstuck

If a car stops making progress, the mod gives the driver the task again, then backs up, then tries to go around. After about 10 seconds it gives up and shows **"Take Over"**. Waiting at a red light or in a queue is allowed for up to 90 seconds at Speeds 1 to 3.

### 10. Skipping the trip

The mod fades out the screen, holds your vehicle still, and has the game load the destination. It then looks for a safe, open spot near your pin and puts the vehicle there. If it can't find one, it puts you back where you started.

Skipping also **moves the game's clock forward**, by about as long as the trip would have taken, up to six hours. It costs no in-game money.

### What it changes and what it doesn't

- It does not steer, press the pedals or push the vehicle while driving.
- It does use nitrous, loosen the tires for drifts and restart a stalled engine.
- It moves the vehicle directly only when you skip a trip.
- It reads some of the game's memory, but never writes to it directly. All changes go through the game's or ViceHook's own functions.
- If the mod is reloaded in the middle of a trip, it undoes anything it left switched on.

## Settings

Settings are optional. Add them to `AutoDriveUnlocked.ini`, next to the `.asi`, under the line `[AutoDriveUnlocked]`:

```ini
[AutoDriveUnlocked]
drift_degrees=0
record_drives=0
```

| Setting | What it does |
|---|---|
| `drift_degrees=20` | How far the back slides out in a drift, from 0 to 30. `0` turns drifting off. |
| `own_way=0` | Speed 4 always follows the GPS line. Try this if it takes odd routes. |
| `racer_setup=0` | Speed 4 without the game's race-driver setup. Try this if it drives worse. |
| `speed1_kmh_car=45` | A fixed speed for Speed 1 in cars. `speed2` and `speed3` work too. For `speed4` this is the least it asks for. |
| `speed1_kmh_boat=45` | The same for boats. Use `_heli` or `_plane` for aircraft. |
| `extend_list=0` | Leaves the game's on-screen list of speeds unchanged. |
| `record_drives=0` | Turns off the drive recorder. |
| `key_skip=0xDC` | The skip key, as a [Windows key code](https://learn.microsoft.com/windows/win32/inputdev/virtual-key-codes). |
| `key_drive=0xBA` | An extra key for starting and stopping auto-drive. |

## Files it creates, and privacy

All of these are saved next to the `.asi`:

| File | What it holds |
|---|---|
| `AutoDriveUnlocked.log` | What the mod did this session |
| `AutoDriveUnlocked.ini` | What it has learned, and your settings |
| `AutoDriveDrives.csv` | Recorded drives: position, speed, pedals, steering and nearby cars, 10 times a second |
| `AutoDriveDrives.old.csv` | Older recordings, moved here once the file passes 20 MB |

**Recording is on by default**, both for auto-drive and for when you drive a car to a waypoint yourself. Everything stays on your computer. The mod contains no code that connects to the internet. It checks only the keys and buttons it needs, and does not record what you type.

## Known limits

- **Single-player only.** The mod does not check whether you are online, so do not use it there. Mods can get accounts banned.
- **New features.** Drifting, Speed 4's own route-finding and the engine check had only been tested in a simulation when these notes were written.
- **Missions.** Trip skip is meant to be blocked during missions, but this depends on a feature that older versions of ViceHook may lack. Avoid skipping during missions.
- **Speed 4 without a GPS line.** The mod can't see bends coming, so it asks for no more than about 130 km/h.
- **Hard-to-reach pins.** If walls or water are in the way, it stops as close as it can.

## Troubleshooting

| Problem | What to try |
|---|---|
| No "is on" message | Check for `AutoDriveUnlocked.log` next to the `.asi`. If it's missing, the mod never loaded, and `bin\vise.log` should say why. |
| A message says ViceHook is missing or too old | Reinstall or update VISE. |
| A message says an older copy is running | Delete the extra copy and restart the game. |
| Holding the duck key does nothing | Set `key_drive` in the settings. |
| Speeds 1 to 3 feel wrong | Use the game's own auto-drive for a minute at each speed, so the mod can learn. |
| Speed 4 takes odd routes | Set `own_way=0`. |

When reporting a problem, include `AutoDriveUnlocked.log` and, if you can, `AutoDriveDrives.csv`.

## Removing it

Close the game, then delete `AutoDriveUnlocked.asi`, `.log` and `.ini`, along with `AutoDriveDrives.csv` and `AutoDriveDrives.old.csv`.

## For developers

You only need this section if you want to read, change or build the code yourself. The full source is at [github.com/EraSoftware/AutoDriveUnlocked](https://github.com/EraSoftware/AutoDriveUnlocked).

The mod is written in C++17.

| File | Purpose |
|---|---|
| `auto_drive_unlocked.cpp` | The main mod: controls, trips, trip skip, prompts and recorder |
| `pace.h` | Learns Speeds 1 to 3 |
| `traffic.h` | Decides whether there is room to pass other cars |
| `gps_line.h` | Geometry of the GPS line and its bends |
| `all_vehicles.h` | Reads the game's list of vehicles |
| `drift.h` | Decides when the tires are loosened |
| `stuck.h` | Decides when a vehicle is stuck |
| `speed_list.h` | Adds the 4 to the on-screen list of speeds |
| `ps_pad.h` | Reads PlayStation controllers |
| `test/` | Automated tests that use a simulated game |
| `tools/compare_drives.py` | Compares recorded drives |

**Build.** You need the ViceHook SDK headers, and either w64devkit on Windows or `g++-mingw-w64-x86-64` on Linux:

```sh
sh build.sh path/to/vicehook/sdk/inc
```

**Test.** On Linux this also needs Wine:

```sh
sh test/run.sh path/to/vicehook/sdk/inc
```

## Version history

**1.0.0** is the first public release. Private versions before it used higher numbers, up to 5.0, so some comments in the code mention those.

## Credits

**Auto Drive Unlocked was created by Polaris.**

It builds on work from these projects, all under the MIT License:

- **[Kerosene](https://github.com/ACDevkit/Kerosene)** by ACDevkit and contributors (akarakalp, D-E-N-U, chendaleiQ): GPS following, lost-route recovery, the list of nearby vehicles and PlayStation controller support.
- **[ViceHook](https://github.com/0x000NULL/vicehook)** by Ethan Aldrich: the SDK, and facts about driving flags and the vehicle list.
- **[VISE](https://github.com/letilav0/vise)** by letilav0: notes on the game's controls, prompts, vehicles and functions.

Their full license texts are in [LICENSES.txt](LICENSES.txt).

## License

Released under the [MIT License](LICENSE). Copyright (c) 2026 Polaris.

This is an unofficial fan-made mod. It is not affiliated with or endorsed by the makers of the game.
