// Everything SoundHUD says to the user: an identifier, the English text, the Simplified Chinese text. Included by
// core/tr.h and core/tr.cpp only; see there for how they are looked up and filled in.
//
// English is the reference. How it is worded: CONTRIBUTING.md, in the spirit of Windows 11's Settings: sentence case,
// nouns and verb phrases, no full stop at the end, no "please". {0}, {1} … are the numbers and names that the code puts
// in; each language has them where it needs them. Identifiers ending in InSentence are for the middle of a sentence.
//
// SOUNDHUD_STR(Identifier, L"English", L"中文")

// ---- What the features and the panels are called

SOUNDHUD_STR(AppVolume, L"App volume", L"应用音量")
SOUNDHUD_STR(OutputDevices, L"Output devices", L"输出设备")
SOUNDHUD_STR(OutputDevice, L"Output device", L"输出设备")
// The wheel's sector of the outputs: "Output device" is wider than the top sector leaves room for.
SOUNDHUD_STR(WheelOutput, L"Output", L"输出设备")
SOUNDHUD_STR(Media, L"Media", L"媒体")
SOUNDHUD_STR(SoundHistory, L"Sound history", L"发声记录")
SOUNDHUD_STR(LiveSources, L"Live sources", L"实时声源")
SOUNDHUD_STR(ReplayBuffer, L"Replay buffer", L"回放缓冲")
SOUNDHUD_STR(Widgets, L"Widgets", L"挂件")
SOUNDHUD_STR(Settings, L"Settings", L"设置")
SOUNDHUD_STR(Overlay, L"Overlay", L"叠层")
SOUNDHUD_STR(Wheel, L"Wheel", L"轮盘")
SOUNDHUD_STR(Solo, L"Solo", L"Solo")
SOUNDHUD_STR(Waveform, L"Waveform", L"波形")
// On the overlay's rail, which has room for a word: the panels whose names are longer. Their titles are the tips there.
SOUNDHUD_STR(RailAppVolume, L"Volume", L"音量")
SOUNDHUD_STR(RailOutputDevices, L"Outputs", L"输出")
SOUNDHUD_STR(RailSoundHistory, L"History", L"记录")
SOUNDHUD_STR(RailLiveSources, L"Live", L"声源")
SOUNDHUD_STR(RailReplayBuffer, L"Replay", L"回放")

// ---- The sectors of the wheel, and its centre

SOUNDHUD_STR(PlayPause, L"Play/pause", L"播放/暂停")
SOUNDHUD_STR(Play, L"Play", L"播放")
SOUNDHUD_STR(Pause, L"Pause", L"暂停")
SOUNDHUD_STR(Previous, L"Previous", L"上一首")
SOUNDHUD_STR(Next, L"Next", L"下一首")
SOUNDHUD_STR(MuteApp, L"Mute app", L"静音应用")
SOUNDHUD_STR(Mute, L"Mute", L"静音")
SOUNDHUD_STR(Unmute, L"Unmute", L"取消静音")
SOUNDHUD_STR(HideWidgets, L"Hide widgets", L"隐藏挂件")
SOUNDHUD_STR(ShowWidgets, L"Show widgets", L"显示挂件")
SOUNDHUD_STR(AddWidget, L"Add widget", L"添加挂件")
SOUNDHUD_STR(SaveReplay, L"Save replay", L"保存回放")
SOUNDHUD_STR(MutedValue, L"Muted", L"静音")
SOUNDHUD_STR(NoOutputDevices, L"No output devices", L"无输出设备")
// In the centre of the wheel, under the value, where 88 DIPs are all there is; in a notice it is NoOutputDevices.
SOUNDHUD_STR(NoDevices, L"No devices", L"无输出设备")
SOUNDHUD_STR(NoOtherDevices, L"No other devices", L"无其他设备")
SOUNDHUD_STR(DeviceDisconnected, L"Disconnected", L"设备已断开")
// Under the sector of Sound history, 68 DIPs wide: who was heard last, when that was the system.
SOUNDHUD_STR(SystemShort, L"System", L"系统声音")
SOUNDHUD_STR(Off, L"Off", L"未开启")
SOUNDHUD_STR(NothingYet, L"Nothing yet", L"暂无记录")
SOUNDHUD_STR(Waiting, L"Waiting", L"等待播放")
SOUNDHUD_STR(Empty, L"Empty", L"缓冲为空")

// ---- Notices: what an action just did

