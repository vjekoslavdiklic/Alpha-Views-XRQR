# Equipment tracking: source

| Folder | Part |
|---|---|
| `pc/` | `QRTracker.exe`: finds items by shape in the headset's pictures |
| `quest-app/` | Android app that sends the pictures, and reads QR codes |
| `gui/` | `Equipment Tracker.exe`: the window that runs everything |
| `cutout-maker/` | Web page that turns STL or OBJ files into model files |
| `tests/`, `dev/` | Simulators and the whole-chain test |
| `../qr_track.h` | The part inside the OpenXR layer |

- **Use it:** [Windows guide](../docs/INSTALL-WINDOWS.md)
- **Change it:** [Developer notes](../docs/DEVELOPER-NOTES.md)
- **Track with QR codes:** [KIT-README.txt](KIT-README.txt)

The Quest app uses [ZXing](https://github.com/zxing/zxing) 3.5.3 (Apache-2.0). Everything here is GPL-3.0, like Alpha Views XR.
