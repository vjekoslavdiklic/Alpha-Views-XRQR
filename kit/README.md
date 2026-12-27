# Ready to run (Windows)

Everything here is built already. **[The Windows guide](../docs/INSTALL-WINDOWS.md) explains each step**, with tests and fixes. In short:

**Once**

1. Run `Alpha Views XR QR\Install.bat`. Don't move the folder afterwards.
2. Connect the Quest by USB, allow USB debugging and run `QR extras\Install Quest app.bat`.
3. Open `cutout-maker.html`, add your STL, choose **Shape or hand 1** and save. Move `placed_1.eqp` into the folder that `Open models folder.bat` opens.

**Every time**

1. Run `QR extras\QRTracker.exe`.
2. In the headset: Library > Unknown Sources > Equipment QR Tracker > **Start tracking**.
3. Connect Virtual Desktop and start MSFS, or `Alpha Views XR QR\AlphaViewsXRTest.exe` to try it without the game.
4. Look at each item from 30 to 100 cm and move your head a little.

| Keys | |
|---|---|
| Ctrl+Alt+E | Edit mode on or off |
| Ctrl+Alt+H | Cutouts back in front of you |
| Ctrl+Alt+C | Next cutout colour |
| Ctrl+Alt+P | All cutouts on or off |
| 3, R, Esc | In the test scene: blue background, recentre, quit |

Versions in this folder: layer 1.8.1-qr9, QRTracker 0.14, Quest app 0.5.

**Update:** close everything, then `git pull`. Run `Install Quest app.bat` again if QRTracker says that the app is old.

Tracking with printed QR codes instead: [README-QR.txt](QR%20extras/README-QR.txt).
