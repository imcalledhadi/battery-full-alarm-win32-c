@echo off
windres -I. app.rc -O coff -o app.res.o || exit /b 1
gcc -O2 -s -mwindows -static -static-libgcc -D_WIN32_WINNT=0x0601 -DWINVER=0x0601 -DUNICODE -D_UNICODE -Wl,--major-os-version=6,--minor-os-version=1,--major-subsystem-version=6,--minor-subsystem-version=1 main.c app.res.o -o BatteryFullAlarm.exe -lcomctl32 -lcomdlg32 -lwinmm -lshell32 -luser32 -lgdi32 -ladvapi32 -lmsimg32 -luxtheme -ldwmapi -lm || exit /b 1
makensis installer.nsi || exit /b 1
echo Done: BatteryFullAlarm_Setup.exe