SOUNDHUD_STR(NoAppInFront, L"No app in front", L"无前台应用")
SOUNDHUD_STR(NotUsingAudio, L"Not using audio", L"未使用音频")
SOUNDHUD_STR(Muted, L"Muted", L"已静音")
SOUNDHUD_STR(Unmuted, L"Unmuted", L"已取消静音")
SOUNDHUD_STR(CouldNotMute, L"Couldn't mute", L"静音失败")
SOUNDHUD_STR(CouldNotUnmute, L"Couldn't unmute", L"取消静音失败")
SOUNDHUD_STR(SoloOff, L"Solo off", L"Solo 已关闭")
SOUNDHUD_STR(CouldNotTurnOnSolo, L"Couldn't turn on Solo", L"Solo 开启失败")
SOUNDHUD_STR(ClosedSoloOff, L"Closed, Solo off", L"已退出，Solo 已关闭")
// Two groups of apps that take turns. In the others {0} is the letter of a group.
SOUNDHUD_STR(Ab, L"A/B", L"A/B")
SOUNDHUD_STR(SwitchToGroup, L"Switch to {0}", L"切换到 {0}")
SOUNDHUD_STR(AddToGroup, L"Add to {0}", L"加入 {0}")
SOUNDHUD_STR(AddedToGroup, L"Added to {0}", L"已加入 {0}")
SOUNDHUD_STR(RemoveFromGroup, L"Remove from {0}", L"移出 {0}")
SOUNDHUD_STR(AlreadyInGroup, L"Already in {0}", L"已在 {0} 中")
SOUNDHUD_STR(TurnOffAb, L"Turn off A/B", L"关闭 A/B")
SOUNDHUD_STR(ClosedAbOff, L"Closed, A/B off", L"已退出，A/B 已关闭")
SOUNDHUD_STR(NotSwitchedForCommunications, L"Not switched for communications", L"通话设备未切换")
SOUNDHUD_STR(CouldNotSwitch, L"Couldn't switch", L"切换失败")
SOUNDHUD_STR(OtherDevicesExcluded, L"Other devices excluded", L"其他设备已排除")
SOUNDHUD_STR(CurrentDevice, L"Current device", L"当前设备")
SOUNDHUD_STR(Disconnected, L"Disconnected", L"已断开")
SOUNDHUD_STR(NothingPlaying, L"Nothing playing", L"无媒体播放")
SOUNDHUD_STR(NoNextTrack, L"No next track", L"无下一首")
SOUNDHUD_STR(NoPreviousTrack, L"No previous track", L"无上一首")
SOUNDHUD_STR(CannotSeek, L"Can't change the position", L"无法调整进度")
SOUNDHUD_STR(CannotPlay, L"Can't play", L"无法播放")
SOUNDHUD_STR(CannotPause, L"Can't pause", L"无法暂停")
SOUNDHUD_STR(CannotPlayOrPause, L"Can't play or pause", L"无法播放或暂停")
SOUNDHUD_STR(NotResponding, L"Not responding", L"无响应")
SOUNDHUD_STR(ReplaySaved, L"Replay saved", L"已保存回放")
SOUNDHUD_STR(LengthSilent, L"{0}, silent", L"{0}，无声")
SOUNDHUD_STR(ReplayBufferOff, L"Replay buffer is off", L"回放缓冲未开启")
SOUNDHUD_STR(ReplayBufferEmpty, L"Replay buffer is empty", L"回放缓冲为空")
SOUNDHUD_STR(CouldNotSave, L"Couldn't save", L"保存失败")
SOUNDHUD_STR(DiskFull, L"Not enough disk space", L"磁盘空间不足")
SOUNDHUD_STR(CannotWriteToFolder, L"Can't write to the folder", L"无法写入文件夹")
SOUNDHUD_STR(FolderNotThere, L"Folder doesn't exist", L"文件夹不存在")
SOUNDHUD_STR(WriteError, L"Write error {0}", L"写入错误 {0}")
SOUNDHUD_STR(LessThanASecond, L"Less than 1 s", L"不足 1 秒")
// The names of the files the replay buffer saves, before the date: 「Replay 2026-12-07 14-03-22.wav」.
SOUNDHUD_STR(ReplayFile, L"Replay", L"回放")
SOUNDHUD_STR(ReplayFileOf, L"Replay {0}", L"回放 {0}")

// ---- What SoundHUD says about its files and its hotkeys

SOUNDHUD_STR(SettingsBrokenAt, L"settings.json has an error on line {0}", L"settings.json 第 {0} 行有错误")
SOUNDHUD_STR(SettingsAfterItIgnored, L"Settings after it aren't applied", L"其后的设置未生效")
SOUNDHUD_STR(CannotOpenSettings, L"Couldn't open settings.json", L"无法打开 settings.json")
SOUNDHUD_STR(UsingDefaultSettings, L"Using defaults; changes won't be saved", L"使用默认设置，更改不会保存")
SOUNDHUD_STR(StateBroken, L"state.json is damaged", L"state.json 已损坏")
SOUNDHUD_STR(LayoutMayBeIncomplete, L"Layout may be incomplete", L"布局可能不完整")
SOUNDHUD_STR(CannotOpenState, L"Couldn't open state.json", L"无法打开 state.json")
SOUNDHUD_STR(LayoutNotRestored, L"Layout not restored; changes won't be saved", L"布局未恢复，更改不会保存")
SOUNDHUD_STR(NoPermissionToWrite, L"No permission to write", L"无写入权限")
SOUNDHUD_STR(ErrorNumber, L"Error {0}", L"错误 {0}")
SOUNDHUD_STR(CouldNotSaveSettings, L"Couldn't save settings", L"设置保存失败")
SOUNDHUD_STR(CouldNotSaveLayout, L"Couldn't save layout", L"布局保存失败")
// {0} is what the hotkey is for: Overlay, Mute app.
SOUNDHUD_STR(HotkeyInvalid, L"{0} hotkey “{1}” isn't valid", L"{0}热键「{1}」无效")
SOUNDHUD_STR(HotkeyOff, L"{0} hotkey is off", L"{0}热键未启用")
SOUNDHUD_STR(UsingKeys, L"Using {0}", L"使用 {0}")
SOUNDHUD_STR(HotkeySameAsWheel, L"{0} hotkey is the same as the wheel's", L"{0}热键与轮盘相同")
// {1} is the other hotkey, in the middle of a sentence: overlay. A notice has room for this and HotkeyOff in one line.
SOUNDHUD_STR(HotkeySameAsHotkey, L"{0} hotkey is the same as the {1}'s", L"{0}热键与{1}热键相同")
SOUNDHUD_STR(OverlayInSentence, L"overlay", L"叠层")
SOUNDHUD_STR(MuteAppInSentence, L"mute app", L"静音应用")
// The control that takes the next key: what it says while it waits, without a key, and the tip of its button.
SOUNDHUD_STR(PressAKey, L"Press a key", L"按下按键")
SOUNDHUD_STR(NoKey, L"None", L"无")
// For a moment, after a key that cannot be chosen.
SOUNDHUD_STR(KeyNotAvailable, L"Not available", L"不可用")
SOUNDHUD_STR(ClearKey, L"Clear", L"清除")
// Keys, where they are not called what is printed on them. {0} is Ctrl, Alt, Shift or Win; or a number, for a key without a name.
SOUNDHUD_STR(LeftKey, L"Left {0}", L"左 {0}")
SOUNDHUD_STR(RightKey, L"Right {0}", L"右 {0}")
SOUNDHUD_STR(SpaceKey, L"Space", L"空格")
SOUNDHUD_STR(VolumeUpKey, L"Volume up", L"音量增大")
SOUNDHUD_STR(VolumeDownKey, L"Volume down", L"音量减小")
SOUNDHUD_STR(VolumeMuteKey, L"Volume mute", L"静音")
SOUNDHUD_STR(KeyNumber, L"Key {0}", L"按键 {0}")
SOUNDHUD_STR(UnknownSector, L"Unknown sector “{0}”", L"未知扇区「{0}」")
SOUNDHUD_STR(WheelSectorsInSettings, L"wheel.sectors in settings.json", L"settings.json 的 wheel.sectors")
SOUNDHUD_STR(StartAtSignIn, L"Start at sign-in", L"登录时启动")
SOUNDHUD_STR(CouldNotChange, L"Couldn't change", L"更改失败")
SOUNDHUD_STR(Exit, L"Exit", L"退出")
// In message boxes, which stay until they are answered.
SOUNDHUD_STR(NoHotkeys, L"Couldn't install the keyboard hook; hotkeys aren't available", L"无法安装键盘钩子，热键不可用")
SOUNDHUD_STR(CannotStart, L"SoundHUD couldn't start: the wheel window or the graphics device couldn't be created\n\nLog: {0}",
           L"SoundHUD 无法启动：创建轮盘窗口或图形设备失败\n\n日志：{0}")

