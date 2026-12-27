# Run it (Windows, no building needed)

Cutouts from your 3D models **without QR codes**. The headset camera finds each item by its shape, or you drag it into place once.
Checked in simulation only so far, not on a real headset.

You need MSFS in VR through Virtual Desktop (VDXR), with its colour passthrough set up.

## Get it

```
git clone -b qr-tracking https://github.com/vjekoslavdiklic/Alpha-Views-XRQR.git C:\VR\Alpha-Views-XRQR
```

Later, to update: close MSFS, the test scene and QRTracker, then

```
cd C:\VR\Alpha-Views-XRQR
git pull
```

## Install once

1. Uninstall the normal Alpha Views XR in Settings > Apps, if it is there. Its windows are kept.
2. Run `kit\Alpha Views XR QR\Install.bat` and allow it. Don't move or delete the folder afterwards.

## Make a model file

1. Open `kit\cutout-maker.html` in Chrome or Edge and add your STL.
2. Check **Real size**. Turn the model so it stands the way it does on your desk.
3. Under **Place it with**, choose **Shape or hand 1**. Press **Save model file**.
4. Run `kit\Open models folder.bat` and move `placed_1.eqp` from Downloads into it.

For a mouse, also use **Add area** (25 x 20 cm is a good start), set it to **Shape or hand 2** and save it too. A flat area can't be found by shape, so you place it by hand.

## Let it find the items by shape (experimental)

This needs the Quest app: it sends small grey pictures from the headset camera to QRTracker on your PC, over your own network.
They are used at once and not saved, unless you press Enter in QRTracker to save five of them, or start it with `QRTracker.exe debug`.

1. Turn on Developer Mode in the Meta Horizon phone app and install Meta Quest Developer Hub on the PC. Connect the Quest by USB,
   put it on and allow USB debugging. Then run `kit\QR extras\Install Quest app.bat`. It installs the app and opens it.
2. On the PC, run `kit\QR extras\QRTracker.exe`. It should say `Shape 1: ready to look for it`. Allow it on private networks.
3. In the headset: Library > Unknown Sources > Equipment QR Tracker > **Start tracking**, and allow the camera.
4. Connect Virtual Desktop and start the test scene or MSFS.
5. Look at the items from 30 to 100 cm for a few seconds and move your head a little: seeing an item from two sides is what makes it certain. After that its cutout follows it.

QRTracker shows `Shapes found: 1 (0.97)` when it sees it. If it says `none`, try more light, a plain
desk that is clearly lighter or darker than the item, and nothing touching or covering it. The model must stand the right way up in the cutout maker (it lays scans flat by itself), and its
real size must be right. The item itself may be turned any way and lean up to about 20 degrees; level is found fastest. Take your hand off the item while it looks.

If you recentre (Ctrl+Space in MSFS, or the Meta button), the cutouts stay on the real items; `log.txt` notes `zero point moved`. A found item keeps its place
while you look away or cover it with your hand. If you move it, the cutout follows within a few seconds once you look at it.
`log.txt` notes every 20 seconds how many finds were used and why others weren't.

The number of pictures a second and their age are shown too. With Quest app 0.5 it says `both cameras`: the left and the
right one are used together, which tells the distance. If it says `one camera`, everything still works, only less surely; the line `Quest: ...` in `tracker_log.txt` says why. Below 2 a second or older than 1 s means the Wi-Fi is too busy.
Finding one item also gives away the height of the desk, which helps to find the others on it.

If it settles on the wrong thing, close QRTracker and place the cutout by hand.

## In VR (placing by hand)

1. Start MSFS in VR. The cutouts appear in front of you within a few seconds.
2. If one is black or solid green, press **Ctrl+Alt+C** until it matches Virtual Desktop's key colour.
3. Press **Ctrl+Alt+E** and drag each cutout until the real item fills it. It slides and turns but stays level.
4. Press **Ctrl+Alt+E** again. The place is remembered.

| Keys | |
|---|---|
| Ctrl+Alt+E | edit mode on / off |
| Ctrl+Alt+H | hand-placed cutouts back in front of you |
| Ctrl+Alt+C | next cutout colour |
| Ctrl+Alt+P | all cutouts on / off |

If everything is shifted after a restart: Ctrl+Alt+E, then "Hold to move all windows" on the guide panel.

## Test without MSFS

1. Connect the headset through Virtual Desktop, as for MSFS.
2. Run `kit\Alpha Views XR QR\AlphaViewsXRTest.exe`. You see a spinning cube, and your cutouts appear in front of you.
3. Click its window on the PC and press **3** for a solid blue background, so cutouts are easy to see. Use green or pink as the key colour, not blue.
4. The Ctrl+Alt keys work as in MSFS. **R** recentres, **Esc** quits.

Leave it running while you work on a model: a changed `.eqp` file in the models folder is loaded within a few seconds.
QR codes can be tested here too. Places are kept separately for each program, so you still place the cutouts once in MSFS.

## If nothing appears

Open `log.txt` in the models folder. It should say `1.8.1-qr9` and `Hand-placed 1: model loaded`.
If there is no new log there, look in
`%LOCALAPPDATA%\Packages\Microsoft.FlightSimulator_8wekyb3d8bbwe\LocalCache\Local\AlphaViewsXR` and put the `.eqp` files there too.

To go back: run `Uninstall.bat` beside `Install.bat`, then install the normal version.

Tracking with QR codes instead: see `QR extras\README-QR.txt`. In its steps, the files are the ones in this folder.
