# The settings file

Most settings are changed in the panels. These are in `%LOCALAPPDATA%\SoundHUD\settings.json`, which is made when there is none, with only what differs from the defaults. **Exit SoundHUD before editing it**: SoundHUD reads it only when it starts.

```json
{
  "language": "en",
  "wheel": { "sectors": ["output", "media.previous", "media.play_pause", "media.next", "solo", "overlay"] },
  "overlay": { "hotkey": "ctrl+alt+m" },
  "replay": { "seconds": 60, "folder": "D:\\Recordings" }
}
```

| Key | What it holds | Default |
| --- | --- | --- |
| `language` | The language of the interface: `auto` (Chinese when Windows is displayed in Chinese of any kind, English otherwise), `en` or `zh-CN`. Changed in the Settings panel, at once | `auto` |
| `wheel.sectors` | The sectors of the wheel, clockwise from the top, at most 8; changed in [the Wheel panel](wheel.md#arranging-the-wheel): `output`, `media.play_pause`, `media.next`, `media.previous`, `solo`, `ab`, `mute.foreground`, `widgets`, `replay.save`, `overlay`, `who`, `mic.mute`, `mic.test`, `input`, `memo`, `record`, `mute.timed`, `sleep.timer`, `scene`, and `scene.` with the `id` of [a scene](#scenes) | The 8 in [the wheel and the hotkeys](wheel.md#sectors) |
| `overlay.hotkey` | The overlay's hotkey: `ctrl`, `alt`, `shift`, `win` and a letter, a digit or F1 to F24; `none` for no hotkey | `win+shift+x` |
| `mute.hotkey` | The hotkey that mutes the app in front, written like `overlay.hotkey`; with `none` there is no hotkey and Win+Shift+M goes back to Windows (which restores minimized windows with it) | `win+shift+m` |
| `ab.hotkey` | The hotkey that switches between the two groups of [A/B](wheel.md#ab), written like `overlay.hotkey` | None |
| `ab.a`, `ab.b` | The apps in the two groups, each with its `name` and `path`, or `"system": true` in place of `path` for the system sounds; changed in the App volume panel | None |
| `overlay.background` | The overlay's background: `dim` or `blur`; changed in the Settings panel. With the look `glass` it is always blurred, and this stays as it is | `dim` |
| `overlay.look` | The [look of the panels](overlay.md#the-look-of-the-panels): `layers`, `glass` or `tinted`; changed in the Settings panel. Any other name is `layers` | `layers` |
| `output.skip` | Output devices left out of the wheel's switching; changed in the Output devices panel | None |
| `input.skip` | Microphones that the Input sector leaves out, by their ids as in `output.skip` | None |
| `mic.pushToTalk` | The key for push to talk, such as `rctrl`, `capslock` or `f13`; empty for none. Changed in the Settings panel, at once. The volume keys can't be chosen | None |
| `media.player` | The player the wheel controls; changed in the Media panel | The current player of Windows |
| `replay.seconds` | How long the replay buffer is, 5 to 300 seconds; the usual lengths are chosen in the Settings panel | 30 |
| `replay.folder` | Where replays, recordings of apps and voice memos are saved. When SoundHUD is installed and runs with administrator rights, only a folder on this computer that you can write to without administrator permission, not a network folder | `SoundHUD` in Music |
| `scenes` | The [scenes](#scenes), in the order of the panel | None |
| `rules.volumeLimits` | For each output device with a limit, its id with `{ "percent": 50, "name": "Realtek(R) Audio" }`; `percent` is 5 to 99. Windows may give a device another id; it is then found by its name and gets the same limit under the new id. The entry of a device that is not there stays, and changing the limit in the panel, or switching it off, does the same to the absent devices of that name. The percentage alone in place of the braces is read as well. Changed in the Rules panel, as all that begin with `rules` | None |
| `rules.volumeKeys` | `true`: the volume keys show a notice of SoundHUD's | `false` |
| `rules.keepAppVolumes` | `true`: an app starts at the volume it was last set to | `false` |
| `rules.newAppVolume` | The volume of an app heard for the first time, 1 to 99 | None |
| `rules.pauseOnUnplug` | `true`: pauses what plays when the headphones in use are unplugged; see [Rules](overlay.md#rules) | `false` |

Backslashes are written twice. When the file has an error, the settings before it apply, and a notice at the bottom of the screen says on which line it is; an invalid sector or hotkey gets a notice too. Before SoundHUD writes the file, a version with an error, or one edited by hand while SoundHUD ran, is kept as `settings.json.bak`.

## Scenes

Scenes are made and changed in the Scenes panel; names and the order are changed here. Each has only the parts that it is to change:

```json
"scenes": [
  {
    "id": "night",
    "icon": "night",
    "name": "Late at night",
    "output": { "device": "{0.0.0.00000000}.{...}", "name": "WH-1000XM5" },
    "volume": { "device": "{0.0.0.00000000}.{...}", "name": "WH-1000XM5", "percent": 25 },
    "microphone": "muted",
    "apps": [
      { "name": "Spotify", "path": "C:\\Program Files\\Spotify\\Spotify.exe", "volume": 40, "muted": false }
    ]
  }
]
```

- `icon`: `meeting`, `game`, `music`, `movie`, `night`, `work` or `streaming`. Without a `name` the scene is called what the icon is called, in the language of the interface.
- `output` and `input`: the devices to make the default ones, with `calls` beside them where calls use another one. When Windows has given a device another id, as it can after a driver update or at another USB socket, SoundHUD goes by its `name`, provided that only one device is called that.
- `microphone`: `muted` or `open`.
- `apps`: either of `volume` and `muted` may be missing; `"system": true` in place of `path` is the system sounds.

A part that isn't understood is left out, and stays in the file as it is.

## Widgets

`widgets.presets` holds the styles that have been kept as presets, each like this:

```json
"widgets": {
  "presets": [
    {
      "format": 1,
      "type": "waveform",
      "look": { "opacity": 0.8, "background": "gradient", "corners": 24 },
      "settings": { "style": "filled", "colour": "violet", "gradient": "amber", "lineWidth": 2.5, "smoothing": 0.4, "mirrored": true, "direction": "vertical" }
    }
  ]
}
```

It is the same as the text of Copy style without `soundhud-widget:` in front. `look` holds the opacity, the background, which is `none`, `dark`, `light`, `clear` (Translucent), `tint`, `gradient`, `outline` or `cover`, and its corners; `true` and `false`, as SoundHUD 0.1.0 wrote them, are `dark` and `none`, and `cover` is `dark` for a widget that shows no covers. `colour` and `gradient` (the second color, or `none`) are `accent`, `white`, `amber`, `green`, `violet`, `blue` or a color of your own as `#RRGGBB`; `direction`, for a waveform, a spectrum and an oscilloscope, is `vertical` or `horizontal`. Whether a widget fades out, or hides in full screen or from screen capture, is not part of a preset; `fade`, as SoundHUD 0.1.0 wrote it, is passed over. What is missing is as in a new widget, and `settings` are those of the type. The first 12 of a type are shown. The looks that come with SoundHUD are not in the file, and a preset that is the same as one of them is not shown a second time. A preset that isn't understood isn't shown, and stays in the file as it is.

## Other files

In the same folder:

- `state.json`: the layout of the overlay, what is on its rail, the widgets, the timers, the volumes of the apps that are kept and which apps have been heard, the scene that is on, where the last recording of an app was saved, and what the scene, Solo, A/B, the timers, a muted microphone and push to talk have to put back.
- `soundhud.log`: the log, in English, started anew at the next start once it is over 1 MB.

Delete the whole folder after exiting SoundHUD to start from scratch. Saved replays, recordings and voice memos are in `replay.folder` and stay where they are.
