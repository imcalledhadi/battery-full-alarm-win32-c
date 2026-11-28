# BatteryFullAlarm - Windows Battery Charge Alert Utility (Win32 C) 🔋

A lightweight **native Windows desktop utility** written in **C (Win32 API)** that monitors battery charge status and triggers an alarm when the battery reaches full charge, packaged with an **NSIS installer** (`installer.nsi`).

## ✨ Features

- **Native Win32 C Implementation:** Minimal memory & CPU footprint (`main.c`, `app.rc`, `app.manifest`).
- **Automated Build & Installer:** One-step compilation (`build.bat`) and Windows installer script (`installer.nsi`).

## 🛠️ Software & Build Environment

- **App Version:** `1.5.0`
- **Compiler:** **MinGW GCC** (`windres` + `gcc -O2 -mwindows -D_WIN32_WINNT=0x0601`)
- **Target OS:** Windows 7+ (`0x0601`, Unicode)
- **Installer:** **NSIS** (`makensis` with `MUI2.nsh`)

## 🚀 Build

Run `build.bat` from a Windows C compiler environment (MinGW/MSVC) to compile `main.c` and resources (`app.rc`).

## 🖼️ Screenshots

| Main Window | Settings / Alert |
| :---: | :---: |
| ![Main](screenshots/Screenshot%202026-11-28%20195602.png) | ![Settings](screenshots/Screenshot%202026-11-28%20195611.png) |

## 👤 Author

- **Muhammad Abdul Hadi** - [Portfolio](https://abdulhadi-portfolio.web.app/) · [GitHub](https://github.com/imcalledhadi) · [LinkedIn](https://www.linkedin.com/in/imcalledhadi/)
