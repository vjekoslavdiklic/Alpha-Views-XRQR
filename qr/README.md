# Equipment QR tracking

Stick a QR code on a yoke, throttle or panel, and its cutout finds it and takes its shape from the item's 3D model.
**First test version: tested with a simulated camera and headset only, not yet on a real Quest 3 or in MSFS.**

**Just want to run it?** Ready-made files and steps: [kit](../kit/README.md). QR setup: [KIT-README.txt](KIT-README.txt).

Items can also be **placed by hand** without a code: `placed_<1-8>.eqp`, same format plus the starting place (three floats). Their
places are kept per game in `placed_<game>.cfg`.

## How it fits together

| Part | Where | Does |
|---|---|---|
| Cutout maker | `cutout-maker/cutout-maker.html` | STL/OBJ + where the code is stuck -> `equipment_<1-8>.eqp`; prints the codes |
| Quest app | `quest-app/` | Finds codes AVXR1 to AVXR8 with the passthrough camera, sends their poses over UDP port 47991 |
| QRTracker | `pc/QRTracker.cpp` | Receives them, matches the clocks, writes `qr_live.bin` |
| Layer | `../qr_track.h` | QR in head space + head pose = place in the game; draws the model's outline as a free-shape window |

Everything meets in `%LOCALAPPDATA%\AlphaViewsXR`.

## Things to know before changing it

- Code axes: x right, y up, z out of the paper. Head and world axes are OpenXR's; camera axes are x right, y down, z forward.
- Android's `LENS_POSE_ROTATION` turns head axes into camera axes, so QRTracker uses its inverse.
- Distances from the app are in code widths. The real size comes from the `.eqp` file, so changing a code's size needs no new app.
- Sightings count only while the head is nearly still (12 mm, about 1 degree, within 0.12 s), which hides camera delay.
- A new place needs two sightings that agree. After that, nearby sightings are averaged. A hidden code keeps its last place.
- `QrLiveTag` / `QrLive` in `qr_track.h` and `Tag` / `Live` in `QRTracker.cpp` must stay the same.
- The cutout maker's `PAT` table must match `QrPose.matrix()`.

## Staying on the items

`QrKeepRoom` in `qr_track.h`: pictures from a real session showed the game's coordinates turning 17.5 degrees against the room between two pictures (a recentre).
The layer watches its own STAGE and LOCAL spaces and the head's pose: a jump that the head didn't make is the game's zero point moving, and all places are carried
along. QRTracker gets head poses without these moves, so its room never moves. `qr/tests/jump_test.cpp` checks it without any new finds.
In QRTracker an item followed five times is *sure*: only strong proof, seen from two sides, sends it elsewhere.

## Two cameras

The app opens the right camera too when QRTracker's hello says `TWO`, and goes on with one if that fails. A pair is sent as `AVLJ` (left) followed by `AVIJ`
(right), each with its own time and calibration. `pc/stereo.h` fits the model to both pictures at once; `places.h` judges every place that way, `Follow` uses it for
the distance. `Two cameras: n fits, x mm ...` in the log shows how far one and two cameras disagree: a large, steady x means the calibration is off.
Tests: `stereo_sim.cpp` (accuracy), `stereo_shots.cpp` + `feed_shots.py` (whole scenes through QRTracker).

## Finding items by shape

In short: `SearchAt` looks at one desk height at a time (first the one where another item stands), `Search` at any height, and `pc/places.h` keeps
every possible place, looks at each again in every new picture and accepts the one that fits from several sides. One picture alone fools the
search on a dim, cluttered desk: with real pictures the joystick's right place was in the list nearly always, but first in the list only about half the time.
Shapes on lit screens are ignored: the test scene's mirror window shows our own mouse-shaped cutout. Pictures travel as JPEG (magic `AVIJ`, about
60 kB), because Virtual Desktop needs the Wi-Fi too; the clocks are compared with the small UDP messages, not with the big pictures.


`pc/stl_match.h`: the model's outline, drawn for 30 turns and about 12 distances, is slid over the picture's edges (oriented chamfer
matching), about 800 candidates get a rough fit, the best 64 a full one, and the result is scored. "Up" comes from the headset (`qr_head.bin`, written by the
layer), so place and turn are searched for something standing level, then the same for leaning about 16 and 29 degrees, in turns (`qr/tests/tilt_sim.cpp`). The app sends 640-wide grey pictures over TCP port 47991, only while QRTracker asks.
A find needs score 0.80 and a clear lead over the runner-up, or for telling outlines (a joystick) 67% of the outline and a lead of 0.10; the layer needs three in a row that agree. After that it is followed
from its last place, on every picture, while the long search runs in its own thread for items that aren't being followed.
Only edges between triangles facing the camera and facing away are drawn for an outline; filling all triangles took most of the time.
Head poses: a game draws for a moment still to come (MSFS up to a tenth of a second), so `qr_track.h` asks the runtime where the head is *now*
(clock conversion extension) and uses that for pictures; `qr/tests/game_test.cpp` imitates such a game. Simulated results: `qr/tests/shape_sim.cpp`. `QRTracker debug` saves real pictures (`shot_<n>.bin`), and `qr/tests/replay.cpp` repeats the search on them.
`qr/tests/feed_shots.py` sends them through the running QRTracker: test there too, not only with replay.
First real pictures (Quest 3, black mouse, dim desk): right in 6 of 10, scores 0.81 to 0.94; wrong ones up to 0.70.
Two-tone items (a joystick) are judged by their outline alone when it has enough character: right in 8 of 8 pictures where it stood free.

## Building

- **GitHub:** the *Equipment QR kit* workflow builds everything; download `Equipment-QR-Kit` from its run.
- **Windows:** `cmake -S . -B build -A x64`, then `cmake --build build --config Release` (Visual Studio 2022 and the Windows SDK).
- **Quest app:** `qr/quest-app/build.sh`. Never commit `key.p12`.
- **Test without a headset (Linux):** `qr/dev/test-linux.sh`.

## Still to do

- Real-headset test: camera access while Virtual Desktop runs, camera calibration, delay, battery use
- MSFS 2020 from the Microsoft Store: which AlphaViewsXR folder it reads
- Shape search on real pictures: shiny or dark items, hands in view, camera noise
- Smooth following of fast-moving items

The Quest app uses [ZXing](https://github.com/zxing/zxing) 3.5.3 (Apache-2.0). Everything here is GPL-3.0, like Alpha Views XR.
