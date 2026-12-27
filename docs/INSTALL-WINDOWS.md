# Installing on Windows

From an empty PC to your real joystick in the cockpit. Plan about an hour for the first time, plus the time to make 3D scans.

1. [What you need](#1-what-you-need)
2. [Get the files](#2-get-the-files)
3. [Install the OpenXR layer](#3-install-the-openxr-layer)
4. [Install the Quest app](#4-install-the-quest-app)
5. [Set up Virtual Desktop](#5-set-up-virtual-desktop)
6. [Add your models](#6-add-your-models)
7. [Test without the game](#7-test-without-the-game)
8. [Fly](#8-fly)
9. [Place a cutout by hand](#9-place-a-cutout-by-hand)
10. [Troubleshooting](#10-troubleshooting)
11. [Update, go back, uninstall](#11-update-go-back-uninstall)
12. [Without the window](#12-without-the-window)

## 1. What you need

### Hardware

| | Needed | Tested with |
|---|---|---|
| Headset | Meta Quest 3. A 3S should work, but isn't tested. A Quest 2 or Pro doesn't offer its colour cameras to apps. | Quest 3 |
| PC | Anything that runs your game in VR. The search uses up to half of the processor's threads, at low priority, while it looks for an item. It doesn't use the graphics card. | Laptop with Intel Core i7-9750H, 16 GB RAM, GeForce GTX 1660 Ti Mobile |
| Network | PC and Quest on the same network. For the PC a cable, for the Quest 5 GHz or 6 GHz Wi-Fi. The pictures need up to about 1 MB/s next to Virtual Desktop's stream. | Home Wi-Fi |
| USB cable | Data cable from the Quest to the PC, only to install the app | |
| 3D models | STL or OBJ of each item, in its real size | Scans from a Creality Raptor |

### Software

| | |
|---|---|
| Windows | 10 or 11, 64-bit |
| [Virtual Desktop](https://www.vrdesktop.net) | The app on the Quest, and **Virtual Desktop Streamer** installed and running on the PC, with **VDXR** as OpenXR runtime. Without the Streamer there is no VR picture and nothing to find. |
| Quest software | An up-to-date Horizon OS. Meta opened the cameras to apps in v74, and some of its pages ask for v76. |
| [Meta Quest Developer Hub](https://developers.meta.com/horizon/downloads/package/oculus-developer-hub-win/), now called Meta VR Developer Hub | Recommended. Brings `adb`, which installs the app. SideQuest or the [Android platform tools](https://developer.android.com/tools/releases/platform-tools) work too. |
| Meta developer account and the Meta Horizon phone app | To switch on developer mode. [What Meta asks for](../README.md#do-i-need-metas-developer-hub-and-an-account) |
| [Git for Windows](https://git-scm.com/download/win) | To download and update. Or use **Code > Download ZIP** on GitHub. |
| Chrome or Edge | Only for desk areas and QR codes |

### A good place for your items

The search looks for outlines, so it depends on what the cameras see:

- Light the desk well. This matters most.
- Choose a desk that is clearly lighter or darker than the item.
- Keep the space directly behind and beside the item clear.
- Stand items on the desk. Lying on your lap, they are often not found.

## 2. Get the files

Open **Command Prompt** and type:

```
git clone https://github.com/vjekoslavdiklic/Alpha-Views-XRQR.git C:\VR\Alpha-Views-XRQR
```

You can choose another folder, but Windows remembers it, so don't move it later.

Then open **`kit\Equipment Tracker.exe`**. This one window does everything below. The bar at the top always shows the next step.

![Equipment Tracker](images/tracking/equipment-tracker.png)

The programs aren't signed, so Windows may show a warning. Choose **More info > Run anyway**, or [build them yourself](DEVELOPER-NOTES.md#building).

## 3. Install the OpenXR layer

1. If the normal Alpha Views XR is installed, remove it in **Settings > Apps**. Your saved windows are kept.
2. Under **Cutouts in VR games**, press **Switch on** and allow it when Windows asks.

From now on it loads by itself in every OpenXR program.

## 4. Install the Quest app

1. Turn on developer mode: in the **Meta Horizon** phone app, open your headset's settings and switch on **Developer mode**. Meta may first ask you to
   register as a developer. Restart the headset.
2. Install Meta's Developer Hub on the PC (see [Software](#software)).
3. Connect the Quest by USB, put it on and allow **USB debugging**.
4. Under **Headset app**, press **Install app**.

The app then opens in the headset, and the cable can go.

Later, open it in one of two ways:

- **From the PC:** press **Open in headset** in Equipment Tracker, with the USB cable connected. It also works by Wi-Fi if you switched on ADB over Wi-Fi in Meta's Developer Hub.
- **In the headset:** **Library > Unknown Sources > Equipment QR Tracker**. The headset lists apps that aren't from the store only there, not in the normal app menu.

 On the first **Start tracking** it asks for the camera: allow it.

## 5. Set up Virtual Desktop

1. In the Streamer on the PC, choose **VDXR** as OpenXR runtime.
2. Put on the headset, connect, and open Virtual Desktop's menu on the **Streaming** tab.
3. Turn on **VR passthrough** and open **Configure**.
4. Set the colour to **red 0, green 255, blue 0**, with a low similarity (start with 3 to 5 %) and a low smoothness.

Green is what the cutouts are painted with, and Virtual Desktop replaces it with the real room. If grass or green displays in the game turn
see-through, lower the similarity, or switch to pink: press **Ctrl+Alt+C** in the game until the cutouts are pink (red 255, green 0, blue 255) and
set the same colour here.

## 6. Add your models

1. Press **Add model** and choose your STL or OBJ files, or drop them on the window. Up to eight.
2. Compare **Real size** with the item. If it is wrong, change **File is in**. The size must be right, because the distance depends on it.
3. The model is stood up by itself. Check in the picture that it stands on the grid as it does on your desk. If not, use **Tip forward**,
   **Tip sideways** and **Lay flat**.
4. **Margin** is how much of the surroundings you see around the item. 15 mm is a good start.

Everything is saved at once, and a running tracker or game takes changes within a few seconds. **Remove** moves a model to a folder named `removed`.

**Tips for scans**

- Remove the scanner's base plate, the desk and loose bits from the mesh.
- Scan the item as you use it, with the stick centred and without cables if possible.
- Colour isn't used, only the shape. Large meshes are reduced by themselves.

## 7. Test without the game

Do these in order. Each one checks a single part, so you know where a problem is.

### Test 1: the layer

1. Connect the headset through Virtual Desktop.
2. Press **Start VR test**.

**Expected:** a spinning cube and, in front of you, a cutout in the shape of your item with the real room in it.
If the cutout is solid green, check the colour in [step 5](#5-set-up-virtual-desktop).

### Test 2: the cameras

1. Press **Stop VR test**, and close Virtual Desktop in the headset. It must not run when you open the headset app (see [Fly](#8-fly)).
2. Press **Start tracker**. If Windows asks, allow it on **private networks**.
3. In the headset, open **Equipment QR Tracker** and press **Start tracking**.

**Expected:** under **Does it work?**, the first two checks turn green: *Headset is connected* and *Camera pictures arrive: both cameras*.

### Test 3: finding an item

1. Leave the tracker running, connect Virtual Desktop and press **Start VR test** again.
2. Look at the item from 30 to 100 cm. Take your hand off it and move your head slowly a little to each side.

**Expected:** within about half a minute the bar at the top turns green and says **Everything is found**, and the cutout jumps onto the real item.

If pictures are fewer than 2 a second or older than 1 s, that check turns orange: the Wi-Fi or the PC is too busy.

The file `tracker_log.txt` has more detail:

| In the log | |
|---|---|
| `Shapes found: 1 (0.77) 2 (0.50)` | Items 1 and 2 are seen now. The number says how well they fit. |
| `Codes in view: none` | Only for tracking with QR codes. Ignore it. |
| `Shapes found: none` | None is in view, or none has been found yet |
| `Shape 2: looking, 28 possible places` | The search is running |
| `9.0 pictures a second, 0.31 s old` | Camera pictures. Below 2 a second or above 1 s old, the Wi-Fi or the PC is too busy. |

### Test 4: staying on the item

| Do this | Expected |
|---|---|
| Turn your head far to the left and right, then look back | The cutout is still on the item |
| Put your hand on the item for a few seconds | It stays |
| Press **R** in the test scene to recentre | It stays |
| Move the item 20 cm, let go and look at it | It follows after a few seconds |
| Turn the item by 90° | It turns along after a few seconds |

## 8. Fly

> [!WARNING]
> **Start the headset app before Virtual Desktop.** If Virtual Desktop is already running when you open Equipment QR Tracker in the headset, you can lose control
> and Virtual Desktop stops responding. The right order every time:
>
> 1. On the PC, press **Start tracker** in Equipment Tracker.
> 2. In the headset, open **Equipment QR Tracker** and press **Start tracking**.
> 3. Open **Virtual Desktop** and connect.
> 4. Start the VR test or MSFS.

1. Open **Equipment Tracker** and press **Start tracker**. Leave the window open.
2. Press **Open in headset**, or open the Equipment QR Tracker app yourself. In the headset, press **Start tracking**.
3. Open Virtual Desktop and connect.
4. Start Microsoft Flight Simulator and switch to VR with **Ctrl+Tab**.
5. Look at each item for a few seconds until its cutout is there.
6. When you are done, press **Stop tracking**. The cameras use battery.

| Keys | |
|---|---|
| Ctrl+Alt+P | All cutouts on or off |
| Ctrl+Alt+E | Edit mode, to move cutouts by hand |
| Ctrl+Alt+H | Bring the cutouts back in front of you |
| Ctrl+Alt+C | Next cutout colour |

## 9. Place a cutout by hand

This works without QRTracker and the Quest app, and for things that can't be found by shape, such as a mouse mat (**Desk areas and QR codes** opens the cutout maker; use **Add area** there, save it as **Shape or hand** with a free number, and move the file into the logs folder).

1. In VR, press **Ctrl+Alt+E**.
2. Drag the cutout until the real item fills it. It slides and turns, but stays level.
3. Press **Ctrl+Alt+E** again. The place is remembered for each game.

## 10. Troubleshooting

**Open logs folder** in Equipment Tracker opens the folder with the logs, and **Copy** copies the messages for a report: `log.txt` (the layer), `tracker_log.txt` (QRTracker) and `test_scene_log.txt`.

| Problem | Try this |
|---|---|
| **Test scene stops with an error** such as `-35` | The headset isn't connected. Connect Virtual Desktop first and check that VDXR is the runtime. |
| **No cutouts at all** | `log.txt` should start with `Alpha Views XR 1.8.1-qr9 loaded` and say `model loaded`. If not, press **Switch on** again and check that your model is in the list. |
| **No new `log.txt` from MSFS** | Some Store installations use their own copy of the folder: `%LOCALAPPDATA%\Packages\Microsoft.FlightSimulator_8wekyb3d8bbwe\LocalCache\Local\AlphaViewsXR`. Put the `.eqp` files there too. |
| **Cutouts are solid green or black** | The key colour doesn't match. Press Ctrl+Alt+C until it does, or change it in Virtual Desktop. |
| **No headset found**, but the cable is in | Use a data cable, switch on developer mode, and allow USB debugging in the headset. If it still fails, install Meta's [ADB driver](https://developers.meta.com/horizon/downloads/package/oculus-adb-drivers/). |
| **`adb` is needed** | Install Meta's Developer Hub, or choose `adb.exe` yourself. The hub keeps it in its folder under `resources\bin`. |
| **Installing asks for USB debugging** | Put the headset on, allow it, and press **Install app** again. |
| **The headset has the app from another source** | It is signed with another key. Let Equipment Tracker remove it first. |
| **`Headset is connected` stays orange** | Is tracking started in the app? Are both on the same network, not a guest network? Allow QRTracker in the Windows firewall. If it still fails, type the PC's address into the Quest app. |
| **The app isn't in the headset's menu** | Look under **Library > Unknown Sources**. If it isn't there either, install version 0.6 or newer, which has an icon, and restart the headset. **Open in headset** opens it from the PC. |
| **Virtual Desktop doesn't respond after opening the headset app** | It was running first. Press the Meta button and close Virtual Desktop. Then open Equipment QR Tracker, press **Start tracking**, and open Virtual Desktop again. If nothing reacts, restart the headset. |
| **The headset app is old** | Connect it by USB, press **Install app**, then **Start tracking** in the headset. |
| **`One camera`** | It still works, only less surely. In `tracker_log.txt`, the line that starts with `Quest:` says why the second one didn't open. |
| **`VR test or game is running` stays orange** | Normal until one of them runs in VR. If it stays, look in `log.txt`. |
| **An item isn't found** | More light, a plain background, hand off the item, 30 to 100 cm away, move your head a little. Check the size and which way up the model stands. |
| **The cutout sits on the wrong thing** | Look at the real item for a while. If it stays wrong, press Ctrl+Alt+E and drag it. |
| **The cutout is always off by the same amount** | Make `qr_settings.cfg` in the models folder with three numbers in cm: right, up, back. For 1 cm left and 2 cm up: `-1 2 0` |
| **The game stutters** | The search uses the processor until every item is found. Remove models of items that aren't on the desk. |

**Reporting a problem:** please add `log.txt` and `tracker_log.txt` to an [issue](https://github.com/vjekoslavdiklic/Alpha-Views-XRQR/issues).

`kit\QR extras\QRTracker.exe debug`, started without the window, also saves the last 15 camera pictures as `shot_*.bin` in the models folder. They stay on your PC. They show your room, so
don't share them without looking at them first.

## 11. Update, go back, uninstall

**Update:** close the game and Equipment Tracker, then:

```
cd C:\VR\Alpha-Views-XRQR
git pull
```

Press **Install app** again if the window says that the app is old. **Switch on** isn't needed again.

**Go back** to the last version with one camera: `git checkout slow-but-usable`. Return with `git checkout main`.

**Uninstall:** press **Switch off** under **Cutouts in VR games**, then delete the folder. Remove the app in the headset's settings. Your model files are in `%LOCALAPPDATA%\AlphaViewsXR`.

## 12. Without the window

The window only runs these programs. They still work alone:

| In `kit` | |
|---|---|
| `Alpha Views XR QR\Install.bat`, `Uninstall.bat` | Register or remove the OpenXR layer |
| `Alpha Views XR QR\AlphaViewsXRTest.exe` | VR test |
| `QR extras\Install Quest app.bat` | Installs the Quest app over USB |
| `QR extras\QRTracker.exe` | The tracker |
| `cutout-maker.html` | Turns STL files into model files, also for desk areas and QR codes |
| `Open models folder.bat` | Opens the folder for model files and logs |