// ---- In the panels

// App volume
SOUNDHUD_STR(MasterVolume, L"Master volume", L"主音量")
SOUNDHUD_STR(Closed, L"Closed", L"已退出")
SOUNDHUD_STR(NoAppsUsingAudio, L"No apps using audio", L"无应用使用音频")
SOUNDHUD_STR(TurnOffSolo, L"Turn off Solo", L"关闭 Solo")
// Output devices
SOUNDHUD_STR(DefaultForCommunications, L"Default for communications", L"通话设备")
SOUNDHUD_STR(IncludeInWheelSwitching, L"Include in wheel switching", L"加入轮盘切换")
SOUNDHUD_STR(ExcludeFromWheelSwitching, L"Exclude from wheel switching", L"从轮盘切换中排除")
SOUNDHUD_STR(Display, L"Display", L"显示器")
// The output device of an app, in App volume: in the list of devices, and the tips of the button that opens it.
SOUNDHUD_STR(FollowDefault, L"Default", L"跟随默认")
SOUNDHUD_STR(OutputDeviceDefault, L"Output device: default", L"输出设备：跟随默认")
SOUNDHUD_STR(PlaysOn, L"Plays on {0}", L"输出到 {0}")
SOUNDHUD_STR(DeviceAway, L"{0}, disconnected", L"{0}，已断开")
// What the current output device is set to. {0} is 44.1 or 48, {1} 16 or 24.
SOUNDHUD_STR(SampleFormatWords, L"{0} kHz, {1}-bit", L"{0} kHz，{1} 位")
SOUNDHUD_STR(ExclusiveMode, L"Exclusive mode", L"独占模式")
SOUNDHUD_STR(CouldNotChangeFormat, L"Couldn't change the format", L"格式更改失败")
// Media
SOUNDHUD_STR(Auto, L"Auto", L"自动")
// Timers: the panel, its two halves, which are sectors of the wheel as well, and the widget
SOUNDHUD_STR(Timers, L"Timers", L"定时")
SOUNDHUD_STR(TimedMute, L"Timed mute", L"临时静音")
SOUNDHUD_STR(SleepTimer, L"Sleep timer", L"睡眠定时")
SOUNDHUD_STR(Countdown, L"Countdown", L"倒计时")
SOUNDHUD_STR(Start, L"Start", L"开始")
// {0} is a time with its unit: 14 min left, 45 s left.
SOUNDHUD_STR(TimeLeft, L"{0} left", L"剩余 {0}")
SOUNDHUD_STR(Shorter, L"Shorter", L"缩短")
SOUNDHUD_STR(Longer, L"Longer", L"延长")
SOUNDHUD_STR(AlreadyMuted, L"Already muted", L"已处于静音")
SOUNDHUD_STR(PlaybackPaused, L"Playback paused", L"已暂停播放")
// Somebody ended it before its time; Off above is for what is not on.
SOUNDHUD_STR(TurnedOff, L"Off", L"已关闭")
// Sound history and live sources
SOUNDHUD_STR(PlayingNow, L"Playing now", L"正在发声")
SOUNDHUD_STR(Since, L"Since {0}", L"自 {0} 起")
SOUNDHUD_STR(SinceOrEarlier, L"Since {0} or earlier", L"至少自 {0} 起")
SOUNDHUD_STR(EndedLastedAtLeast, L"Ended {0}, lasted at least {1}", L"{0} 结束，至少持续 {1}")
SOUNDHUD_STR(AtLasted, L"{0}, lasted {1}", L"{0}，持续 {1}")
SOUNDHUD_STR(Now, L"Now", L"现在")
SOUNDHUD_STR(NoAppsPlaying, L"No apps playing", L"无应用发声")
// Replay buffer
SOUNDHUD_STR(SystemAudio, L"System audio", L"系统音频")
SOUNDHUD_STR(WaitingFor, L"Waiting for {0} to play", L"等待{0}播放")
SOUNDHUD_STR(DeviceInExclusiveUse, L"Output device in exclusive use", L"输出设备被独占")
SOUNDHUD_STR(CannotRecordOneApp, L"Single app not supported", L"此版本 Windows 不支持录制单个应用")
SOUNDHUD_STR(CouldNotRecord, L"Couldn't record", L"录制出错")
SOUNDHUD_STR(AppClosed, L"{0} closed", L"{0}已退出")
SOUNDHUD_STR(AppMuted, L"{0} muted", L"{0}已静音")
SOUNDHUD_STR(RecordingMutedByAnotherApp, L"Recording muted by another app", L"录制被其他应用静音")
SOUNDHUD_STR(Save, L"Save", L"保存")
SOUNDHUD_STR(SaveLast, L"Save last {0}", L"保存最近 {0}")
SOUNDHUD_STR(Saving, L"Saving", L"正在保存")
SOUNDHUD_STR(OpenFolder, L"Open folder", L"打开文件夹")
SOUNDHUD_STR(SourceIs, L"Source: {0}", L"来源：{0}")
SOUNDHUD_STR(BeforeSwitching, L"{0} before switching", L"切换前的 {0}")
SOUNDHUD_STR(FileNotThere, L"File not found", L"文件不存在")
SOUNDHUD_STR(Silent, L"Silent", L"无声")
SOUNDHUD_STR(Saved, L"Saved", L"已保存")
// Microphone: the panel, the sectors of the wheel, what is said about it, and the widget
SOUNDHUD_STR(Microphone, L"Microphone", L"麦克风")
SOUNDHUD_STR(RailMicrophone, L"Mic", L"麦克风")
SOUNDHUD_STR(NoMicrophone, L"No microphone", L"无麦克风")
SOUNDHUD_STR(PushToTalk, L"Push to talk", L"按住说话")
SOUNDHUD_STR(MuteMicrophone, L"Mute microphone", L"静音麦克风")
SOUNDHUD_STR(InputVolume, L"Input volume", L"录入音量")
SOUNDHUD_STR(MicrophoneUsedBy, L"{0} is using the microphone", L"{0} 正在使用麦克风")
SOUNDHUD_STR(ListSeparator, L", ", L"、")
SOUNDHUD_STR(NoMicrophonePermission, L"No microphone permission", L"无麦克风权限")
SOUNDHUD_STR(MicrophoneInExclusiveUse, L"Microphone in exclusive use", L"麦克风被独占")
// Trying it out: what the button says in the meantime, and what came of it. {0} and {1} are like -21: how loud the voice was
// and the room.
SOUNDHUD_STR(Listen, L"Listen", L"侦听")
SOUNDHUD_STR(Test, L"Test", L"试音")
SOUNDHUD_STR(Recording, L"Recording", L"正在录音")
SOUNDHUD_STR(PlayingBack, L"Playing back", L"正在回放")
SOUNDHUD_STR(LevelGood, L"Level good", L"音量合适")
SOUNDHUD_STR(TooQuiet, L"Too quiet", L"音量偏低")
SOUNDHUD_STR(TooLoud, L"Too loud", L"音量过高")
SOUNDHUD_STR(BackgroundNoise, L"Background noise", L"背景噪音")
SOUNDHUD_STR(VoiceAndRoom, L"Voice {0} dB, background {1} dB", L"人声 {0} dB，背景 {1} dB")
// The voice memo: its sector, also while it records, what is said of it, and the names of its files, before the date.
SOUNDHUD_STR(VoiceMemo, L"Voice memo", L"录音备忘")
SOUNDHUD_STR(SaveMemo, L"Save memo", L"保存备忘")
SOUNDHUD_STR(MemoSaved, L"Memo saved", L"已保存备忘")
SOUNDHUD_STR(MemoFile, L"Memo", L"备忘")
// The wheel's sectors, 84 DIPs wide.
SOUNDHUD_STR(WheelMuteMicrophone, L"Mute mic", L"静音麦克风")
SOUNDHUD_STR(WheelUnmuteMicrophone, L"Unmute mic", L"取消静音")
SOUNDHUD_STR(WheelNoMicrophone, L"No mic", L"无麦克风")
SOUNDHUD_STR(WheelTestMicrophone, L"Test mic", L"试音")
SOUNDHUD_STR(WheelInput, L"Input", L"输入设备")
// Settings
SOUNDHUD_STR(OverlayBackground, L"Overlay background", L"叠层背景")
SOUNDHUD_STR(Dim, L"Dim", L"变暗")
SOUNDHUD_STR(Blur, L"Blur", L"模糊")
SOUNDHUD_STR(NoDiscreteGpu, L"No discrete GPU found; blur keeps the GPU busy while the overlay is shown",
           L"未检测到独立显卡　模糊背景在叠层显示期间持续占用显卡")
