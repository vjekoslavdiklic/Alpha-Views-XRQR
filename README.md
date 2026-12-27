# Alpha Views XR – equipment tracking

**Your real joystick, mouse and controls inside the VR cockpit, found automatically from their 3D scans. No QR codes, no markers.**

[![Build](https://github.com/vjekoslavdiklic/Alpha-Views-XRQR/actions/workflows/qr-kit.yml/badge.svg?branch=main)](https://github.com/vjekoslavdiklic/Alpha-Views-XRQR/actions/workflows/qr-kit.yml)
[![License: GPL-3.0](https://img.shields.io/badge/license-GPL--3.0-blue.svg)](LICENSE)
![Platform](https://img.shields.io/badge/platform-Windows%2010%20%7C%2011-0078d4)
![Headset](https://img.shields.io/badge/headset-Meta%20Quest%203-1c1e20)

![Demo: the cutouts stay on the real joystick and mouse while the head moves](docs/images/tracking/demo.gif)
<p align="center"><em>Recorded on a Quest 3 in the VR test scene. The spinning cube is virtual, the joystick and the mouse are real. Each cutout is found from the item's STL file and stays on it while the head moves.</em></p>

![A real joystick and mouse shown inside a Microsoft Flight Simulator cockpit](docs/images/tracking/msfs-cutouts.jpg)
<p align="center"><em>Microsoft Flight Simulator 2020 on a Quest 3. The joystick and the mouse are the real ones, seen through the headset's cameras.</em></p>

In VR you can't see your own hardware. This project cuts openings into the game exactly where your equipment is, in its exact shape, so the
headset's passthrough shows the real thing. The headset's cameras look for each item by the outline of its 3D model, and the opening stays on it.

It is a fork of [GmoLargey's Alpha Views XR](https://github.com/GmoLargey/Alpha-Views-XR), an OpenXR layer that shows passthrough inside PC VR games.

**[Install on Windows](docs/INSTALL-WINDOWS.md)** · **[Developer notes](docs/DEVELOPER-NOTES.md)** · **[Original features](docs/ALPHA-VIEWS-XR.md)**

> [!NOTE]
> **Requires a Meta Quest 3, Virtual Desktop (headset app and PC Streamer), and once a Meta developer account.** Details: [What you need](#what-you-need).
>
> This is a working prototype, made and tested with one headset, one PC and two items. Expect rough edges, and see [Known limits](#known-limits).

## What it does

- **Finds items by shape.** Give it an STL or OBJ of your joystick, throttle or mouse. Up to eight items, each tracked on its own.
- **Any rotation.** An item can be turned any way on the desk and can lean up to about 20°.
- **Uses both front cameras.** One place has to fit both pictures, which gives distance and rejects look-alikes.
- **Stays put.** Look away, cover an item with your hand or recentre the view: the cutout stays on the real item.
- **Follows moves.** Pick an item up and put it down elsewhere, and its cutout catches up within seconds.
- **Works without the search too.** Place cutouts by hand once, or use printed QR codes.
- **Stays private.** Pictures go only from your headset to your own PC and aren't saved unless you ask for it.

## How it works

```mermaid
flowchart LR
    M["Equipment Tracker<br/>(your STL files)"] -- "placed_1.eqp" --> T
    M -- "placed_1.eqp" --> L
    subgraph Quest 3
      A["Quest app<br/>both front cameras"]
      P["Passthrough"]
    end
    subgraph Windows PC
      T["QRTracker.exe<br/>shape search"] -- "where the items are" --> L["OpenXR layer<br/>in the game"]
      L -- "where the head is" --> T
    end
    A -- "small grey pictures<br/>over Wi-Fi" --> T
    L -- "game picture with<br/>green cutouts" --> V["Virtual Desktop"]
    V -- "green becomes<br/>passthrough" --> P
```

## Equipment Tracker: one window for everything

![Equipment Tracker: models, setup, tracker, VR test and live checks in one window](docs/images/tracking/equipment-tracker.png)

`kit\Equipment Tracker.exe` is the program you use on the PC. It needs no installation. The picture shows a simulated desk with the real scans.

> [!IMPORTANT]
> Equipment Tracker works only together with a **Meta Quest 3** and **Virtual Desktop**: the paid app on the headset and the Streamer program on the PC.
> It can't show anything in VR by itself. See [What you need](#what-you-need).

| Part of the window | What it does |
|---|---|
| **Bar at the top** | Always shows the next step, and turns green when everything is found |
| **My equipment** | Adds STL and OBJ files, shows them in 3D, and sets name, size, margin and which way up they stand. Up to eight items. |
| **Cutouts in VR games** | Switches the cutouts on or off for all OpenXR games. Windows asks for permission. |
| **Headset app** | Installs the app on the Quest and opens it there, over USB |
| **Tracker** | Finds your equipment in the headset's camera pictures. Leave it running while you fly. |
| **VR test** | A simple VR scene to try the cutouts without your simulator |
| **Does it work?** | Live checks: headset connected, pictures arriving, VR running, items found |
| **Messages** | What happened, ready to copy into a problem report |

### What the cameras see

![Outlines found in the pictures of both cameras](docs/images/tracking/two-cameras.jpg)
<p align="center"><em>One place in the room must fit both pictures. Simulated test scene with the real scans.</em></p>

## What you need

| | Needed for | |
|---|---|---|
| **Meta Quest 3** | Always | Other Quest models aren't tested. Quest 2 and Quest Pro don't work, because apps can't use their colour cameras. |
| **[Virtual Desktop](https://www.vrdesktop.net) on the headset** | Always | Paid app from the Meta store |
| **Virtual Desktop Streamer on the PC** | Always | Must be installed and running, with **VDXR** as OpenXR runtime and [green passthrough](docs/INSTALL-WINDOWS.md#5-set-up-virtual-desktop) set up |
| **Windows 10 or 11 PC**, 64-bit | Always | Fast enough for your VR game |
| **OpenXR game** | Always | Tested with Microsoft Flight Simulator 2020 |
| **Same network** for PC and headset | Always | PC by cable and 5 GHz Wi-Fi or better for the headset |
| **STL or OBJ file** of each item | Always | In its real size, for example from a 3D scanner |
| **Meta developer account** | Installing the headset app | Free. See below. |
| **Meta Horizon app on your phone** | Installing the headset app | To switch on developer mode |
| **`adb`** | Installing the headset app, and *Open in headset* | Comes with Meta's Developer Hub. See below. |
| **USB data cable** | Installing the headset app, and *Open in headset* | A cable that only charges doesn't work |

### Do I need Meta's Developer Hub and an account?

**Developer account: yes.** The headset app isn't in the Meta store, and a Quest accepts such apps only in developer mode. For that, Meta asks for:

1. a Meta account that is registered as a developer and belongs to an organization, which you can create yourself in the [Developer Dashboard](https://developers.meta.com/horizon/manage/)
2. verification, by a mobile number or a payment method
3. an age of at least 18
4. **Developer mode** switched on in the Meta Horizon phone app, under your headset's settings, with that same account

**Developer Hub: recommended, not required.** Equipment Tracker uses only one small program from it, `adb`.

| Way to get `adb` | |
|---|---|
| [Meta Quest Developer Hub](https://developers.meta.com/horizon/downloads/package/oculus-developer-hub-win/) (new name: Meta VR Developer Hub) | Easiest. Equipment Tracker finds it by itself. The hub asks you to log in with your developer account to use its own functions. |
| SideQuest, or Android Studio's SDK | Found by itself too |
| [Android platform tools](https://developer.android.com/tools/releases/platform-tools) | Unzip them and show Equipment Tracker where `adb.exe` is |

If Windows doesn't see the headset, also install Meta's [ADB driver](https://developers.meta.com/horizon/downloads/package/oculus-adb-drivers/).

**When you fly,** you don't need the Developer Hub to be open. If you start the headset app in the headset itself (**Library > Unknown Sources**), you don't need `adb` or the cable either.

## Quick start

Check [What you need](#what-you-need) first. Then get the files:

```
git clone https://github.com/vjekoslavdiklic/Alpha-Views-XRQR.git C:\VR\Alpha-Views-XRQR
```

Then open **`kit\Equipment Tracker.exe`** and follow the bar at the top. It leads you through seven steps:

1. **Switch on** the cutouts for VR games.
2. **Add** the STL or OBJ files of your equipment.
3. **Install** the headset app over USB.
4. **Start** the tracker.
5. Press **Open in headset**, then **Start tracking** in the headset.
6. Open Virtual Desktop and connect. Then start the VR test, or your simulator in VR.
7. **Look** at your equipment until it is found.

> [!WARNING]
> **Start the headset app before Virtual Desktop.** If Virtual Desktop is already running when you open Equipment QR Tracker in the headset, you can lose control
> and Virtual Desktop stops responding. The right order every time:
>
> 1. On the PC, press **Start tracker** in Equipment Tracker.
> 2. In the headset, open **Equipment QR Tracker** and press **Start tracking**.
> 3. Open **Virtual Desktop** and connect.
> 4. Start the VR test or MSFS.

Ready-made programs are in `kit`, so nothing needs building. The **[Windows guide](docs/INSTALL-WINDOWS.md)** explains every step, with tests and fixes for common problems.

## Tested with

| | |
|---|---|
| Headset | Meta Quest 3 |
| Streaming | Virtual Desktop over Wi-Fi, OpenXR runtime VirtualDesktopXR 1.1.0, passthrough by green colour key |
| PC | Windows laptop (64-bit), Intel Core i7-9750H, 16 GB RAM, NVIDIA GeForce GTX 1660 Ti Mobile |
| Game | Microsoft Flight Simulator 2020 (Aerosoft boxed edition, installed through the Microsoft Store), Direct3D 11 |
| Items | Logitech G300s mouse, Logitech WingMan Attack 2 joystick |
| 3D scans | Creality Raptor scanner, exported as STL |

Results from a session in MSFS with both cameras (27 December 2026):

| | |
|---|---|
| Pictures while playing | about 7 a second from each camera |
| One search round | 0.8 s on average |
| First find after tracking started | mouse about 20 s, joystick about 30 s |
| Difference between a one- and a two-camera fit | 2 to 9 mm |

Not tested: Quest 3S and other headsets, other games, Windows 10, AMD graphics cards.

## Known limits

- **Light and background matter.** A dark item in front of dark clutter is hard to find. More light helps most.
- **Joystick on your lap:** unreliable. Items standing on a desk work best.
- **Fast movement isn't followed smoothly.** The cutout catches up when the item rests.
- **Quick head turns** can shift a cutout for a few seconds until the item is seen again.
- **Lookalikes:** a similar dark shape can be mistaken for the item at first. It corrects itself when the real one fits better.
- **Direct3D 11 and Vulkan** games only (Direct3D 12 is experimental), as in the original project.

> [!WARNING]
> Cutouts can be in the wrong place or missing at any time. Don't rely on them for your safety, and keep your play area clear. Some online games
> and anti-cheat systems don't allow programs that change what a game shows.

## Documentation

| | |
|---|---|
| [Install on Windows](docs/INSTALL-WINDOWS.md) | Requirements, installing, setting up, testing, troubleshooting |
| [Developer notes](docs/DEVELOPER-NOTES.md) | How it works inside, what was tried and measured, file formats, building, tests |
| [Original README](docs/ALPHA-VIEWS-XR.md) | Windows, gestures, depth boxes, Linux and building from source |
| [QR code kit](kit/QR%20extras/README-QR.txt) | Tracking with printed codes instead of shapes |

## Credits and licence

- [Alpha Views XR](https://github.com/GmoLargey/Alpha-Views-XR) by GmoLargey: the OpenXR layer that this is built on. This fork is a modified version (changed since
  26 December 2026) and not an official release, so
  please report its problems [here](https://github.com/vjekoslavdiklic/Alpha-Views-XRQR/issues) and not to GmoLargey.
- [ZXing](https://github.com/zxing/zxing) (Apache-2.0) reads QR codes in the Quest app. [stb_image](https://github.com/nothings/stb) (public domain) decodes pictures in QRTracker.
- The equipment tracking was developed with Claude, Anthropic's AI model.

Licensed under the [GNU General Public License v3.0](LICENSE). Not affiliated with Meta, Microsoft, Logitech, Creality or Virtual Desktop.
