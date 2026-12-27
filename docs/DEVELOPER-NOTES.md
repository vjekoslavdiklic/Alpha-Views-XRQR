# Developer notes

How the equipment tracking works, why it is built this way, what was measured, and how to build and test it. For the layer itself, see the
[original README](ALPHA-VIEWS-XR.md).

- [Goal and constraints](#goal-and-constraints)
- [Architecture](#architecture)
- [Where things are](#where-things-are)
- [The path of one picture](#the-path-of-one-picture)
- [Shape search](#shape-search)
- [Choosing a place](#choosing-a-place)
- [Two cameras](#two-cameras)
- [Following, and when to let go](#following-and-when-to-let-go)
- [The layer: time and room](#the-layer-time-and-room)
- [The window](#the-window)
- [Protocols and file formats](#protocols-and-file-formats)
- [History: what was tried and what it taught](#history-what-was-tried-and-what-it-taught)
- [Measurements](#measurements)
- [Building](#building)
- [Testing](#testing)
- [Reading the logs](#reading-the-logs)
- [Known problems and ideas](#known-problems-and-ideas)
- [Rules for changes](#rules-for-changes)

## Goal and constraints

Show real equipment inside MSFS 2020 on a Quest 3, in its exact shape, without placing it by hand and without markers.

| Constraint | Consequence |
|---|---|
| VDXR, Virtual Desktop's OpenXR runtime, offers no alpha-blended passthrough | Cutouts are painted in a key colour, and Virtual Desktop swaps it for passthrough |
| A PC program can't read the Quest's cameras through Virtual Desktop | An Android app on the headset reads them with Camera2 and sends pictures over the network |
| Virtual Desktop runs in the foreground on the headset | The app works in a foreground service of type `camera`, which keeps the cameras while another app is in front |
| The simulator needs the PC | The search runs below normal priority, on at most half of the threads (2 to 8), and pauses between rounds |
| Virtual Desktop needs the Wi-Fi | Small grey JPEG pictures, and only while something is to be tracked |
| A real desk is dim and cluttered | One picture is never trusted unless it is very clear |

The headset's depth sensor isn't used. Its depth reaches only the OpenXR app in the foreground on the headset, and that is Virtual Desktop. The
second camera gives distance instead.

## Architecture

```mermaid
sequenceDiagram
    participant A as Quest app (Camera2)
    participant T as QRTracker.exe
    participant L as Layer in the game
    A->>T: UDP hello, app version, time
    T->>A: UDP "AVQR1-PC PIC JPG TWO"
    T->>A: opens TCP 47991
    loop every frame
      L->>T: qr_head.bin: head pose now
    end
    loop up to about 10 a second
      A->>T: left and right JPEG, time, calibration
      T->>T: follow known items, search for missing ones
      T->>L: qr_live.bin: item in the head's frame at the picture's time
      L->>L: head pose at that time, then place in the room
    end
    L->>L: draw each model's outline as a cutout
```

There are four separate programs (the app, QRTracker, the layer and the window that runs them). They share only the network protocol and small files in `%LOCALAPPDATA%\AlphaViewsXR`, so each can be restarted,
replaced or simulated alone.

## Where things are

| File | Contents |
|---|---|
| `qr_track.h` | All of the layer's tracking code, included by `layer.cpp`: models, outlines, sightings, zero-point moves, placing by hand |
| `layer.cpp` | Upstream, with about 60 changed lines: calls into `qr_track.h`, hotkey H, head rotation, clock extension |
| `qr/pc/QRTracker.cpp` | Network, clocks, head poses, threads, following, when to let go |
| `qr/pc/stl_match.h` | Outline of a mesh, edges of a picture, `Search`, `SearchAt`, `Refine`, `Polish`, `Score` |
| `qr/pc/stereo.h` | `FitBoth`: one pose for two pictures |
| `qr/pc/places.h` | The list of possible places, and choosing one |
| `qr/pc/stb_image.h` | JPEG decoding (public domain) |
| `qr/quest-app/` | Android app without Gradle: `MainActivity`, `TrackService` (cameras, network), `QrPose` (pose of a QR code) |
| `qr/gui/EquipmentTracker.cs`, `Model.cs` | The window (`Equipment Tracker.exe`): runs the other programs and reads STL and OBJ files |
| `qr/cutout-maker/cutout-maker.html` | STL/OBJ to `.eqp`, one file, no server |
| `qr/tests/`, `qr/dev/` | Simulators, replay, whole-chain test |
| `kit/` | Ready-made programs that users run. **Update it together with the source.** |

## The path of one picture

1. **Capture.** The app takes a grey 864 × 864 picture from the left camera and one from the right. It stores the capture time and Camera2's
   calibration (`LENS_INTRINSIC_CALIBRATION`, `LENS_POSE_ROTATION`, `LENS_POSE_TRANSLATION`).
2. **Send.** JPEG over TCP: `AVLJ` (left, another one follows), then `AVIJ`. The next pair starts about 95 ms later at the earliest.
3. **Clocks.** The headset's clock and the PC's differ by an unknown amount. Each message gives an upper limit, the smallest over 30 s wins. Small UDP
   messages are used for it, because large pictures arrive late on a busy network. Pictures older than 2.5 s are dropped.
4. **Scale.** Pictures are reduced to 640 pixels.
5. **Head pose.** QRTracker interpolates the head pose for the capture time from `qr_head.bin`, which gives "up" and the way from camera to room.
6. **Follow** items with a known place, in every picture. **Search** for the others in a separate thread, one item at a time.
7. **Report** each item's position in the head's frame, with the picture's time, in `qr_live.bin`.
8. **Place.** The layer looks up its own head pose for that time and gets the position in the game's space.
9. **Draw.** Every frame, the model's outline as seen from the head becomes a free-shape cutout.

## Shape search

`stl_match.h`. The mesh has no colour, and light and surface are unknown, so only the **outline** is compared.

**What is searched.** A pose has six numbers. "Up" comes from the headset, so an item that stands level has four: place and turn. Leaning items are
covered by two more rounds (about 16° and 29°), and `Polish` frees all six at the end.

**Outline.** Only edges between a triangle facing the camera and one facing away are drawn, then the outer contour is traced. Filling all triangles
instead took most of the time.

**Two searches take turns:**

| | `SearchAt` | `Search` |
|---|---|---|
| Assumes | The item stands at one given height | Any height |
| Tries | 36 turns, nearly every place on that plane | 30 turns, about 12 distances, the whole picture |
| Compares with | How clearly brightness changes, weak edges included | Distance to the nearest edge of similar direction (oriented chamfer matching) |
| Good for | Dark items in front of clutter | First find of a clear item, leaning items |

Once one item is found, the height of the desk is known, and `SearchAt` starts there for the others.

**Refining.** `Refine` moves the pose until the outline lies on the picture's edges: Gauss-Newton along the outline's normals, starting with a reach of
9 pixels. `Score` is the share of the outline with a real, sharp edge under it, between 0 and 1.

**Items with character.** `Fullness` is the share of the outline's convex hull that it fills: about 0.95 for a mouse, 0.6 for a joystick. A mouse
looks like many things (a box, a shadow), so it needs a high score. A joystick doesn't, so its outline is enough at a lower score, and it may be dark
in one place and light in another. The limit is 0.78.

**Screens.** In a dim room, a lit monitor is much brighter than the rest and is ignored (`SetGlare`). The search once found its own mouse-shaped
cutout in the game's window on the laptop.

## Choosing a place

`places.h`. This is what made tracking reliable. On real pictures of a dim, cluttered desk, the joystick's right place was nearly always **among** the
candidates, but came **first** only about half the time. So nothing is decided from one picture:

- `Places` keeps every possible place in room coordinates and checks each again in every new picture (`Look`).
- `Usual::Proof` compares a score with how well the outline fits at random places nearby. In clutter, everything fits a little.
- Pictures are grouped into *looks*, by the side they were taken from. A wrong place fits from one side and fails from the next; that is why users
  are asked to move their head.
- `Best` prefers places at a known desk height (+0.06) and drops the worst look once there are three, because a hand may have been in the way.
  Places beyond 1.1 m, or 0.95 m when seen from one side only, are left out: small outlines fit everywhere.
- A find needs a high enough value and a **lead** over the second-best place.

A single picture is enough only when it is very clear, and then the second camera must agree.

## Two cameras

`stereo.h`. The two cameras are a few centimetres apart. One camera sees direction well and distance badly, since a slightly smaller item nearer looks the
same. `FitBoth` minimises the edge distances in both pictures over one pose, with the factory calibration.

- Candidates come from either picture in turn (`s % 2`) and are judged in both.
- If the item is only in one picture, that one counts alone (`Both::one`).
- `Follow` takes the two-camera pose if it is within 6 cm of the one-camera pose and scores about as well.
- `Two cameras: n fits, x mm ...` in the log is a free calibration check. A large, steady x would mean that the calibration is off.

## Following, and when to let go

`Follow` starts from the last place in the room, so head movement costs nothing. If that fails, it tries 27 starts close by.

An item that was followed five times is **sure**. Looking away or covering it doesn't change its place. It moves only for one of these:

| Reason | Meaning |
|---|---|
| `strong` | Another place fits very well from two or more sides, with a clear lead |
| `gone` | Its place has been in view for more than 2 s without it, and it is clearly somewhere else |
| `better` | Both places were compared in the same pictures, and the other one wins |

The first version had only `strong`. Items that were really moved then took too long, and a wrong first find was kept for ever.

## The layer: time and room

Two problems looked like bad detection but were wrong head poses.

**Which head pose?** A game draws for a moment in the future. MSFS at a low frame rate is up to 0.1 s ahead, which is several centimetres during a
head turn. `QrHeadNow` asks the runtime where the head is *now*, using `XR_KHR_win32_convert_performance_counter_time`
(`XR_KHR_convert_timespec_time` on Linux), and QRTracker uses the same clock. Without the extension the layer still works, less exactly.

**Which room?** Coordinates in the game's space aren't fixed to the real room. After a recentre, or when the game changes its space, they turn and shift. The cockpit
moves along and looks right, but real items don't. A recorded session showed 17.5° between two pictures. `QrKeepRoom` handles it:

- It locates two spaces of its own, STAGE and LOCAL. When one of them jumps in the game's space, the zero point moved by just as much.
- If neither helps, a head jump faster than a person can move counts as a zero-point move.
- `QrCarry` moves all places along. QRTracker receives head poses with these moves taken out, so its room never moves.

**When a sighting counts.** Only if the head was nearly still around the picture's time (`QrOne`). New places need sightings that agree, then nearby ones are averaged.

## The window

`qr/gui`. Windows Forms on the .NET Framework that is part of Windows 10 and 11, so users install nothing. It is compiled by the C# compiler that Windows
brings, which knows **C# 5 only**: no `$""` strings, no `?.`.

- It does no tracking itself. It starts `QRTracker.exe gui` without a console and reads its output. **The texts are the interface:** `Heard()` looks for lines such
  as `Codes in view:`, `Shape 1 FOUND` and `Quest: app 0.5`. Change them in both places.
- With `gui`, QRTracker flushes each line and ends when its input is closed, so it never outlives the window.
- The layer is registered in `HKEY_LOCAL_MACHINE`. The window starts itself again as administrator with `--layer-on` or `--layer-off` for that step alone. Other
  copies of Alpha Views XR are switched off (value 1), not deleted.
- `adb start-server` is run first and without redirected output. Its server would inherit the pipe otherwise, and reading would never end.
- **Open in headset** runs `adb shell am start`. It takes the headset on USB first, then one connected by Wi-Fi. It only opens the app: the user presses Start tracking, so nothing on
  the PC can switch the cameras on.
- `Model.Import` follows the cutout maker's steps. In addition it tries all six ways up and keeps the one where most surface touches the desk. With the two scans used
  for testing, all ways of turning the file gave the same standing model.
- Names and units are in `equipment.txt` beside the model files.

`Tick()` works out the next step from what is known. `qr/gui/try-window.ps1` presses the buttons on a real Windows machine in the GitHub workflow.
It also runs under Mono on Linux for trying the layout (`ALPHA_VIEWS_DIR`, `ADB`, and programs without `.exe`).

## Protocols and file formats

All numbers are little-endian. Head and room axes are OpenXR's: x right, y up, z back, in metres. Camera axes are x right, y down, z forward.
`LENS_POSE_ROTATION` turns head axes into camera axes.

**UDP 47991**

| Direction | Text | Meaning |
|---|---|---|
| Quest to PC, first as broadcast | `AVQR1 ...` | Hello with the time, and poses of QR codes in view |
| Quest to PC | `AVQR2 app 0.6, both cameras; ...` | State, for the log |
| PC to Quest | `AVQR1-PC` | I'm here |
| PC to Quest | `AVQR1-PC PIC JPG TWO` | Send pictures, as JPEG, from both cameras |

An older app ignores words that it doesn't know, so new abilities can be added the same way.

**TCP 47991** (the PC connects to the Quest). Each picture has a 76-byte header (`Shot`) and then its data:

| Bytes | Field |
|---|---|
| 0 | `AVIM` grey, `AVIJ` JPEG, `AVLM` / `AVLJ` the same with the right camera's picture to follow |
| 4, 8 | Width, height (int32) |
| 12 | Size of the JPEG (int32) |
| 16, 24 | Capture time, sending time on the headset's clock (int64, ns) |
| 32 | fx, fy, cx, cy (float) |
| 48 | Rotation x, y, z, w (float) |
| 64 | Translation (3 float) |

**Files in `%LOCALAPPDATA%\AlphaViewsXR`**

| File | Written by | Contents |
|---|---|---|
| `placed_<1-8>.eqp` | Equipment Tracker, cutout maker | Item found by shape or placed by hand |
| `equipment_<1-8>.eqp` | Cutout maker | Item with a QR code |
| `qr_live.bin` | QRTracker | `AVQRLV2`, 16 `QrLiveTag`: 1 to 8 for codes, 9 to 16 for shapes |
| `qr_head.bin` | Layer | `AVQRHD1`, newest head pose, about 50 times a second |
| `placed_<game>.cfg` | Layer | Remembered places for each game |
| `equipment.txt` | Equipment Tracker | Names and units of the models |
| `qr_settings.cfg` | User | Constant correction in cm: right, up, back |
| `log.txt`, `tracker_log.txt` | Layer, QRTracker | |
| `camera_<n>.bmp`, `shot_<n>.bin` | QRTracker, only on request | Camera pictures |

The `.bin` files have a sequence number at the start and end. If they differ, the file was read while it was being written and is read again.
`QrLiveTag` / `QrLive` in `qr_track.h` and `Tag` / `Live` in `QRTracker.cpp` must stay the same.

**`.eqp`:** `AVXREQ1\0`, int32 number, float code size, float margin, int32 outline points, int32 triangles (at most 40,000), then 9 floats for each triangle. `placed_`
files end with 3 floats for the starting place. The cutout maker reduces larger meshes to about 6,000 triangles.

## History: what was tried and what it taught

| Commit | What | Lesson |
|---|---|---|
| `d57eb58` | QR codes, with outlines from the 3D model | The outline as a free-shape window works well |
| `86add01` | Models placed by hand | Useful by itself, and the fallback for everything else |
| `cc060c0` | Test scene in the kit | Testing in MSFS takes minutes per try, in the test scene seconds |
| `29dad26` | First shape search | Good in simulation, poor on the real desk |
| `430e147` | The PC fetches the pictures | A PC's firewall often blocks connections from the headset, but not the other way round |
| `55777aa`, `d6c254d` | Tuned on real pictures | Only recordings from the real desk show what fails: `debug` and `replay.cpp` |
| `94216b2` | Joystick by its outline alone | Score limits depend on the shape |
| `d7a3d56` | Leaning items | Scans are rarely exactly level. The cutout maker now lays them flat. |
| `9ac8d05` | About 7 times faster, exact head pose | The failures in MSFS were wrong head poses, not bad matches |
| `3732a6d` | `places.h`, JPEG, UDP clocks | Collect evidence over several pictures instead of deciding from one |
| `f670ab6` | Zero-point moves, sure places | "Lost when I move my head" was the game's coordinates changing |
| `e2cf9ae` | Two cameras | Fewer wrong places, and distances to a few mm |
| `Equipment Tracker` | One window for everything | Setting up by hand took too many programs and folders |

Considered and not done:

- **Graphics card for the search.** The simulator already uses it fully. Better algorithms gave the needed speed on the processor.
- **Depth sensor.** Not available to an app in the background (see [above](#goal-and-constraints)).
- **A trained neural network.** It would need pictures of every new item. An STL is enough here.

Branches: `main` is the current version, `slow-but-usable` the last one with a single camera, `qr-tracking` is for development.

## Measurements

**Real session in MSFS 2020**, 27 December 2026: Quest 3, laptop with Core i7-9750H, 16 GB RAM and GTX 1660 Ti Mobile, Virtual Desktop, QRTracker 0.14, layer 1.8.1-qr9.

| | |
|---|---|
| Picture pairs a second | 9.3 (median, whole session), 6.9 while playing |
| Age of a picture when used | 0.21 s idle; 0.85 s while playing, 37 % of the time over 1 s, 2.5 s at most |
| Search round | 0.77 s on average, 1.77 s at most |
| First find after the game was seen | Mouse about 20 s, joystick about 30 s |
| Status lines while active (176) | Both items 97, mouse only 36, joystick only 4, none 39 (includes looking away) |
| One camera against two | 2 to 6 mm apart, 9 mm at most; 5 disagreements |
| Zero-point moves carried | For example 9.9° / 32 cm, 47.1° / 38 cm, −38.3° / 39 cm |

There is no measurement of the true position, so these numbers show agreement and not absolute accuracy.

## Building

**On GitHub:** the workflow *Equipment QR kit* builds the layer, QRTracker and the app on every push. Download `Equipment-QR-Kit` from its run.

**Windows,** with Visual Studio 2022 (C++), the Windows SDK and CMake 3.20:

```
cmake -S . -B build -A x64
cmake --build build --config Release
```

This makes the layer DLL and `QRTracker.exe` in `build\Release`. `qr\gui\build.bat` makes `kit\Equipment Tracker.exe`.

**QRTracker alone,** also on Linux with Zig as cross-compiler:

```
g++ -std=c++17 -O3 -w qr/pc/QRTracker.cpp -o qrtracker -lpthread
python3 -m ziglang c++ -target x86_64-windows-gnu -std=c++17 -O3 -s -w qr/pc/QRTracker.cpp -lws2_32 -o "kit/QR extras/QRTracker.exe"
```

Always check a Windows build too: `near` and `far` are macros in `windows.h`.

**Quest app,** with a JDK and the Android SDK (platform 34, build-tools):

```
ANDROID_HOME=/path/to/sdk qr/quest-app/build.sh
```

Android only updates an app that is signed with the same key. Without `QR_KEYSTORE` and `QR_KEYPASS` the script makes a new key, so the app from a GitHub build
can't be installed over the one in `kit`. Never commit `key.p12`.

**Version numbers** are in `CMakeLists.txt` (`-qr9`), `QRTracker.cpp` (twice), `AndroidManifest.xml`, `MainActivity.java`, `TrackService.java` and the text files of the kit.

## Testing

**Whole chain without a headset** (Linux; needs cmake, g++, a JDK, python3 with numpy and OpenCV, and a Vulkan driver such as Mesa's lavapipe):

```
qr/dev/test-linux.sh [build folder]
```

It takes about 15 minutes. A simulated camera feeds the real QRTracker, the real layer runs in the harness, and the cutouts in the final picture are compared with where
they should be.

| Test | Checks |
|---|---|
| `shape_sim.cpp` | Shape search on drawn desks |
| `tilt_sim.cpp` | Leaning items |
| `stereo_sim.cpp` | Accuracy of the two-camera fit |
| `stereo_shots.cpp`, `feed_shots.py` | Whole scenes with both cameras, sent through the running QRTracker |
| `shape_feed.cpp`, `cmp_shape.py` | An item that is moved, one that is absent, and two cameras, through the whole chain |
| `place_test.cpp` | Placing by hand and remembering |
| `game_test.cpp` | A slow game that draws ahead, like MSFS |
| `jump_test.cpp` | Five kinds of zero-point move |
| `qr/gui/try-window.ps1` | The window's buttons, on Windows |
| `replay.cpp` | The search on recorded real pictures |
| `Sim`, `Tilt`, `Chain.java` | QR code poses |

**With real pictures.** `QRTracker.exe debug` keeps the last 15 pictures, or pairs, with their head poses as `shot_<n>.bin` and `shot_<n>_r.bin`.

- `replay.cpp` repeats the search on single pictures: fast, for tuning scores.
- `feed_shots.py` plays them through the running QRTracker: slower, but it includes places, following and letting go. Check there before a release, not only with `replay`.

Such pictures show somebody's room. **Don't commit them.**

**On the headset,** use the checklist in the [Windows guide](INSTALL-WINDOWS.md#7-test-without-the-game), first in the test scene, then in the game.

## Reading the logs

`tracker_log.txt`

| Line | Meaning |
|---|---|
| `Shape 2: looking, 28 possible places, best 0.58, lead 0.03` | The search runs. A small lead means that two places look alike. |
| `Shape 1 FOUND (clear at once)` / `(seen from several sides)` | How it was decided |
| `Shapes found: 1 (0.77)` | Items seen now, with their scores |
| `9.0 pictures a second, 0.31 s old, both cameras` | State of the picture stream |

`log.txt`

| Line | Meaning |
|---|---|
| `Shape 1, last 20 s: 90 finds, 60 used, 28 while the head moved, 2 too late.` | What happened to QRTracker's reports |
| `... zero point moved ...` | A move was noticed and carried, with its reason |
| `The room's zero point (floor) in the game's space: ...` | For finding slow drifts |

The `-9` lines at the start of `log.txt` are normal. The layer asks for optional extensions and tries again with fewer.

## Known problems and ideas

1. **Pictures are late while playing** (0.85 s in the middle). Two pictures ten times a second seem to be too much for Wi-Fi and PC next to the game. The app could send
   fewer when they arrive late, and smaller ones around known items.
2. **False zero-point moves.** Some moves with the reason *the head jumped* seem to come from a short stall of head tracking. Items then sit wrong for a few seconds
   until they are found again. Ideas: ignore a jump right after frozen poses, or let the camera confirm it first.
3. **Items on the lap** aren't at a common height and move with the player. They need their own search height and faster following.
4. **Fast movement** isn't followed smoothly. That needs less delay (1) and a motion model.
5. **Dark on dark.** Edges are too weak. Longer exposure in the app may help.
6. **Moving parts.** A joystick is searched for in the position it was scanned in.
7. **Untested:** Quest 3S, other runtimes and games, Vulkan games with shape tracking on Windows, long-term battery use.

## Rules for changes

- Test shape changes on recorded real pictures. Simulation alone was too kind.
- Measure before tuning. Two of the largest "detection" problems were wrong head poses.
- Keep `kit/` in step with the source, and raise the version numbers.
- The cutout maker's `PAT` table must match `QrPose.matrix()`.
- Keep additions to `layer.cpp` small, so that upstream's changes are easy to merge.
- Never commit camera pictures, logs with addresses, or signing keys.
