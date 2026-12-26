# Auto Drive Unlocked

**Version 2.0.0** · Created by **Polaris** · [MIT License](LICENSE)

Auto Drive Unlocked is a mod that lets your vehicle drive itself to a place you mark on the map.

The game already has a basic auto-drive, but it is limited. This mod makes it work from any camera and in land vehicles, boats, helicopters and planes. It also adds a fourth, much faster speed and a way to skip the trip entirely.

The most important thing to understand is **who is driving**:

- **At Speeds 1 to 3, the game's own AI driver drives.** The mod tells it where to go, how fast, and which rules to follow.
- **At Speed 4 in a car, the mod's own driver drives, and it drives alone.** It works the steering wheel, the gas and the brakes itself. The game's driver is switched off for as long as Speed 4 is on.

## What's new in 2.0

In version 1.0.0, Speed 4 only told the game's own driver to go faster. Since then the mod got a driver of its own, and every version after that was built from recordings of real drives. This is what changed on the way to 2.0:

| | 1.0.0 | 2.0 |
|---|---|---|
| **Who drives at Speed 4 in a car** | The game's AI driver, asked to hurry | The mod's own driver. It works the wheel, the gas and the brakes itself. |
| **What it sees** | Other vehicles, and the bends of the route | The pavement, walls, posts, drops and every vehicle nearby, up to 220 metres ahead, ten times a second |
| **How it decides** | A few fixed rules | It compares up to about a hundred ways to drive the next five seconds and takes the best one |
| **Your car** | All cars were treated alike | It learns how each model turns, grips, brakes and accelerates, also while you drive yourself |
| **Traffic** | Often waited behind others, or squeezed along the shoulder | Changes lanes for a gap early, uses the lane at the edge of the road, and goes through with a lane change once it has begun |
| **Oncoming lanes** | Used when nobody was coming | Used to get past somebody, if there is time to get back before anybody comes |
| **A missed exit or turn** | Left to the game's driver | Drives on along the road it is on until the route is updated |
| **Getting stuck** | A few simple tries, then gave up after about 10 seconds | Backs up, lets others pass first, turns round where it has to, and finds a way around |
| **Nitrous** | Short taps | Held down as long as it helps, and only lit when it is at least half full |
| **Drifting** | In sharp bends | Only if you switch back to the game's driver (`own_driver=0`) |
| **On-screen prompts** | Always there | Disappear after 15 seconds without use |

**Does it help?** In two recorded drives with the same car to the same place, the average speed rose from 67 mph (108 km/h) with 1.0.6 to 74 mph (119 km/h) with 1.0.7. That is one drive each, in different traffic, so take it as a rough comparison.

