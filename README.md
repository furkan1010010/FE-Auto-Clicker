# FE Auto Clicker

A lightweight, single-file native Windows auto clicker written in C++ with the Win32 API. No installer, no runtime, no dependencies.


<img width="508" height="442" alt="resim" src="https://github.com/user-attachments/assets/53a71f55-3510-4e0a-9eea-615a9c668463" />




## Features

- **Three modes**
  - **Normal Click:** clicks repeatedly at your chosen delay until stopped.
  - **Loop Macro:** clicks for an Active period, pauses for a Wait period, then repeats.
  - **Hold Mode:** holds a mouse button or key down, for a set time or indefinitely.
- **Actions:** left click, right click, or any keyboard key.
- **Flexible speed:** set the delay in minutes / seconds / milliseconds, or use Clicks Per Second (CPS).
- **Click position:** click at the cursor, or at fixed X/Y coordinates (with a "Pick Coordinates" button).
- **Global hotkey:** start and stop from anywhere (default `F8`).
- **Auto stop:** stop after a set number of seconds or an exact number of clicks.
- **Safety Mode:** caps speed at 100 CPS / 10 ms delay, and asks before you go above it.
- **Polling Rate (1-5):** trade CPU use against click timing accuracy.
- **Dark and light themes.**
- **Settings are saved automatically.**

## Download

Get the latest `FEAutoClicker.exe` from the [Releases](../../releases) page. No installation needed, just run it.

## Usage

1. Choose a mode and set your click speed.
2. Choose the action (left click, right click, or a key).
3. Set a hotkey (click the Hotkey box, then press the key you want).
4. Press the hotkey or the **START** button to begin, and again to stop.

Click the **?** button in the app for a full explanation of every option.

## Requirements

- Windows 10 or 11 (64-bit recommended)
- Not available for macOS or Linux (may be later)

## Building from source

**MSVC** (run from the x64 Native Tools Command Prompt):

```
cl /std:c++17 /EHsc /utf-8 /D_CRT_SECURE_NO_WARNINGS FEAutoClicker.cpp /link /SUBSYSTEM:WINDOWS user32.lib gdi32.lib winmm.lib uxtheme.lib
```

**MinGW:**

```
g++ -std=c++17 -O2 FEAutoClicker.cpp -o FEAutoClicker.exe -mwindows -static -luser32 -lgdi32 -lwinmm -luxtheme
```

**Optional icon:** add `app_icon.ico` to your resource (`.rc`) file with ID `101`, or place `app_icon.ico` next to the exe.

## Configuration

Settings are stored in `%APPDATA%\FEAutoClicker\config.json`. Delete this file to reset everything to defaults.

## Antivirus note

Some antivirus programs may flag auto clickers because they use global keyboard hooks and simulated input (`SendInput`). This is a false positive. The full source code is in this repository so you can read it and build the exe yourself.

## Disclaimer

Use this tool responsibly. Some games and services prohibit auto clickers, and using one may get your account banned. You are responsible for how you use it.

## License

Licensed under the [GNU General Public License v3.0](LICENSE).
Copyright (C) 2026 furkan1010010