SOUNDHUD_STR(NoTransparencySolid, L"Transparency effects are off in Windows; the panels are solid", L"Windows 的透明效果已关闭　面板不透明")
SOUNDHUD_STR(NoTransparencyDimmed, L"Transparency effects are off in Windows; the background is dimmed", L"Windows 的透明效果已关闭　背景变暗")
SOUNDHUD_STR(EnergySaverSolid, L"Energy saver is on in Windows; the panels are solid", L"Windows 的节能模式已开启　面板不透明")
SOUNDHUD_STR(EnergySaverDimmed, L"Energy saver is on in Windows; the background is dimmed", L"Windows 的节能模式已开启　背景变暗")
SOUNDHUD_STR(UseBlur, L"Use blur", L"使用模糊")
SOUNDHUD_STR(Cancel, L"Cancel", L"取消")
SOUNDHUD_STR(ReplayBufferLength, L"Replay buffer length", L"回放缓冲时长")
// Named in both languages, so that whoever cannot read the one of the moment finds it.
SOUNDHUD_STR(LanguageBoth, L"Language / 语言", L"Language / 语言")
SOUNDHUD_STR(English, L"English", L"English")
SOUNDHUD_STR(Chinese, L"中文", L"中文")
// Rules: what SoundHUD does by itself when something happens, and what it says when it has
SOUNDHUD_STR(Rules, L"Rules", L"规则")
SOUNDHUD_STR(VolumeLimit, L"Volume limit", L"音量上限")
SOUNDHUD_STR(KeepAppVolumes, L"Keep app volumes", L"记住应用音量")
SOUNDHUD_STR(NewAppVolume, L"New app volume", L"新应用音量")
SOUNDHUD_STR(PauseWhenUnplugged, L"Pause when headphones are unplugged", L"拔出耳机时暂停")
SOUNDHUD_STR(AppNotificationSounds, L"App notification sounds", L"应用通知声音")
SOUNDHUD_STR(VolumeKeyNotice, L"Volume key notice", L"音量键提示")
SOUNDHUD_STR(NoAppsWithNotifications, L"No apps with notifications", L"无应用发送通知")
SOUNDHUD_STR(KeepsBeingTurnedUp, L"Keeps being turned up", L"被反复调高")
// Around every panel
SOUNDHUD_STR(Close, L"Close", L"关闭")
SOUNDHUD_STR(Expand, L"Expand", L"展开")
SOUNDHUD_STR(Collapse, L"Collapse", L"折叠")

