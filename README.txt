Battery Full Alarm - source (v1.5.0)

FILES
main.c          all app code (Win32, C)
app.rc          resources: icon, manifest, version info, Add/Edit alarm dialog
ids.h           dialog control IDs shared by main.c and app.rc
app.manifest    visual styles, Windows 7 to 11 compatibility, DPI awareness
app.ico         app icon
installer.nsi   NSIS installer script (Control Panel entry, shortcuts, uninstaller)
build.bat       builds the exe and the installer

TOOLS NEEDED (both free)
1. MinGW-w64 32-bit (i686), e.g. MSYS2 "mingw32" shell or WinLibs i686. gcc and windres must be on PATH.
2. NSIS 3.x (makensis must be on PATH)

BUILD
Open a command prompt in this folder and run: build.bat
Output: BatteryFullAlarm_Setup.exe

BEHAVIOR NOTES
The installer adds an all-users auto-start entry (HKLM Run key) that runs: BatteryFullAlarm.exe /background
At startup, any enabled alarm whose level is at or below the current charge rings immediately.
/background starts the app in the tray with no window. Alarms still ring. Opening the app from its shortcut shows the window.
The 100% alarm needs 3 clicks on STOP ALARM (or unplugging the charger). All other alarms stop on 1 click.
The UI follows the Windows dark or light app mode (Windows 10 version 1903 and later).

EDITING WITH ANTIGRAVITY
Open this folder as the project, describe the change, then run build.bat.
When changing the version, update it in app.rc, app.manifest and installer.nsi.

v1.5.0: reads battery level/charger via Windows power notifications when Windows reports "unknown" right after boot. Log: %LOCALAPPDATA%\BatteryFullAlarm\log.txt