**New since 1.0.7:** very powerful cars are driven with more care, the mod finds out sooner how well a car grips, it gets out from behind parked cars, and it no longer lets go of the wheel in long, fast bends. See the [version history](#version-history) for details. These last changes have been tested in a simulation, but **not yet in the real game**. If 2.0 gives you trouble, the [previous version](https://github.com/EraSoftware/AutoDriveUnlocked/raw/main/download/AutoDriveUnlocked-1.0.7.zip) is still here.

## Contents

- [What's new in 2.0](#whats-new-in-20)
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
| Speed 4 | Racing: as fast as the car can go, ignoring traffic laws. In cars, the mod has a driver of its own for this. |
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

1. Download [`AutoDriveUnlocked-2.0.0.zip`](https://github.com/EraSoftware/AutoDriveUnlocked/raw/main/download/AutoDriveUnlocked-2.0.0.zip) and unzip it. The green **Code** button also gives you the source code, which you don't need for playing.
2. Close the game.
3. Open the `bin\plugins` folder of Larp More Better.
4. Delete any older copy of this mod. Two copies must not run together.
5. Drag `AutoDriveUnlocked.asi` into that folder.
6. Check that `ViceHook.dll` and `vise_core.dll` are in the `bin` folder, one level up.
7. Start the game. The message **"Auto Drive Unlocked 2.0.0 is on"** means it is working.

**Moving to a new version of Larp More Better?** Copy `AutoDriveUnlocked.ini` along with the `.asi`. It holds everything the mod has learned. Without it, the mod has to test the steering and get to know your cars again.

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

The on-screen prompts disappear when none of their buttons has been used for 15 seconds. Pressing any of them brings the prompts back. The first press of the skip button then only shows the prompts, so you can't skip a trip by accident. The other buttons work right away. You can change the 15 seconds in the settings.

## The four speeds

### Speeds 1 to 3: careful

The driver stops at red lights, keeps to its own side of the road, stops for people, and waits behind other cars. Until the mod has learned the game's own speeds, it uses these:

| Speed | Share of the road's speed limit | Never asks for less than |
|---|---|---|
| 1 | 70% | 20 km/h |
| 2 | 85% | 30 km/h |
| 3 | 100% | 40 km/h |

### Speed 4: racing

> **Warning:** at Speed 4 the driver ignores traffic laws and red lights. In a car it tries to steer around people on foot, but **do not count on that**. In other vehicles it takes no notice of them at all.

In a car, Speed 4 also:

- drives with the mod's own driver, which learns how each model of car handles
- picks gaps in traffic and passes through them
- takes more risks the longer it is stuck behind somebody slow: it then also uses the shoulder and the oncoming lanes, if there is time to get back before anybody comes
- slows down for bends, blocked roads, solid objects in its path and the end of the trip
- uses nitrous on clear, straight stretches, if the car has it and it is at least half full, and holds it down as long as that makes the car faster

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

### 5. The mod's own driver at Speed 4

In a car, Speed 4 has its own driver. It works in four steps, over and over:

1. **Look.** Ten times a second it checks the road up to 220 metres ahead. It measures where the pavement ends and where walls, guardrails, posts, drops and water are. It also reads the position and speed of every vehicle nearby from the game's own list. One look can be wrong, because a vehicle far away looks just like a wall. So it keeps looking again at every obstacle, and forgets it when it is gone. Anything seen more than 100 metres away only counts as "maybe": it keeps the car slow enough to stop in time, but it doesn't close a lane.
2. **Plan.** It imagines up to about a hundred different ways to drive the next five seconds: staying in lane, moving left or right by different amounts, quickly or slowly. For each one it works out how fast the car could go and whether it would hit anything.
3. **Choose.** Each way gets a score. Getting further is good. A lane where the car could speed up is worth more than staying behind somebody. Leaving the road, squeezing past things, driving in oncoming lanes and sudden swerves cost points, and hitting something costs the most. In a car that accelerates harder than most, those risks cost more, because such a car would otherwise gain so much that it took any of them. The best score wins.
4. **Drive.** On every frame it turns the wheel and presses the gas or brakes to follow that plan.

**How it was trained.** The numbers behind the scores were not set by hand alone. The driver practised on thousands of kilometres of made-up roads in a simulator, with traffic, medians, closed lanes and toll booths. Small random changes were kept when they made it faster without hitting more. It is not a neural network, and it does not use the internet.

**How it gets used to your car.** A sports car and a delivery truck handle nothing alike. The mod watches how each car reacts to its wheel and pedals: how sharply it turns, how well it grips, how hard it brakes and how quickly it speeds up. It learns this **from every drive, including when you drive yourself**, and saves it for each model. So the more you drive a car, the better the mod knows it. Crashes, nitrous, jumps and reversing are left out, because they would teach it the wrong thing. In a model nobody has driven yet, it starts with a careful guess from the car's top speed. As long as a car hardly slides in a bend, the mod knows that it could go faster there, and does so step by step. It leaves motorcycles and bicycles to the game's driver.

**When it takes another road.** The GPS line is what it follows, but it doesn't cling to it. If it ends up in an exit lane behind a barrier, or misses a turn, it drives on along the road it is on, at up to about 100 km/h. It finds that road by looking where there is pavement ahead. As soon as the game has a new route from there, it follows that. Only if the road ends, or if the new route leads back the way it came, does it turn round.

**When it gets stuck.** First it checks the few metres right in front of the car. If nothing is there, it drives on slowly, even if it took the road for blocked. Otherwise it backs up with the wheel turned, or straight if there is something right beside it. It goes a little further each time, and then tries another way around. Behind a car with a driver it waits a few seconds, because that one may drive on. Behind an empty one it doesn't. Before it backs up, it lets everyone who comes from behind pass. It does the same to get back from a field or after a spin. If it gets nowhere for 40 seconds, it stops and shows **"Take Over"**.

### 6. The steering test

There are several ways to tell a car's wheel and pedals what to do, and it isn't known beforehand which one the game accepts. So the first time you choose Speed 4, the mod finds out:

1. The game's driver takes the car to a straight, empty piece of road, at 60 km/h at most.
2. The mod switches the game's driver off. It steers a little to the left while giving gas, then a little to the right while braking. The car should move less than a metre to the side. If it turns more sharply than expected, the mod straightens it out at once and tries again with less steering. This takes about 1.5 seconds.
3. It checks two things: whether the controls show what they were told, and **whether the car really did it**. Only then does the mod use that way.
4. If not, it tries the next of six ways. Each one gets two chances.

The result is saved, so this normally happens only once. If no way works, the mod says so and goes back to Speed 3. It never pretends to drive.

### 7. Who has the wheel

Two drivers must not fight over one car. At Speed 4 the game's driver has no task at all, so nothing else moves the controls. He gets the car back at Speeds 1 to 3, and for the last stretch off the road to pins in parking lots or fields.

The mod also keeps checking that the car obeys. If the car does something unexpected, but the controls still show what they were told, the mod keeps driving. The game itself turns the wheels a little less than it is told in fast bends, and the mod allows for that. Only if the controls really stop responding does it test them again. The game's driver has the car during that time, at 60 km/h at most.

You can always take over yourself by steering.

### 8. Speed 4 with the game's driver

This part only applies if you set `own_driver=0`. Then the game's driver drives Speed 4 too, and the mod helps it from the outside. It looks for gaps in traffic up to 600 metres ahead, measures how sharp the bends are, watches for walls and guardrails, and changes the speed it asks for.

The GPS line is only a guide then. Where the road simply continues, the driver gets a point far ahead, up to 2.4 km, and finds its own way there in any lane. For sharp turns it returns to the GPS line. If its own route goes wrong, it follows the GPS line for the rest of the trip.

### 9. Drifting

This also needs `own_driver=0`. In a sharp bend, at about 30 to 55 km/h, the mod asks the game to reduce the tires' grip for up to half a second. The back of the car slides out and the game's driver catches it. This only happens when nobody is near and there is room to run wide. If a drift goes badly, there are no more on that trip.

### 10. Getting unstuck

If a car stops making progress, the mod gives the driver the task again, then backs up, then tries to go around. This is for Speeds 1 to 3; the mod's own driver has its own way (see step 5). After about 10 seconds it gives up and shows **"Take Over"**. Waiting at a red light or in a queue is allowed for up to 90 seconds at Speeds 1 to 3.

### 11. Skipping the trip

The mod fades out the screen, holds your vehicle still, and has the game load the destination. It then looks for a safe, open spot near your pin and puts the vehicle there. If it can't find one, it puts you back where you started.

Skipping also **moves the game's clock forward**, by about as long as the trip would have taken, up to six hours. It costs no in-game money.

### What it changes and what it doesn't

- In a car at Speed 4 it steers, accelerates and brakes. At other speeds it does not touch those controls.
- It never pushes the vehicle along by force.
- It does use nitrous, loosen the tires for drifts and restart a stalled engine.
- It moves the vehicle directly only when you skip a trip.
- It reads some of the game's memory, but never writes to it directly. All changes go through the game's or ViceHook's own functions. One of these, which passes on steering and pedals, is called directly inside the game's program. The mod first checks that its code is exactly as expected.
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
| `own_driver=0` | The game's driver drives at Speed 4 too, as in earlier versions. Try this if the mod's own driver causes trouble. |
| `hands=0` | Makes the mod repeat its steering test. |
| `learn_cars=0` | Stops the mod from learning how cars handle. |
| `own_way=0` | The game's driver always follows the GPS line at Speed 4. Try this if it takes odd routes. |
| `racer_setup=0` | Speed 4 without the game's race-driver setup. Try this if it drives worse. |
| `speed1_kmh_car=45` | A fixed speed for Speed 1 in cars. `speed2` and `speed3` work too. For `speed4` this is the least it asks for. |
| `speed1_kmh_boat=45` | The same for boats. Use `_heli` or `_plane` for aircraft. |
| `prompts_stay_s=15` | Seconds until the on-screen prompts disappear when you don't use their buttons. `0` keeps them on screen. |
| `extend_list=0` | Leaves the game's on-screen list of speeds unchanged. |
| `record_drives=0` | Turns off the drive recorder. |
| `key_skip=0xDC` | The skip key, as a [Windows key code](https://learn.microsoft.com/windows/win32/inputdev/virtual-key-codes). |
| `key_drive=0xBA` | An extra key for starting and stopping auto-drive. |

## Files it creates, and privacy

All of these are saved next to the `.asi`:

| File | What it holds |
|---|---|
| `AutoDriveUnlocked.log` | What the mod did this session |
| `AutoDriveUnlocked.ini` | What it has learned, including how each model of car handles, and your settings |
| `AutoDriveDrives.csv` | Recorded drives: position, speed, pedals, steering, nitrous, nearby cars and what the mod sees of the road, 10 times a second |
| `AutoDriveDrives.old.csv` | Older recordings, moved here once the file passes 20 MB |

**Recording is on by default**, both for auto-drive and for when you drive a car to a waypoint yourself. Everything stays on your computer. The mod contains no code that connects to the internet. It checks only the keys and buttons it needs, and does not record what you type.

## Known limits

- **Single-player only.** The mod does not check whether you are online, so do not use it there. Mods can get accounts banned.
- **The mod's own driver is new.** It has driven a few trips in the real game, with a handful of cars. Everything else was tested in a simulation, which is much simpler than the real roads.
- **Speed 4 can still crash.** Expect some scrapes on a long trip. Thin posts and the ends of dividers are only noticed from near by, which is late for a fast car.
- **The changes since 1.0.7 are new.** They haven't been driven in the real game yet.
- **Speed 4 needs the GPS line.** Without one, the mod's own driver doesn't know the way and goes back to Speed 3.
- **Other new features.** Drifting, Speed 4's own route-finding and the engine check are also new.
- **Missions.** Trip skip is meant to be blocked during missions, but this depends on a feature that older versions of ViceHook may lack. Avoid skipping during missions.
- **Hard-to-reach pins.** If walls or water are in the way, it stops as close as it can.

## Troubleshooting

| Problem | What to try |
|---|---|
| No "is on" message | Check for `AutoDriveUnlocked.log` next to the `.asi`. If it's missing, the mod never loaded, and `bin\vise.log` should say why. |
| A message says ViceHook is missing or too old | Reinstall or update VISE. |
| A message says an older copy is running | Delete the extra copy and restart the game. |
| Holding the duck key does nothing | Set `key_drive` in the settings. |
| Speeds 1 to 3 feel wrong | Use the game's own auto-drive for a minute at each speed, so the mod can learn. |
| Speed 4 drives badly | Set `own_driver=0` to use the game's driver, and please report it with the files below. |
| "This mod can't move the wheel here" | The steering test failed. Send the log, because it says what was tried and what the car did. |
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
| `side_road.h` | Finding the road ahead by its pavement, for when the car isn't on the GPS line's road |
| `pilot.h` | The mod's own driver: planning, steering, getting unstuck and learning how a car handles |
| `car_inputs.h` | The most direct way to a car's wheel and pedals |
| `pace.h` | Learns Speeds 1 to 3 |
| `traffic.h` | Decides whether there is room to pass other cars |
| `gps_line.h` | Geometry of the GPS line and its bends |
| `all_vehicles.h` | Reads the game's list of vehicles |
| `drift.h` | Decides when the tires are loosened |
| `stuck.h` | Decides when a vehicle is stuck |
| `speed_list.h` | Adds the 4 to the on-screen list of speeds |
| `ps_pad.h` | Reads PlayStation controllers |
| `download/` | The finished mod, ready to install, and the version before it |
| `test/` | Automated tests that use a simulated game |
| `test/pilot_check.cpp` | The simulator in which the mod's own driver practises, with eleven kinds of vehicle |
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

**2.0.0** follows two test drives on one day. One went well. The other was with a very powerful car, and that one drove across a median into oncoming traffic, hit a divider, and stood behind a parked car:

- **Risks count for more in powerful cars.** Such a car can get much further in five seconds, and that outweighed every risk. In the simulator, a car like the one in that drive now hits solid things hard about 40% less often, at 1% less average speed.
- **Oncoming lanes** are still used to get past others, but not when somebody would be there before the car can get back.
- **Grip.** The mod learns that a car holds more than it thought from how little it slides in a bend. Before, it hardly ever found out, and drove a sports car like an ordinary one.
- **First guess.** In a car nobody has driven yet, it begins with a guess from the car's top speed.
- **Following.** A powerful car no longer creeps into the bumper of the car ahead. It was given too much gas for holding its speed.
- **Parked cars.** Right behind an empty car that is half in the way, it no longer waits. It backs up straight if something is beside it, and far enough to steer past.
- **Steering check.** In long, fast bends the mod sometimes thought that the wheel had stopped responding, and let go of it. The game just turns the wheels a little less there.

**1.0.7 (test version)** follows a 10-mile drive that went well, except that the car stayed behind others with a free lane beside it:

- It uses the lane at the edge of the road. Where the ground ended beside that lane, such as on a bridge, the mod took the edge to be up to 2.5 metres closer than it was, and found the lane too narrow to pass in.
- Things more than 100 metres away no longer close a lane by themselves. The game often hasn't loaded the ground there yet, which looked like a drop.
- A free lane now counts for how fast the car could go in it. Before, once the car had slowed down behind somebody, the free lane looked no better.
- It changes its mind less often while it moves over.
- It no longer brakes for a moment when the GPS line jumps twice in a row.
- Nitrous is only lit when it is at least half full.
- The on-screen prompts disappear after 15 seconds without use.
- The steering test stops at once, and straightens the car, when a car turns more sharply than expected.
- The log no longer takes hard braking for a hit.
- The recorder also saves what the mod sees of the road, to show why it did or didn't pass.

**1.0.6 (test version)** follows a drive in which the car stopped at an exit ramp, backed up on a motorway and hit another car:

- When it ends up on another road, such as an exit ramp, it drives on along it until the game has a new route. It no longer tries to back up to the old one.
- It doesn't back up while somebody comes from behind, and it waits for a gap in the traffic before it turns round.
- When it stands right in front of something, it backs off sooner.
- It no longer slams on the brakes on a wide road because a narrow stretch comes later.
- It brakes later for cars ahead: about 2 seconds before it would reach them, instead of 4 to 5.
- Once it has decided to change lanes, it goes through with it, unless the gap closes. Before, it often changed its mind halfway.
- It prefers lanes that go on. A lane that ends or leads away from the route only counts as a way past if there is time to get back.
- When the game's GPS line jumps from one lane to another, the car no longer jumps with it.
- It gets out from behind parked cars much sooner, and out of a parking space between two of them.
- It looks further to the sides, and finds thin posts more reliably.

**1.0.5 (test version)** follows the first drives in which the mod's own driver really had the car:

- It no longer stops for walls that aren't there. Vehicles more than about 60 metres away were taken for a part of the road and remembered for 40 seconds.
- People sitting in other cars are no longer taken for obstacles. That made it brake hard behind traffic for no reason.
- If it still takes a free road for blocked, it feels its way forward instead of standing there.
- It no longer gives the car back to the game's driver when the car only turns more sharply than expected.
- Bends: it holds its line instead of weaving from side to side, and learns sooner how sharply a car turns.
- If the wheel or the pedals really stop responding, it notices within about two seconds.
- Nitrous is held down as long as it helps. Before, most presses lasted less than half a second.
- The log says what the car stopped for.

**1.0.4 (test version)** follows a test drive in which 1.0.3's own driver never really had the wheel, and the car missed a sharp turn:

- Speed 4 now belongs to the mod's own driver alone. The game's driver is switched off.
- The steering test tries six ways instead of three, and only believes what the car really does. In 1.0.3 it was fooled by a car that was still swerving after a crash.
- Sharp turns: it brakes much earlier and enters them slower. It now drives them itself.
- Passing: it takes gaps sooner, and takes more risks the longer it is held up.
- It gets itself out when it is stuck, beside the road or facing the wrong way.
- It learns how a car handles from every drive, including yours.
- With `own_driver=0`, the game's driver also slows down more for bends.

**1.0.3 (test version)** gives Speed 4 in cars a driver of its own, after test drives in which the game's driver was too cautious and still hit barriers:

- The mod steers, accelerates and brakes itself, and plans its way around traffic and obstacles.
- It tests first whether it can move the wheel, and leaves the driving to the game's driver if it can't.
- It learns how each model of car handles and remembers it.
- It notices when the game's driver takes the controls back, and then takes that driver off the job.
- It asks the vehicle itself for its size when the game doesn't give one for its model.
- Drive recordings show what the mod's own driver planned and did.

**1.0.2 (test version)** follows a second test drive, in which the car stayed on a narrow shoulder and hit the end of a median:

- Speed 4 no longer takes the shoulder for a lane. It passes on the other side, or waits for an opening.
- A gap in a median no longer counts as a lane: the space has to stay free further ahead.
- If the car ends up beside the road next to another vehicle, it drops back so that it can merge.
- The shoulder is only used to get around slow traffic, below about 60 km/h.
- Between two walls, such as toll booths, it is told not to change lanes.
- It brakes later for things that only a corner of the car would touch.

**1.0.1 (test version)** changes Speed 4, after a crash into a guardrail in 1.0.0:

- It checks the car's own path for solid objects and slows down for them.
- A gap beside the car is forgotten within about a third of a second, not a full second, so the end of a median is noticed sooner.
- No nitrous when something solid is ahead, or when the car is off the road.
- It is only allowed into oncoming lanes where there really is a lane on the left.
- Crashes are detected more reliably, and drive recordings show solid objects ahead.

These changes have only been tested in a simulation so far.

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