// ---- Widgets

SOUNDHUD_STR(MoveToThisDisplay, L"Move to this display", L"移到此显示器")
SOUNDHUD_STR(Remove, L"Remove", L"删除")
SOUNDHUD_STR(Opacity, L"Opacity", L"不透明度")
SOUNDHUD_STR(Background, L"Background", L"背景")
// When the microphone widget can be seen.
SOUNDHUD_STR(ShowWhen, L"Show", L"显示")
SOUNDHUD_STR(Always, L"Always", L"始终")
SOUNDHUD_STR(WhileRecording, L"While in use", L"使用时")
SOUNDHUD_STR(WhileMuted, L"While muted", L"静音时")
SOUNDHUD_STR(HideInFullScreen, L"Hide in full screen", L"全屏时隐藏")
SOUNDHUD_STR(HideFromScreenCapture, L"Hide from screen capture", L"录屏时隐藏")
SOUNDHUD_STR(NoEffectWhileOverlayIsOpen, L"No effect while the overlay is open", L"叠层打开时不生效")
SOUNDHUD_STR(Line, L"Line", L"线条")
SOUNDHUD_STR(Filled, L"Filled", L"填充")
SOUNDHUD_STR(Bars, L"Bars", L"柱状")
SOUNDHUD_STR(Color, L"Color", L"颜色")
SOUNDHUD_STR(AccentColor, L"Accent color", L"强调色")
SOUNDHUD_STR(White, L"White", L"白色")
SOUNDHUD_STR(Thickness, L"Thickness", L"粗细")
SOUNDHUD_STR(Smoothing, L"Smoothing", L"平滑")
SOUNDHUD_STR(Mirror, L"Mirror", L"镜像")
SOUNDHUD_STR(FadeWhenSilent, L"Fade out when silent", L"无声时淡出")
SOUNDHUD_STR(WaitingForPlayback, L"Waiting for playback", L"等待播放")
// Under the name of a widget on its card, where there is room for a few words.
SOUNDHUD_STR(CannotCaptureOneApp, L"Single app not supported", L"此版本 Windows 不支持单个应用")
SOUNDHUD_STR(CouldNotGetAudio, L"Couldn't get audio", L"无法获取音频")
SOUNDHUD_STR(CaptureMutedByAnotherApp, L"Capture muted by another app", L"音频采集被其他应用静音")

// ---- Scenes: the panel, the sectors of the wheel, and what is said when one comes or goes

