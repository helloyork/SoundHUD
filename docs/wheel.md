# The wheel and the hotkeys

## Hotkeys

| Hotkey | What it does |
| --- | --- |
| Hold Win+Shift+Z | Brings up the wheel. Point at a sector with the mouse, or press I / J / K / L (up / left / down / right; two neighbours together for a diagonal), then let go of the hotkey |
| Hold Win+Shift+Z and scroll | Changes the master volume, 1% a notch |
| Esc | Cancels the wheel; puts the overlay away |
| Win+Shift+X | Opens or puts away the overlay; `overlay.hotkey` in `settings.json` changes it |
| Win+Shift+M | Mutes the app in front, and unmutes it the next time, without the wheel; the same as the Mute app sector. `mute.hotkey` in `settings.json` changes it |

Letting go of the hotkey with no sector chosen cancels too. The wheel's hotkey can't be changed.

The wheel doesn't take the focus: the app in front goes on as before. If a UAC prompt comes up, the screen locks or an administrator window comes to the front while the hotkey is held, the wheel goes away and does nothing.

## Sectors

| Direction | Sector | When the hotkey is let go |
| --- | --- | --- |
| Up | Output | Switches to the next one; scroll on the sector to pick one |
| Up right | Play/pause | Controls the current player; the sector shows what is playing |
| Right | Solo | Only the app in front is heard, every other app is muted; choose it again to undo |
| Down right | Mute app | Mutes the app in front; choose it again to unmute |
| Down | Hide widgets | Hides all widgets; choose it again to show them. Add widget while there are none |
| Down left | Save replay | Saves the last 30 seconds as WAV; opens the replay buffer's panel while it is off |
| Left | Mute mic | Mutes the microphone for every app; choose it again to unmute |
| Up left | Sound history | Opens the Sound history panel |

The centre of the wheel shows the current output device and the master volume; sectors that are on are lit. These eight are the wheel as it comes; the Wheel panel changes it.

## Arranging the wheel

Open the Settings panel and select Edit in the line Wheel, or open Wheel in the list of all panels. The panel shows the wheel, as large as it is on the screen:

- **Select a sector** to give it another function. One that is elsewhere on the wheel is dimmed in the list, and choosing it swaps the two. Besides the eight above there are Input, A/B, Timed mute, Sleep timer, Scene, each [scene](overlay.md#scenes) by itself, Previous, Next, Test mic, Voice memo, App recorder and Overlay. Remove, at the end of the list, takes the sector off the wheel; two are the fewest.
- **Select the plus in the middle** to add a sector, which goes to the left of the one at the top. With eight sectors there is no room for another.
- **Drag a sector onto another one** to swap them; the others stay where they are. Let go anywhere else, or press Esc, and nothing changes.
- **Reset** on the title bar brings back the wheel as it comes, and Undo after that what there was before.

The next time the wheel opens it has the change. The same list is `wheel.sectors` in [the settings file](settings.md).

## Solo

While Solo is on, apps that were muted stay muted, and apps that start playing are muted too. When the app heard exits, SoundHUD exits or you sign out of Windows, everything is as it was again; if SoundHUD ends unexpectedly, the next start puts it back.

Each fader in the App volume panel has a Solo button too, which starts, moves or ends Solo.

## A/B

Two groups of apps take turns: while one is heard, the other is silent. With the music in A and a video in B, one press goes from the one to the other. Both go on playing, and apps in neither group are heard throughout.

Put the apps into their groups in the [App volume panel](overlay.md#panels): rest the pointer on an app, and select A/B below Solo. It is in A then; select the letter to move it to B, and again to take it out. To switch there are

- the letters A and B on the title bar of that panel. The one that is heard is marked with the accent color; select it to turn A/B off
- a sector, which is not on the wheel at first; put it there [in the Wheel panel](#arranging-the-wheel). While a group has no app yet, it adds the app in front to that group. While A/B is on, scroll on the sector to choose Off
- a hotkey, which there isn't at first: set `ab.hotkey` in [the settings file](settings.md)

An app of the silent group that starts playing is silent from the start. An app that you mute or unmute yourself stays that way until you switch. With Solo as well, only the group that is heard is heard, and Solo goes along when you switch.

When you turn A/B off, when the last app of the group that is heard exits, when SoundHUD exits or you sign out of Windows, everything is as it was, and an app that was muted before is muted again; if SoundHUD ends unexpectedly, the next start puts it back. The groups are kept for the next time.

To Windows, and so to SoundHUD, all tabs and windows of one browser are one app: two tabs can't take turns. Open one of them in another browser.

## Mute mic

Apps can record from any microphone, so Mute mic mutes every one that is plugged in, and one that is plugged in while the mute is on as well. Choosing it again opens the default microphone, and the others only if SoundHUD muted them: one that was muted before stays muted. The mute stays when SoundHUD exits, and Windows shows it. If the microphone is unmuted in Windows or by another app, the mute is over, and a notice says so.

Input is not on the wheel at first; put it there [in the Wheel panel](#arranging-the-wheel). It switches to the next microphone as Output does for the outputs, and scrolling on the sector picks one. Test mic, another one to put there, opens the [Microphone panel](overlay.md#panels) and starts its test.

## Push to talk

Choose a key in the Settings panel, in the line Push to talk; any key can be it but the volume keys. The microphone is then muted except while the key is held, and for 0.2 seconds after. The key still reaches the app in front. Mute mic works on top of it: muted by hand, the microphone stays muted whatever the key does, and choosing the sector again goes back to push to talk.

Select the × beside the key to turn push to talk off. Then, when SoundHUD exits and when you sign out of Windows, the microphone is as it was before.

If SoundHUD is ended by force or crashes, the microphone stays as it is at that moment: open if the key was held. As soon as SoundHUD runs again it is muted until the key is held, or, if push to talk has been turned off meanwhile, as it was before push to talk; a notice says so if that mutes or unmutes it.

## Voice memo

Voice memo is not on the wheel at first; put it there [in the Wheel panel](#arranging-the-wheel). Letting go starts recording the microphone, and choosing the sector again saves the recording as a WAV file where replays are saved, with Memo, the date and the time in its name. While it records, a line with a red dot and the time stays at the bottom of the screen. A recording ends by itself after 2 hours, when the disk is full and when SoundHUD exits, and what there is by then is saved. While the microphone is muted, nothing is recorded, and a notice says so.

## App recorder

App recorder is not on the wheel at first; put it there [in the Wheel panel](#arranging-the-wheel). Letting go starts recording the app in front, and nothing else; while it records, the sector says Stop, with the time, and choosing it again saves the recording, whichever app is in front by then. What is recorded, where it is saved and when it ends by itself is in [the overlay](overlay.md#app-recorder).

## Timed mute and Sleep timer

These two are not on the wheel at first; put them there [in the Wheel panel](#arranging-the-wheel). Letting go starts the timer with the time under its name, or cancels the one that runs. Scroll on the sector to choose another time, from 5 minutes to 2 hours; letting go then starts the timer with it, also when one runs already.

**Timed mute** mutes the output device and unmutes it when the time is up. If another device becomes the default, that one is muted and the first gets its sound back. Unmuting the device anywhere else ends the timer. Nothing happens if the device is muted already. When SoundHUD exits or you sign out of Windows, the device is unmuted.

**Sleep timer**: when the time is up, the volume falls to nothing in half a minute, the players are paused, and the volume is put back to what it was. Turning the volume up while it falls cancels the timer. If an app still plays after that (a game, say, which can't be paused), the device is muted until you unmute it. The sleep timer goes on when SoundHUD is started again before its time is up.

Both go by the clock, also while the computer sleeps. A sleep timer whose time was up long before the computer woke is over, and changes nothing. If SoundHUD ends unexpectedly, the next start puts back what is still missing.

## Scene

Scene is not on the wheel at first; put it there [in the Wheel panel](#arranging-the-wheel). Letting go turns on the [scene](overlay.md#scenes) that was on last, or turns off the one that is on. Scroll on the sector to choose another one. While there are no scenes, the sector opens the Scenes panel.

A scene can have a sector of its own as well, with its name and icon; letting go turns that one on, or off again. The list of the Wheel panel has every scene, from the moment it is made. When a scene is removed, its sector stays where it is, with a question mark, until it gets another function.

## Known limitations

- Without the installation, or for another user than the one who installed it, the hotkeys don't work while an app that runs as administrator is in front. That is how Windows works, and what the scheduled task of the installation is for.
- SoundHUD doesn't take the mouse. In a game, moving the mouse or scrolling while the hotkey is held reaches the game as well.
