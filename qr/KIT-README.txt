EQUIPMENT QR KIT - first test version
=====================================
Cutouts that find your equipment by QR code and take their shape from your 3D models.
Tested only with a simulated camera and headset, not yet on a real Quest 3 or in MSFS.

START WITH ONE ITEM AND ONE CODE.

A. MAKE THE MODEL FILE (PC)
 1. Open cutout-maker.html in Chrome or Edge. Add your STL.
 2. Check "Real size". If it is wrong, change the model units. Set the up axis.
 3. Choose code number 1 and its size (80 mm is a good start).
 4. Press "Place the code on the model", then click where the sticker will be.
    Pick a flat spot that faces you.
 5. Press "Print codes". Print at 100% / Actual size. Measure the black part: it must
    match the size you chose. Stick it on flat, text at the bottom, exactly where you clicked.
 6. Press "Save tracked model". Move equipment_1.eqp into %LOCALAPPDATA%\AlphaViewsXR
    (paste that into the File Explorer address bar).

B. INSTALL ON THE PC
 1. Uninstall the normal Alpha Views XR in Settings > Apps. Your windows are kept.
 2. Put this whole folder somewhere permanent, such as C:\VR\Equipment-QR-Kit.
 3. Run "Alpha Views XR QR\Install.bat". Windows may warn, because the files are not signed.

C. INSTALL ON THE QUEST
 1. Turn on Developer Mode: Meta Horizon phone app > your headset > Headset settings.
 2. Install Meta Quest Developer Hub on the PC, connect the Quest by USB, and drag
    EquipmentQRTracker.apk onto your device in it. USB is only needed for this step.

D. EVERY FLIGHT
 1. Run QRTracker.exe on the PC. If Windows asks, allow private networks.
 2. In the headset: Library > Unknown Sources > Equipment QR Tracker > Start tracking.
    Allow the camera. Wait for "Connected to the PC", and look at the code: it should say
    "Codes in view now: 1".
 3. Open Virtual Desktop, connect, start MSFS and press Ctrl+Tab.
 4. Look at the code and hold your head still for a second. The cutout appears, and
    updates whenever you look at the code with your head nearly still.
 5. After flying, press Stop tracking. The camera uses battery.

IF IT DOESN'T WORK
 - App says "Looking for the PC": same network as the PC? QRTracker.exe open and allowed in
   the firewall? If so, type the PC's address into the app.
 - Code never in view: more light, no glare, closer than about 80 cm, less than about 60
   degrees from the side. The whole code and its white border must show.
 - Code seen but no cutout: look in %LOCALAPPDATA%\AlphaViewsXR\log.txt for lines with "QR".
   No log from today can mean the simulator uses its own copy of that folder:
   %LOCALAPPDATA%\Packages\Microsoft.FlightSimulator_8wekyb3d8bbwe\LocalCache\Local\AlphaViewsXR
 - Cutout always off by the same amount: make qr_settings.cfg in the AlphaViewsXR folder with
   three numbers in cm: right, up, back. Example, 1 cm left and 2 cm up:  -1 2 0
 - To go back: run "Alpha Views XR QR\Uninstall.bat" and install the normal version again.

LICENCES
 Alpha Views XR is by GmoLargey, https://github.com/GmoLargey/Alpha-Views-XR, GPL-3.0. This is a
 modified version (1.8.1-qr4, 26 December 2026), not an official release. Please don't report its
 problems to GmoLargey. The Quest app and QRTracker are also GPL-3.0.
 Source and list of changes: https://github.com/vjekoslavdiklic/Alpha-Views-XRQR
 No warranty: keep your play area clear.
 The Quest app includes ZXing 3.5.3, Apache License 2.0, https://github.com/zxing/zxing.