SOUNDHUD_STR(Scenes, L"Scenes", L"场景")
SOUNDHUD_STR(WheelScene, L"Scene", L"场景")
SOUNDHUD_STR(SceneMeeting, L"Meeting", L"会议")
SOUNDHUD_STR(SceneGame, L"Game", L"游戏")
SOUNDHUD_STR(SceneMusic, L"Music", L"音乐")
SOUNDHUD_STR(SceneMovie, L"Movie", L"影视")
SOUNDHUD_STR(SceneNight, L"Night", L"夜间")
SOUNDHUD_STR(SceneWork, L"Work", L"工作")
SOUNDHUD_STR(SceneStreaming, L"Streaming", L"直播")
SOUNDHUD_STR(AddScene, L"Add scene", L"添加场景")
SOUNDHUD_STR(EditScenes, L"Edit", L"编辑")
SOUNDHUD_STR(Back, L"Back", L"返回")
SOUNDHUD_STR(SceneIcon, L"Icon", L"图标")
SOUNDHUD_STR(UpdateToCurrent, L"Update to current", L"更新为当前状态")
SOUNDHUD_STR(InputDevice, L"Input device", L"输入设备")
// What a scene has for the microphone, beside its name.
SOUNDHUD_STR(NotMuted, L"Unmuted", L"未静音")
SOUNDHUD_STR(OneApp, L"1 app", L"1 个应用")
SOUNDHUD_STR(SomeApps, L"{0} apps", L"{0} 个应用")
// {0} is Microphone, {1} Muted or Unmuted, as above.
SOUNDHUD_STR(MicrophoneIs, L"{0}: {1}", L"{0}：{1}")
SOUNDHUD_STR(SceneOn, L"Scene on", L"场景已应用")
SOUNDHUD_STR(SceneOff, L"Scene off", L"已恢复原状")
SOUNDHUD_STR(CouldNotTurnOnScene, L"Couldn't turn on", L"场景应用失败")
// After SceneOn or SceneOff, in the same line: what is not as it is meant to be, or must not be missed.
SOUNDHUD_STR(AndAlso, L"{0}, {1}", L"{0}，{1}")
SOUNDHUD_STR(MicrophoneUnmutedInSentence, L"microphone unmuted", L"麦克风已取消静音")
SOUNDHUD_STR(DisconnectedInSentence, L"{0} disconnected", L"{0} 已断开")
SOUNDHUD_STR(CouldNotSwitchToInSentence, L"couldn't switch to {0}", L"未能切换到 {0}")

// ---- What Windows shows of SoundHUD, and what it calls the sounds it makes itself

SOUNDHUD_STR(OverlayWindow, L"SoundHUD overlay", L"SoundHUD 叠层")
SOUNDHUD_STR(WidgetWindow, L"SoundHUD widget", L"SoundHUD 挂件")
SOUNDHUD_STR(SystemSounds, L"System sounds", L"系统声音")
SOUNDHUD_STR(ProcessNumber, L"Process {0}", L"进程 {0}")

// ---- Times and lengths, with a space between the number and the unit

SOUNDHUD_STR(Seconds, L"{0} s", L"{0} 秒")
SOUNDHUD_STR(MinutesAndSeconds, L"{0} min {1} s", L"{0} 分 {1} 秒")
SOUNDHUD_STR(Minutes, L"{0} min", L"{0} 分钟")
SOUNDHUD_STR(HoursAndMinutes, L"{0} h {1} min", L"{0} 小时 {1} 分")
SOUNDHUD_STR(Hours, L"{0} h", L"{0} 小时")
SOUNDHUD_STR(DaysAndHours, L"{0} d {1} h", L"{0} 天 {1} 小时")
SOUNDHUD_STR(Days, L"{0} d", L"{0} 天")
SOUNDHUD_STR(JustNow, L"Just now", L"刚刚")
SOUNDHUD_STR(SecondsAgo, L"{0} s ago", L"{0} 秒前")
SOUNDHUD_STR(MinuteAgo, L"1 min ago", L"1 分钟前")
// {0} is the month as below, {1} the day, {2} the time on the clock.
SOUNDHUD_STR(MonthDay, L"{0} {1}", L"{0} {1} 日")
SOUNDHUD_STR(MonthDayTime, L"{0} {1}, {2}", L"{0} {1} 日 {2}")
SOUNDHUD_STR(January, L"Jan", L"1 月")
SOUNDHUD_STR(February, L"Feb", L"2 月")
SOUNDHUD_STR(March, L"Mar", L"3 月")
SOUNDHUD_STR(April, L"Apr", L"4 月")
SOUNDHUD_STR(May, L"May", L"5 月")
SOUNDHUD_STR(June, L"Jun", L"6 月")
SOUNDHUD_STR(July, L"Jul", L"7 月")
SOUNDHUD_STR(August, L"Aug", L"8 月")
SOUNDHUD_STR(September, L"Sep", L"9 月")
SOUNDHUD_STR(October, L"Oct", L"10 月")
SOUNDHUD_STR(November, L"Nov", L"11 月")
SOUNDHUD_STR(December, L"Dec", L"12 月")

// ---- The setup program

