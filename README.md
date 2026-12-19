![SoundHUD: every sound on Windows, one hotkey away](docs/banner.png)

# SoundHUD

[简体中文](README.zh-CN.md)

A Game Bar for sound on Windows. Hold a hotkey to bring up the wheel, point in a direction and let go: switch the output device, mute the app in front, hear only that app, or save the last 30 seconds of sound. The overlay has the finer controls, and a waveform, what is playing or a countdown can stay on the screen. Idle, it uses no processor time.

For 64-bit Windows 11 and Windows 10 version 2004 or later, x64 and ARM64. In English or Simplified Chinese: the language Windows is displayed in, or the one chosen in Settings. [Download](https://github.com/helloyork/SoundHUD/releases/latest)

## Features

- **Wheel**: hold Win+Shift+Z to bring it up. Switch the output device, play/pause, Solo, mute the app in front, hide widgets, save a replay, mute the microphone, open Sound history; letting go of the hotkey does it. Scroll while holding the hotkey to change the master volume. Every sector can be given another function, up to eight of them, in a panel that shows the wheel. Win+Shift+M mutes the app in front without the wheel.
- **Overlay**: open it with Win+Shift+X or a click on the tray icon. App volume with an output device for each app, Output devices, Media, Microphone, Timers, Scenes, Sound history, Live sources, Audio paths, Replay buffer, App recorder, Widgets, Rules, Wheel and Settings: every panel can be moved, resized and collapsed, and keeps working after the overlay is put away.
- **A/B**: two groups of apps take turns. With the music in A and a video in B, one press goes from the one to the other, and both go on playing.
- **Microphone**: mute it for every app at once, hold a key to talk, hear how you sound before a call, record a voice memo.
- **Timers**: mute the sound for a while, or let it fade out and pause the players after a time you set.
- **Widgets**: what is playing or the microphone, as a waveform, a spectrum, an oscilloscope or a level meter, the cover and title of the piece, the output device and its volume, the time left on a timer, or whether others can hear you, above other windows, out of the way of the mouse. A style can be kept as a preset, and copied as a line of text for somebody else.
- **Scenes**: the devices, the volumes and the microphone as you want them for a meeting, a game or the night, turned on with one click; another one brings back what was there before.
- **Rules**: a volume limit for each output device, apps that keep their volume, a volume for new apps, a pause when headphones are unplugged. All off at first.

SoundHUD never switches devices or mutes apps by itself.

How to use it: [the wheel and the hotkeys](docs/wheel.md), [the overlay, panels and widgets](docs/overlay.md), [the settings file](docs/settings.md).

## Install

Download `SoundHUD-Setup-…-x64.exe` from [Releases](https://github.com/helloyork/SoundHUD/releases/latest), or `SoundHUD-Setup-…-arm64.exe` for a PC with an ARM processor. Run it, select **Install**, answer **Yes** when Windows asks for administrator permission, then select **Start SoundHUD**. SoundHUD has no main window, only an icon in the notification area at the right of the taskbar. To exit, right-click the icon and select **Exit**.

- The installer isn't signed yet, so Windows may say **Windows protected your PC**: select **More info**, then **Run anyway**. The administrator prompt shows an unknown publisher for the same reason.
- The files go to `%ProgramFiles%\SoundHUD`; SoundHUD appears in the Start menu and in Settings > Apps.
- Once installed, SoundHUD starts at sign-in with administrator rights and without a prompt, so its hotkeys work while an app that runs as administrator is in front. To keep it from starting with Windows, clear **Start at sign-in** in the tray icon's menu.
- Update: run the installer of the new version and select **Update**. Settings and layouts stay as they are.
- Uninstall: in Settings > Apps. `%LOCALAPPDATA%\SoundHUD` is removed only with **Also remove settings and layouts** selected; saved replays are never removed.

`soundhud.exe` also runs without being installed, but then without administrator rights and without starting with Windows.

## Build

Needs the C++ build tools of Visual Studio 2022 or later (with the Windows SDK) and CMake 3.25 or later, nothing else.

```
cmake --preset x64
cmake --build build\x64 --config Release
build\x64\bin\Release\soundhud_tests.exe
```

This makes `build\x64\bin\Release\soundhud.exe` and the installer `SoundHUDSetup.exe` that contains it; for ARM64, `cmake --preset arm64`. To take part, see [CONTRIBUTING.md](CONTRIBUTING.md); what changed in each version is in [CHANGELOG.md](CHANGELOG.md).

## License

[Mozilla Public License 2.0](LICENSE)
