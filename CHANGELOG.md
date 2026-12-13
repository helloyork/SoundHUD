# Changelog

The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and versions follow [Semantic Versioning](https://semver.org/). Only changes people can notice are here; refactoring, tests and CI are not.

## Unreleased

Nothing has been released yet; everything below is new.

### Wheel

- Hold Win+Shift+Z to bring it up: I / J / K / L or the direction of the mouse chooses a sector, letting go does it, Esc cancels. The wheel doesn't take the focus. If a UAC prompt comes up, the screen locks or an administrator window comes to the front while the hotkey is held, the wheel goes away and does nothing.
- The centre shows the current output device and the master volume, and the scroll wheel changes the volume 1% at a time. If the volume or the output device changes elsewhere while the wheel is open, the centre follows. Sectors that are on are lit.
- Output device: letting go switches to the next one; scrolling on the sector picks one.
- Play/pause: shows whether letting go will play or pause, and what is playing. It controls the current player of Windows, or one that is chosen.
- Solo: only the app in front is heard, every other app is muted; choosing it again undoes it. Apps that were muted stay muted, and apps that start playing during Solo are muted too. When the app heard exits, Mixbar exits or you sign out of Windows, everything is as it was; if Mixbar ends unexpectedly, the next start puts it back.
- Mute app: mutes the app in front, and unmutes it the next time. While it is muted the sector says Unmute.
- Win+Shift+M: mutes the app in front without the wheel, and unmutes it the next time, with the same notice as the Mute app sector. `mute.hotkey` in `settings.json` changes it; with `none` Win+Shift+M stays with Windows (which restores minimized windows with it). The tip of the tray icon lists this hotkey.
- Hide widgets: hides all widgets, and shows them the next time. Hidden widgets stop completely, and stay hidden after a restart. While there are no widgets the sector says Add widget and opens the Widgets panel.
- Save replay: while the replay buffer is on, saves the last 30 seconds of sound as a WAV file in the `Mixbar` folder in Music. While it is off nothing is recorded, the sector says Off, and letting go opens its panel.
- Overlay and Sound history: open the overlay, or that panel directly.
- Timed mute: mutes the output device for 5 minutes to 2 hours, then unmutes it; scroll on the sector to choose how long, and choose it again to cancel. If another device becomes the default, that one is muted and the first gets its sound back. If you unmute the device elsewhere, the timer is over. When Mixbar exits or you sign out of Windows, the device is unmuted; if Mixbar ends unexpectedly, the next start unmutes it. Not on the wheel at first: add `mute.timed` to `wheel.sectors`.
- Sleep timer: after 5 minutes to 2 hours the volume falls to nothing in half a minute, what plays is paused, and the volume is put back to what it was. If something still plays after that, the device is muted until you unmute it. Turning the volume up while it falls cancels the timer. It goes by the clock, also while the computer sleeps, and goes on when Mixbar is started again. Not on the wheel at first: add `sleep.timer` to `wheel.sectors`.
- `wheel.sectors` in `settings.json` changes the sectors; Next and Previous (`media.next`, `media.previous`) can be chosen as well.

### Overlay and panels

- Win+Shift+X, the Overlay sector or a click on the tray icon opens the overlay; pressing it again, Esc or a click on an empty spot puts it away. The focus then goes back to the app it came from. `overlay.hotkey` in `settings.json` changes the hotkey, and `none` means no hotkey.
- The rail on the left has the panels in order of what they are for, each button with an icon and a name. Panels can be moved, resized and collapsed, and snap to the edges of the screen and to other panels. Open panels keep working after the overlay is put away; which panels are open, and where, is kept across restarts, separately for each size of screen.
- Choices that affect a whole panel are on its title bar. Buttons with only an icon, names that are cut short and exact values have tips.
- App volume: a mixer. A vertical fader for the master volume and one for each app, with the level shown in it. The app in front comes first, then those playing; while the pointer is on the panel the order stays. Under each fader are Mute and Solo, which start, move or end Solo. Scrolling on a fader changes it 1% at a time; with many apps the panel scrolls sideways.
- An app can have an output device of its own: select the button at the bottom of its strip in App volume. It is a faint speaker while the app follows the default device, and the icon of its device in the accent color while it has one. Windows keeps the choice (it is the one in its own volume mixer), so it holds after a restart of the app, too. While the device is disconnected, its icon is grey and the list says so.
- Output devices: a tile for each device, a click switches to it, and the current one is filled with the accent color. The button at the top right of a tile leaves the device out of the wheel's switching or brings it back. When calls use another device, that one has a phone.
- Below the tiles, Output devices has the format of the current device, such as 48 kHz, 24-bit, with a list of those it supports, and Exclusive mode: whether an app may use the device alone. Both are the settings Windows has for the device; a change made there shows here.
- Media: the cover, the title, play, pause, changing tracks and moving through the track. The player can be chosen on the title bar, and the wheel's media sectors follow.
- Timers: Timed mute and the Sleep timer side by side, with the time that is left large under a ring that empties. Choose how long with the buttons or by scrolling, from 5 minutes to 2 hours; Start starts it, and Cancel ends it and puts everything back. When the sleep timer had to mute the device, the panel says so, and Unmute unmutes it.
- Sound history: the last 60 seconds as tracks, one for each app, the one heard last at the top and marked with the accent color, with a button to mute it. It records only while the panel is open, and only loudness and times, no sound.
- Live sources: the apps playing now, the loudest first, the length of a bar showing how loud; those playing for more than 10 seconds are marked with the accent color and show for how long, with a button to mute them.
- Replay buffer: keeps the last stretch of sound and shows its waveform; Save last 30 s writes a WAV file. While it records, the line through the waveform has the accent color, in silence too; when it can't record, the reason is in the middle of the waveform and the button is grey. The source (System audio or one app) is chosen on the title bar. The line under the button shows only the latest outcome: that saving failed, and why; the sound from before the source changed, which a click saves for at least a minute; or the file saved last, which a click selects in File Explorer. It records while the panel is open, after a restart of Mixbar too; closing the panel stops it, and what wasn't saved is gone. `replay.folder` in `settings.json` chooses the folder.
- Rules: six things Mixbar does by itself, each with a switch and off at first. A rule that is on waits for something to happen and uses no processor time until then.
- Volume limit: the output device gets no louder than the percentage chosen, whoever turns it up. Each device has a limit of its own; the panel shows that of the current one. If an app turns the volume up again and again, a notice says so.
- Volume key notice: the volume keys show a notice of Mixbar's at the bottom of the screen, with the device, a bar and the percentage, in place of the one Windows has. A press changes the volume by 2%, with Shift by 1%. While Mixbar isn't running or doesn't answer, the keys work as without it.
- Keep app volumes: an app starts at the volume it was last set to, also when it sets itself to 100%, and after an update that moved it to another folder. An app that insists is left alone after three times.
- New app volume: an app heard for the first time starts at this volume, from its first sound. Apps Windows has heard before are not new.
- Pause when headphones are unplugged: pauses what plays, when the headphones in use are unplugged or disconnect. Switching to another device pauses nothing, and nothing starts again when they are back.
- App notification sounds: a list of the apps that send notifications, each with a switch. It is the one Windows has in Settings > System > Notifications, so it holds without Mixbar as well; the notification is still shown.
- Settings: the gear at the bottom of the rail. Overlay background is Dim (the default) or Blur, at once, also while the overlay is shown. Windows draws the blur all the time the overlay is shown, and stops when it is put away; without a discrete GPU you are asked before it is chosen. `overlay.background` in `settings.json` (`dim` or `blur`) chooses it too. Replay buffer length is 15 seconds, 30 seconds, 1 minute or 2 minutes; a replay buffer that records goes on with the new length at once and keeps what it holds. `replay.seconds` in `settings.json` (5 to 300) chooses it too.

### Widgets

- Waveform: what is playing, as a waveform above other windows, out of the way of the mouse and never taking the focus. The source is System audio or one app; the style is Line, Filled or Bars; the color, thickness, smoothing and opacity can be changed. It fades out in silence. The sound is only shown, never kept.
- Countdown: how long the device stays muted, and how long it is to the end of the sleep timer, large enough to read from across the room, over bright and dark pictures. It is there while a timer runs and fades away when it ends; while the overlay is open it shows an example, so it can be moved.
- The Widgets panel: a tile for each widget, in its own style. Select + to add a waveform or a countdown, and a tile to open its settings, as many as you like; the switch on the title bar shows or hides all widgets. While the overlay is open, widgets can be dragged, and their edges resize them. Where they are is kept for each arrangement of displays.
- Each widget can be set to Hide in full screen or Hide from screen capture (screenshots don't show it either); both are off by default.

### Installation

- The installer `MixbarSetup.exe`: one file, one for x64 and one for ARM64. Select Install and answer Yes when Windows asks for administrator permission; if you don't, the window stays and says Administrator permission required. It installs to `%ProgramFiles%\Mixbar`, Mixbar appears in the Start menu and in Settings > Apps, and Start Mixbar starts it at the end.
- Once installed, Mixbar runs with administrator rights and without a prompt: at sign-in, and when started from the Start menu too. Its hotkeys work while an app that runs as administrator is in front. It reads and writes its settings, its log and saved replays without those rights, so only on this computer and where you can without administrator permission.
- Start at sign-in: changed in the setup window or in the tray icon's menu; on by default.
- Update: run the installer of the new version and select Update. A running Mixbar exits and starts again; settings, layouts and Start at sign-in stay as they are.
- Uninstall: in Settings > Apps, which asks for administrator permission first; after Yes, select Uninstall in the setup window. No files are left behind. `%LOCALAPPDATA%\Mixbar` is removed only with Also remove settings and layouts selected, and saved replays are never removed.
- Mixbar's icon is five bars of a waveform with the middle one lit. `mixbar.exe` and the installer have it in colour, and the Start menu and Settings > Apps show it. In the notification area it is white on a dark taskbar and black on a light one, and changes as soon as the Windows mode does.

### Other

- Mixbar speaks English and Simplified Chinese: every word of the wheel, the overlay, the notices, the tray, the widgets and the installer. It follows the Windows display language (Chinese for Chinese of any kind, English otherwise); Language / 语言 in the Settings panel, or `language` in `settings.json` (`auto`, `en` or `zh-CN`), chooses another, at once. The installer follows the Windows display language.
- Open source under the Mozilla Public License 2.0.
- Starting Mixbar while it already runs shows nothing, no longer "Mixbar is already running".
- Notices: after muting, Solo, switching the output device or saving a replay, a line at the bottom of the screen shows the outcome, then goes away. They never take the focus and are out of the way of the mouse.
- Solo is the letter S on the wheel, in App volume and on notices, as on mixing desks and in audio software; the headphones icon stands only for headphones.
- With the processor fully busy, the wheel, the overlay and the notices still come at once.
- Mixbar starts with an error in `settings.json`: the settings before the error apply, and a notice says on which line it is; an invalid sector or hotkey gets a notice too. Before Mixbar writes the file, a version with an error, or one edited by hand while Mixbar ran, is kept as `settings.json.bak`. When the disk is full or there is no permission to write, a notice says that the settings or the layout couldn't be saved.