SOUNDHUD_STR(Install, L"Install", L"安装")
SOUNDHUD_STR(Reinstall, L"Reinstall", L"重新安装")
SOUNDHUD_STR(Update, L"Update", L"更新")
SOUNDHUD_STR(Uninstall, L"Uninstall", L"卸载")
SOUNDHUD_STR(Installing, L"Installing", L"正在安装")
SOUNDHUD_STR(Uninstalling, L"Uninstalling", L"正在卸载")
SOUNDHUD_STR(StartSoundHUD, L"Start SoundHUD", L"启动 SoundHUD")
SOUNDHUD_STR(Done, L"Done", L"完成")
SOUNDHUD_STR(Installed, L"Installed", L"已安装")
SOUNDHUD_STR(InstalledVersion, L"Version {0} installed", L"已安装 {0}")
SOUNDHUD_STR(Updated, L"Updated", L"已更新")
SOUNDHUD_STR(Uninstalled, L"Uninstalled", L"已卸载")
SOUNDHUD_STR(AlsoRemoveSettings, L"Also remove settings and layouts", L"同时删除设置和布局")
SOUNDHUD_STR(AdministratorPermissionRequired, L"Administrator permission required", L"需要管理员权限")
SOUNDHUD_STR(CouldNotInstall, L"Couldn't install", L"安装失败")
SOUNDHUD_STR(CouldNotUninstall, L"Couldn't uninstall", L"卸载失败")
SOUNDHUD_STR(CouldNotCloseSoundHUD, L"Couldn't close SoundHUD", L"SoundHUD 未能退出")
SOUNDHUD_STR(CouldNotCreateInstallFolder, L"Couldn't create the install folder", L"无法创建安装文件夹")
SOUNDHUD_STR(CouldNotWriteInstallFolder, L"Couldn't write to the install folder", L"无法写入安装文件夹")
SOUNDHUD_STR(CouldNotCreateTask, L"Couldn't create the scheduled task", L"无法创建计划任务")
SOUNDHUD_STR(CouldNotRemoveTask, L"Couldn't remove the scheduled task", L"无法删除计划任务")
SOUNDHUD_STR(CouldNotCreateShortcut, L"Couldn't create the Start menu entry", L"无法创建开始菜单项")
SOUNDHUD_STR(CouldNotRemoveShortcut, L"Couldn't remove the Start menu entry", L"无法删除开始菜单项")
SOUNDHUD_STR(CouldNotAddToApps, L"Couldn't add SoundHUD to installed apps", L"无法添加到应用列表")
SOUNDHUD_STR(CouldNotRemoveFromApps, L"Couldn't remove SoundHUD from installed apps", L"无法从应用列表中删除")
SOUNDHUD_STR(CouldNotRemoveInstallFolder, L"Couldn't remove the install folder", L"无法删除安装文件夹")
SOUNDHUD_STR(CouldNotRemoveSettings, L"Couldn't remove settings and layouts", L"无法删除设置和布局")
// What went wrong: {0} is Couldn't install or Couldn't uninstall, {1} the step that went wrong, {2} what Windows says.
// The step says enough in English by itself.
SOUNDHUD_STR(ProblemAt, L"{1}", L"{0}　{1}")
SOUNDHUD_STR(ProblemAtBecause, L"{1}: {2}", L"{0}　{1}：{2}")
SOUNDHUD_STR(ProblemBecause, L"{0}: {1}", L"{0}　{1}")

// ---- The sample panels, for the check modes only

SOUNDHUD_STR(SampleSettings, L"Sample settings", L"示例设置")
SOUNDHUD_STR(SampleList, L"Sample list", L"示例列表")
SOUNDHUD_STR(SampleRecording, L"Sample recording", L"示例录制")

// ---- Widgets that show a sound: the spectrum, the oscilloscope, the level meter, and what they can be set to

SOUNDHUD_STR(Spectrum, L"Spectrum", L"频谱")
SOUNDHUD_STR(Oscilloscope, L"Oscilloscope", L"示波器")
SOUNDHUD_STR(LevelMeter, L"Level meter", L"电平表")
SOUNDHUD_STR(CircleStyle, L"Ring", L"圆环")
SOUNDHUD_STR(BarCount, L"Bars", L"柱数")
SOUNDHUD_STR(Frequency, L"Frequency", L"频率轴")
SOUNDHUD_STR(Logarithmic, L"Logarithmic", L"对数")
SOUNDHUD_STR(Linear, L"Linear", L"线性")
// How much of the sound the oscilloscope shows.
SOUNDHUD_STR(Duration, L"Duration", L"时长")
SOUNDHUD_STR(Milliseconds, L"{0} ms", L"{0} 毫秒")
// That a second colour is added.
SOUNDHUD_STR(Gradient, L"Gradient", L"渐变")
SOUNDHUD_STR(Amber, L"Amber", L"琥珀色")
SOUNDHUD_STR(Green, L"Green", L"绿色")
SOUNDHUD_STR(Violet, L"Violet", L"紫色")

// ---- Audio paths: which app plays on which device, and why a Bluetooth headset sounds like a telephone

SOUNDHUD_STR(AudioPaths, L"Audio paths", L"音频通路")
SOUNDHUD_STR(RailAudioPaths, L"Paths", L"通路")
// On the headset, while Bluetooth carries all its sound as it carries a call.
SOUNDHUD_STR(CallQuality, L"Call quality", L"通话音质")
SOUNDHUD_STR(MicrophoneInUseBy, L"Microphone in use by {0}", L"麦克风被 {0} 使用")
// A button that makes another microphone the default one.
SOUNDHUD_STR(UseAsMicrophone, L"Use {0} as the microphone", L"改用 {0} 录音")

// ---- App recorder: one app and nothing else into a file

SOUNDHUD_STR(AppRecorder, L"App recorder", L"录制应用")
SOUNDHUD_STR(RailAppRecorder, L"Record", L"录制")
SOUNDHUD_STR(Record, L"Record", L"录制")
// On the button and on the wheel, with the time that has passed.
SOUNDHUD_STR(Stop, L"Stop", L"停止")
SOUNDHUD_STR(RecordingSaved, L"Recording saved", L"已保存录音")
SOUNDHUD_STR(NothingRecorded, L"Nothing recorded", L"未录到声音")
// The name of the file, with that of the app, before the date: 「Recording Spotify 2026-12-07 14-03-22.wav」.
SOUNDHUD_STR(RecordingFileOf, L"Recording {0}", L"录音 {0}")

// ---- Widgets: now playing, output device

SOUNDHUD_STR(NowPlaying, L"Now playing", L"正在播放")
SOUNDHUD_STR(FadeWhenPaused, L"Fade out when paused", L"暂停时淡出")
// How the output device widget shows the volume.
SOUNDHUD_STR(VolumeBar, L"Bar", L"条形")
SOUNDHUD_STR(VolumeAlways, L"Always show volume", L"始终显示音量")

// ---- The styles of widgets: kept as presets, copied and pasted

