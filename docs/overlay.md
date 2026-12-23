# The overlay, panels and widgets

## Overlay

Open the overlay with Win+Shift+X or a click on the tray icon, or with the Overlay sector, which can be put on [the wheel](wheel.md#arranging-the-wheel); press it again, press Esc or click an empty spot to put it away, and the focus goes back to the app it came from.

The rail on the left opens and closes panels; the first time the overlay opens, the first three are open. See [the rail](#the-rail) for what is on it. Panels can be moved, resized and collapsed, and snap to the edges of the screen and to each other. Which panels are open, and where, is kept across restarts, separately for each size of screen. Buttons with only an icon, and the shorter names on the rail, show the whole name when the pointer rests on them.

**Putting the overlay away doesn't close the panels**: open panels keep working, after a restart too.

## The rail

The rail has the panels you want at hand, All, and the gear of the settings. At first these are App volume, Output devices, Media, Microphone, Sound history, Live sources, Replay buffer and Widgets.

- **All** opens the list of every panel. Select a name to open or close that panel, whether it is on the rail or not.
- The **star** beside a name says whether the panel is on the rail; select it to put the panel there or take it off. A panel that is open stays open when it leaves the rail.
- **Drag** a button of the rail up or down to change the order. Esc puts it back.

What is on the rail, and in which order, is the same on every screen and kept across restarts. On a low screen the last panels stay out of it, and their stars are dimmed; they are still in the list, and back on the rail of a higher screen. When the rail is full, the stars of the other panels do nothing until you take one off.

## Panels

| Panel | What it is for |
| --- | --- |
| App volume | A mixer: a fader for the master volume and one for each app, with the level shown in it, and Mute and Solo under it. Scroll on a fader to change it 1% at a time. The button at the bottom gives the app an output device of its own, or Default. The one beside it, there while the pointer is on the app, puts the app into one of two groups that take turns; see [A/B](wheel.md#ab) |
| Output devices | A tile for each device; a click switches to it. The button at the top right decides whether the device takes part in the wheel's switching. The line at the bottom is for the current device: its sample rate and bit depth, and whether apps may use it in exclusive mode |
| Media | Play, change tracks, move through the track; the player the wheel controls is chosen on the title bar |
| Microphone | Mute microphone, for every app; the input volume with the level shown in it; Listen, to hear yourself on the output device, and Test; under them the apps that record now. The microphone is chosen on the title bar. With [push to talk](wheel.md#push-to-talk), the button shows the key, and selecting it mutes the microphone whatever the key does |
| Timers | Timed mute, and the Sleep timer: choose how long with − and + or by scrolling, then select Start. While one runs, the panel shows the time that is left, and Cancel ends it. What each does is in [the wheel and the hotkeys](wheel.md#timed-mute-and-sleep-timer) |
| Scenes | A tile for each scene; a click turns it on, and off again. Select + to make one of the sound as it is now; see [Scenes](#scenes) |
| Sound history | When each app was heard in the last 60 seconds, with a button to mute it. Only loudness and times are kept, no sound |
| Live sources | The apps playing now, the loudest first; those playing for more than 10 seconds show for how long |
| Audio paths | A line from each app to the output device it plays on, and below them one from each microphone to the app that records from it. Lines that sound are in the accent color; a gray one is an app that has the device open and is silent or muted. Select an app to give it an output device of its own, as in App volume. It also shows [why a Bluetooth headset sounds like a telephone](#a-bluetooth-headset-at-call-quality) |
| Replay buffer | Keeps the last stretch of sound, and writes a WAV file only when you select Save; while it records, the line through the waveform has the accent color. The source (System audio or one app) is chosen on the title bar, the length in the Settings panel. The line under the button has the latest outcome: why saving failed, the sound from before the source changed (which can still be saved for a minute) or the file saved last (a click selects it in File Explorer). It records only while the panel is open, and closing the panel clears it |
| App recorder | Records one app and nothing else into a WAV file, from Record until Stop; see [App recorder](#app-recorder) |
| Widgets | Select + to add a waveform, a spectrum, an oscilloscope, a level meter, a countdown, the microphone, what is playing or the output device, or one of the looks beside each, and a tile to open its settings; the switch on the title bar shows or hides all widgets |
| Rules | What SoundHUD does by itself, such as keeping an output device below a volume; see [Rules](#rules) |
| Wheel | The wheel itself, to be arranged: select a sector to give it another function, drag it onto another one to swap them; see [Arranging the wheel](wheel.md#arranging-the-wheel) |
| Settings | The gear at the bottom of the rail. Wheel: Edit opens the Wheel panel. Panel look: Layers, Glass or Tinted, at once; see [the look of the panels](#the-look-of-the-panels). Overlay background: Dim or Blur; blur keeps the GPU busy while the overlay is shown, and without a discrete GPU you are asked first. Replay buffer length: 15 seconds to 2 minutes, at once while it records. Push to talk: the key that opens the microphone, or None. Language / 语言: Auto (the Windows display language), English or 中文, at once |

Sound history, Live sources and Replay buffer listen only while their panel is open, and use no processor time once it is closed. The Microphone panel uses the microphone only while it can be seen and the microphone is not muted, and for Listen until the panel is closed; locking the screen closes the overlay, and Listen waits until you sign in again. App recorder records only between Record and Stop, and is idle the rest of the time. A voice memo and the recording of an app go on behind the lock screen. Windows shows its sign for the microphone in the notification area meanwhile.

**Test** records 5 seconds and plays them back at once, then says Level good, Too quiet, Too loud or Background noise; the tip has the numbers. Nothing is kept. **Listen** begins quietly and comes up, and turns itself down when the microphone hears its own sound from loudspeakers, before it howls.

### The look of the panels

**Panel look** in the Settings panel changes the panels, the rail and the notices, at once:

- **Layers**: dark gray, with what lies on a panel a step lighter. This is the look SoundHUD starts with.
- **Glass**: the screen behind shows through the panels and the rail, blurred. The background of the overlay is then always Blur; what you have chosen for it comes back with another look. A panel that lies on another one is solid, so that the two aren't mixed up, and so are lists, tips and notices. Without a discrete GPU you are asked first, as for Blur. Where Windows doesn't blur, the panels are solid: with Transparency effects off in the settings of Windows, or while its energy saver is on, and the Settings panel says which it is then.
- **Tinted**: as Layers, with a little of the accent color of Windows in every gray.

The backgrounds of widgets are chosen in the settings of each widget and stay as they are.

## App recorder

Choose the app on the title bar, where those that play come first and System audio is last, and select Record. If only one app plays, it is chosen already; otherwise it is the one that was in front, if it plays, or the one heard last. Select Stop to save the recording. The file is in the folder of the replays, in 24 bits and 48 kHz, with the name of the app, the date and the time in its name. The line under the button has the last file, and a click selects it in File Explorer.

- The app is recorded as it plays, with the volume and the mute it has in the volume mixer, whatever the volume of the output device is. All its processes are recorded, and the programs it has started: a recording of a game launcher has the game in it as well. Other apps, notifications and SoundHUD are not in it.
- While it records, a line with a red dot, the app and the time stays at the bottom of the screen. Putting the overlay away doesn't end the recording; closing the panel saves it. While a voice memo is recorded too, each has its line.
- When the app exits, the file ends there, unless the app plays again within 10 seconds; then the recording goes on in the same file, with silence in between.
- If nothing was heard from the beginning to the end, no file is left, and the panel or a notice says Nothing recorded.
- When the disk is full, when SoundHUD exits and when you sign out of Windows, what there is by then is saved. If SoundHUD is ended by force, at most the last second is missing. A WAV file holds a little more than 4 hours; a longer recording goes on in another file with (2) at the end of its name.
- Recording one app needs Windows 10 version 2004 or later. System audio can be recorded on every version.

## A Bluetooth headset at call quality

Bluetooth can send music to a headset in stereo, or sound both ways at once as in a telephone call, but with most headsets not both. So when one app uses the headset's microphone, everything else on the headset sounds like a telephone too. Audio paths then shows Call quality on the headset and, on its microphone, which app uses it. If there is another microphone, the button below makes that one the default for everything, calls included; apps that use the default microphone go over, and the headset gets its full sound back some seconds after the last one has let go. An app in which the headset was chosen by hand has to be changed there.

Call quality is shown only when Windows really mixes the sound for the headset in mono at up to 32 kHz, or at 16 kHz or less. A headset that keeps its stereo sound during a call, as with LE Audio, is shown without it.

## Scenes

A scene is the sound as it was at one moment: the output device, the master volume, the input device, the microphone if it is muted, and how loud each app is. Set everything the way you want it for a meeting, a game or the night, open the Scenes panel and select +, then the icon with the name of it. Resting the pointer on a tile shows what the scene has.

Select a tile to turn the scene on. Select it again, and everything is as it was before, except for what you have changed in the meantime: that stays as you left it. When you go from one scene to another, what comes back in the end is still the sound from before the first one. A scene stays on when SoundHUD exits, and can be turned off after the next start.

- An app that isn't running gets its volume when it starts while the scene is on, and what it had before when it starts after that.
- A device that isn't connected is left out, and the notice says so. One that has only just gone, or that is still missing right after the computer has started, has 8 seconds to come back first.
- A microphone that you mute yourself while a scene is on stays muted when the scene goes. When a scene unmutes the microphone, the notice says so.
- The [volume limit](#rules) is above every scene, and Keep app volumes doesn't take the volume of a scene for one you have chosen.

The pencil on the title bar shows what the scene that is on has, or the one that was on last; choose another one beside it. Each part can be switched off, and the scene then leaves it alone. A part that is switched on is as it is now: switch Microphone on while the microphone isn't muted, and the scene unmutes it. Update to current makes the scene what the sound is now. The buttons beside it change the icon and remove the scene.

## Rules

The rules are off at first, and can be switched on and off at any time; what one has done by then stays as it is.

- **Volume limit**: the output device gets no louder than this, whoever turns it up: the volume keys, Windows or an app. The limit is for the current device, whose icon is beside the name, and each device has its own. It stays with the device when Windows takes that for a new one, as at another USB socket or after a driver update, unless two devices have the same name. At 100% there is none. While the panel is open, raising the limit gives back what it took.
- **Volume key notice**: the volume keys show a notice of SoundHUD's, with the device, a bar and the percentage, in place of the one Windows has. A press changes the volume by 2%, and by 1% while Shift is held. Holding a key goes on.
- **Keep app volumes**: an app starts at the volume it was last set to, in SoundHUD or in the volume mixer of Windows. What an app does to its volume in its first 5 seconds is undone, at most three times. Set an app's volume in SoundHUD if you want to change it in these seconds.
- **New app volume**: an app heard for the first time starts at this volume. At 100% the rule is off.
- **Pause when headphones are unplugged**: pauses every player when the headphones in use are unplugged or disconnect. So does any other device connected by USB or Bluetooth, such as USB speakers; displays don't count. Headphones at a jack that Windows shows as one device with the speakers can't be told apart.
- **App notification sounds**: opens the list of the apps that send notifications; switch off those whose notifications should be silent. Windows keeps these switches, and they hold without SoundHUD too.

## Widgets

Select a widget to open its settings card. At the top are looks to put on with one click: the ones that come with SoundHUD, and after them your own presets. Below them everything can be set, on up to four pages: **Style**, **Color** (with Opacity), **Background** and **Behavior** (when the widget fades out or hides). A widget has only the pages that apply to it. At the foot are Copy style, Paste style and Remove. When a widget can't show anything, the reason is under its name on the title bar.

Four widgets show a sound. What they show is never kept, and they fade out in silence:

- **Waveform**: the last seconds, moving past; the style is Line, Filled or Bars. Thickness and Smoothing change the shape, Mirror draws it up and down from the middle.
- **Spectrum**: how much there is of each frequency, from the bass at the left to the treble at the right; the style is Bars, Peaks (a mark above each bar shows how high it was a moment ago), Segments (cells like the lights of an amplifier), Dots, Reflection, Line, Ring or Halo. Frequency sets whether each octave has the same width (Logarithmic) or each kilohertz (Linear), and Bars how many there are, as far as they fit; Line and Halo choose that themselves, and Line has Thickness instead. Mirror draws all of them but a reflection up and down from the middle. A ring begins with the bass at the top and goes round clockwise; with Mirror it is the same on both sides. A halo always is, from the bass at the top to the treble at the bottom.
- **Oscilloscope**: the last 10 to 50 milliseconds as one curve, which stands still while the sound is steady. Duration sets how much.
- **Level meter**: how loud the left channel (above) and the right one are, in dB below full scale; the mark is the peak of the last moments. Make it higher than it is wide and it stands, with the left channel at the left. The scale appears when there is room for it.

The source of each, on the title bar of its settings card, is System audio, one app, or the default microphone. With the microphone as the source, Windows shows that SoundHUD is using it for as long as the widget is on the screen, and the widget doesn't fade out; hidden, it doesn't listen, and neither does it while the screen is locked: no widget runs then, and they come back when you sign in again. While the microphone is muted the widget shows silence.

The first two rows on the page **Color** are colors and gradients to put on with one click: the accent color, white, amber, green, violet and blue, and five gradients of them. Direction sets whether a gradient goes up with the height (Vertical; round a ring or a halo, from the top down on both sides) or from the left end to the right one (Horizontal): from the bass to the treble, or from what was heard before to what is heard now. A level meter has no Direction: its gradient goes along the bars.

The last spot, +, is for a color of your own. The upper strip sets its hue, the lower one how light it is, from black to white, with the strongest colors in the middle; the widget changes while you drag. The + beside them adds a second color to make a gradient: select an end to mix that one, and − removes it. The arrow leads back to the colors, where the spot now has your own. On a dark background, and without one, a color that is too dark to be seen is shown lighter, and on a light one darker.

**Countdown** shows how long the device stays muted, and how long it is to the end of the sleep timer. It is there while a timer runs; while the overlay is open it shows an example, so it can be moved. Make it larger to read it from further away.

**Microphone** shows whether others can hear you: a disc in the accent color while they can, with a ring round it while the key for push to talk is held; a dark one with a red microphone while it is muted, and with a grey one while push to talk waits for the key. Make it wider to see the apps that record beside it. It can be there always, or only while the microphone is in use or muted, and never uses the microphone itself.

**Now playing** shows the cover, the title, the artist and the progress of what plays in the player that the wheel controls. A piece without a cover has the icon of the app instead. Make it wide and the cover is at the left, high or square and it is at the top; what doesn't fit is left out, the title last. While paused it is dimmed, and with Fade out when paused it goes away after 10 seconds, until something plays again. Without a player there is nothing to see. The buttons are on the wheel and in the Media panel.

**Output device** shows the default device with its sign and its name, the new one at once when it changes. The volume joins them for two seconds when it changes, as a bar or as a ring round the sign, or stays there with Always show volume. While the device is muted the sign is a crossed-out speaker in red.

Both have the colors and gradients of the widgets above, for the progress and for the volume, along the bar or the ring.

Every widget can have a **Background**, and Corners makes it rounder:

- **None**: only the widget, with a dark edge so that it can be read on anything.
- **Dark** and **Light**: on Light, words and signs are dark, and so are the colors, as far as they have to be to be seen.
- **Translucent**: darkened, with what is on the screen seen through it.
- **Tinted** and **Gradient**: dark shades of the colors of the widget, or of the accent color for a widget without colors. With a single color, Gradient goes over into one that is close to it.
- **Outline**: only a line round the widget.
- **Cover**, for Now playing only: the colors of the cover, which go over into those of the next one. Without a cover it is dark.

**Presets** keep the style of a widget: everything on its settings card but the source and what is on the page Behavior. Select + after the looks to keep the present style, and any of them to use it; the one the widget looks like is outlined. While that is one of your own, a − takes the place of the +, and removes it. The looks that come with SoundHUD can't be removed. There can be 12 presets of your own for each type of widget. In the list for adding a widget all of them are beside the name of their type.

Copy style puts the style on the clipboard as one line of text that begins with `soundhud-widget:`, to be pasted on another widget of that type or sent to somebody else, and Paste style uses the one on the clipboard. The line doesn't say what the widget shows, and pasting one changes neither that nor when the widget fades out or hides; a line from somebody else can't make a widget listen to another app or to the microphone, or show up in a screen recording.

Widgets are above other windows, out of the way of the mouse, and never take the focus. While the overlay is open they can be dragged, and their edges resize them; where they are is kept for each arrangement of displays. Each widget can be set to Hide in full screen or Hide from screen capture (screenshots don't show it either). Hide widgets on the wheel hides them all, and hidden widgets stop completely.

## Notices

After muting, Solo, switching a device, muting the microphone or saving a recording, and with the rule Volume key notice after pressing a volume key, a line at the bottom of the screen says what happened, then goes away. While a voice memo or an app is recorded, its line stays. Notices never take the focus and are out of the way of the mouse.

## Known limitations

- On Windows 10, some apps that have an output device of their own start on the default device when they are opened again, although Windows still names the other one. It is the same when the device was chosen in the Settings app of Windows.
- While an app uses an output device in exclusive mode, Sound history, Live sources, Replay buffer and App recorder can't get its sound.
- Windows sometimes doesn't give the overlay the focus when it opens. The panels and Esc still work, but a game may keep the mouse until the overlay is clicked.
- Not yet tried on real hardware: Call quality of a Bluetooth headset, games in exclusive full screen, unplugging headphones and Bluetooth disconnecting, two displays with different scaling, multichannel devices.