SOUNDHUD_STR(KeepAsPreset, L"Keep as preset", L"存为预设")
// Why the plus is off.
SOUNDHUD_STR(AlreadyAPreset, L"Already a preset", L"已是预设")
SOUNDHUD_STR(PresetsAtMost, L"{0} presets at most", L"最多 {0} 个预设")
SOUNDHUD_STR(RemovePreset, L"Remove preset", L"删除预设")
SOUNDHUD_STR(CopyStyle, L"Copy style", L"复制样式")
SOUNDHUD_STR(PasteStyle, L"Paste style", L"粘贴样式")
SOUNDHUD_STR(StyleCopied, L"Copied", L"已复制")
SOUNDHUD_STR(CouldNotCopy, L"Couldn't copy", L"复制失败")
SOUNDHUD_STR(NotAWidgetStyle, L"Not a widget style", L"不是挂件样式")
// How round the background of a widget is.
SOUNDHUD_STR(Corners, L"Corners", L"圆角")

// ---- The rail, and the list of all panels

SOUNDHUD_STR(RailAll, L"All", L"全部")
SOUNDHUD_STR(AllPanels, L"All panels", L"全部面板")
// What the star on a line of the list does, or why it does nothing.
SOUNDHUD_STR(ShowOnRail, L"Show on the rail", L"放到面板栏")
SOUNDHUD_STR(RemoveFromRail, L"Remove from the rail", L"从面板栏移除")
SOUNDHUD_STR(RailFull, L"The rail is full", L"面板栏已满")
// It is on the rail, but this screen is too low to show it there.
SOUNDHUD_STR(NoRoomOnScreen, L"No room on this screen", L"此屏幕放不下")

// ---- The wheel, arranged in its panel

// In the settings: opens that panel.
SOUNDHUD_STR(EditWheel, L"Edit", L"编辑")
// The tip of a sector: a click gives it another function.
SOUNDHUD_STR(ChangeSector, L"Change", L"更换")
// The tip of the plus in the middle, while there is room for one more.
SOUNDHUD_STR(AddSector, L"Add", L"添加")
SOUNDHUD_STR(RemoveSector, L"Remove", L"移除")
// Back to the wheel that SoundHUD comes with; and after that, back to what there was.
SOUNDHUD_STR(ResetWheel, L"Reset", L"恢复默认")
SOUNDHUD_STR(UndoReset, L"Undo", L"撤销")

// ---- The styles of the spectrum, beside Bars, Line and Ring

// Bars with a mark above each that shows how high it was a moment ago.
SOUNDHUD_STR(PeaksStyle, L"Peaks", L"峰值线")
// Cells like the lights of an amplifier.
SOUNDHUD_STR(SegmentsStyle, L"Segments", L"分段")
SOUNDHUD_STR(DotsStyle, L"Dots", L"点阵")
SOUNDHUD_STR(ReflectionStyle, L"Reflection", L"倒影")
// A soft shape round a circle.
SOUNDHUD_STR(HaloStyle, L"Halo", L"光环")

// ---- The pages of a widget's settings card

SOUNDHUD_STR(Style, L"Style", L"样式")
// Color and Background, the names of the two between them, are above.
SOUNDHUD_STR(Behavior, L"Behavior", L"行为")

// ---- What a widget can have behind it, on the page Background

SOUNDHUD_STR(BackgroundNone, L"None", L"无")
SOUNDHUD_STR(BackgroundDark, L"Dark", L"深色")
SOUNDHUD_STR(BackgroundLight, L"Light", L"浅色")
SOUNDHUD_STR(BackgroundTranslucent, L"Translucent", L"半透明")
// A dark shade of the widget's own colour, and two of them that go over into each other.
SOUNDHUD_STR(BackgroundTinted, L"Tinted", L"染色")
SOUNDHUD_STR(BackgroundGradient, L"Gradient", L"渐变")
// Nothing but a line round it.
SOUNDHUD_STR(BackgroundOutline, L"Outline", L"描边")
// The colours of the cover, of Now playing only.
SOUNDHUD_STR(BackgroundCover, L"Cover", L"封面")

// ---- The colours of a widget, on the page Color. Accent color, White, Amber, Green and Violet are above.

SOUNDHUD_STR(Blue, L"Blue", L"蓝色")
// Of the spots with a gradient: from one color to another.
SOUNDHUD_STR(GradientFromTo, L"{0} – {1}", L"{0} – {1}")
// The spot that opens the strips on which one is mixed, and then these: what they change, and which end of a gradient it is.
SOUNDHUD_STR(CustomColor, L"Custom color", L"自定义颜色")
SOUNDHUD_STR(Hue, L"Hue", L"色相")
SOUNDHUD_STR(Lightness, L"Lightness", L"明度")
SOUNDHUD_STR(StartColor, L"Start color", L"起始颜色")
SOUNDHUD_STR(EndColor, L"End color", L"结束颜色")
// Which way a gradient goes.
SOUNDHUD_STR(Direction, L"Direction", L"方向")
SOUNDHUD_STR(Vertical, L"Vertical", L"纵向")
SOUNDHUD_STR(Horizontal, L"Horizontal", L"横向")

// ---- The look of the overlay's panels, in the settings

SOUNDHUD_STR(PanelLook, L"Panel look", L"面板外观")
// A dark grey body, and what lies on it a step lighter.
SOUNDHUD_STR(LookLayers, L"Layers", L"层次")
// The screen behind is seen through the panels, blurred.
SOUNDHUD_STR(LookGlass, L"Glass", L"通透")
// A little of the accent color in every grey.
SOUNDHUD_STR(LookTinted, L"Tinted", L"染色")
