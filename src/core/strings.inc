// Everything Mixbar says to the user: an identifier, the English text, the Simplified Chinese text. Included by
// core/tr.h and core/tr.cpp only; see there for how they are looked up and filled in.
//
// English is the reference. How it is worded: CONTRIBUTING.md, in the spirit of Windows 11's Settings: sentence case,
// nouns and verb phrases, no full stop at the end, no "please". {0}, {1} … are the numbers and names that the code puts
// in; each language has them where it needs them. Identifiers ending in InSentence are for the middle of a sentence.
//
// MIXBAR_STR(Identifier, L"English", L"中文")

// ---- What the features and the panels are called

MIXBAR_STR(AppVolume, L"App volume", L"应用音量")
MIXBAR_STR(OutputDevices, L"Output devices", L"输出设备")
MIXBAR_STR(OutputDevice, L"Output device", L"输出设备")
// The wheel's sector of the outputs: "Output device" is wider than the top sector leaves room for.
MIXBAR_STR(WheelOutput, L"Output", L"输出设备")
MIXBAR_STR(Media, L"Media", L"媒体")
MIXBAR_STR(SoundHistory, L"Sound history", L"发声记录")
MIXBAR_STR(LiveSources, L"Live sources", L"实时声源")
MIXBAR_STR(ReplayBuffer, L"Replay buffer", L"回放缓冲")
MIXBAR_STR(Widgets, L"Widgets", L"挂件")
MIXBAR_STR(Settings, L"Settings", L"设置")
MIXBAR_STR(Overlay, L"Overlay", L"叠层")
MIXBAR_STR(Wheel, L"Wheel", L"轮盘")
MIXBAR_STR(Solo, L"Solo", L"Solo")
MIXBAR_STR(Waveform, L"Waveform", L"波形")
// On the overlay's rail, which has room for a word: the panels whose names are longer. Their titles are the tips there.
MIXBAR_STR(RailAppVolume, L"Volume", L"音量")
MIXBAR_STR(RailOutputDevices, L"Outputs", L"输出")
MIXBAR_STR(RailSoundHistory, L"History", L"记录")
MIXBAR_STR(RailLiveSources, L"Live", L"声源")
MIXBAR_STR(RailReplayBuffer, L"Replay", L"回放")

// ---- The sectors of the wheel, and its centre

MIXBAR_STR(PlayPause, L"Play/pause", L"播放/暂停")
MIXBAR_STR(Play, L"Play", L"播放")
MIXBAR_STR(Pause, L"Pause", L"暂停")
MIXBAR_STR(Previous, L"Previous", L"上一首")
MIXBAR_STR(Next, L"Next", L"下一首")
MIXBAR_STR(MuteApp, L"Mute app", L"静音应用")
MIXBAR_STR(Mute, L"Mute", L"静音")
MIXBAR_STR(Unmute, L"Unmute", L"取消静音")
MIXBAR_STR(HideWidgets, L"Hide widgets", L"隐藏挂件")
MIXBAR_STR(ShowWidgets, L"Show widgets", L"显示挂件")
MIXBAR_STR(AddWidget, L"Add widget", L"添加挂件")
MIXBAR_STR(SaveReplay, L"Save replay", L"保存回放")
MIXBAR_STR(MutedValue, L"Muted", L"静音")
MIXBAR_STR(NoOutputDevices, L"No output devices", L"无输出设备")
// In the centre of the wheel, under the value, where 88 DIPs are all there is; in a notice it is NoOutputDevices.
MIXBAR_STR(NoDevices, L"No devices", L"无输出设备")
MIXBAR_STR(NoOtherDevices, L"No other devices", L"无其他设备")
MIXBAR_STR(DeviceDisconnected, L"Disconnected", L"设备已断开")
// Under the sector of Sound history, 68 DIPs wide: who was heard last, when that was the system.
MIXBAR_STR(SystemShort, L"System", L"系统声音")
MIXBAR_STR(Off, L"Off", L"未开启")
MIXBAR_STR(NothingYet, L"Nothing yet", L"暂无记录")
MIXBAR_STR(Waiting, L"Waiting", L"等待播放")
MIXBAR_STR(Empty, L"Empty", L"缓冲为空")

// ---- Notices: what an action just did

MIXBAR_STR(NoAppInFront, L"No app in front", L"无前台应用")
MIXBAR_STR(NotUsingAudio, L"Not using audio", L"未使用音频")
MIXBAR_STR(Muted, L"Muted", L"已静音")
MIXBAR_STR(Unmuted, L"Unmuted", L"已取消静音")
MIXBAR_STR(CouldNotMute, L"Couldn't mute", L"静音失败")
MIXBAR_STR(CouldNotUnmute, L"Couldn't unmute", L"取消静音失败")
MIXBAR_STR(SoloOff, L"Solo off", L"Solo 已关闭")
MIXBAR_STR(CouldNotTurnOnSolo, L"Couldn't turn on Solo", L"Solo 开启失败")
MIXBAR_STR(ClosedSoloOff, L"Closed, Solo off", L"已退出，Solo 已关闭")
// Two groups of apps that take turns. In the others {0} is the letter of a group.
MIXBAR_STR(Ab, L"A/B", L"A/B")
MIXBAR_STR(SwitchToGroup, L"Switch to {0}", L"切换到 {0}")
MIXBAR_STR(AddToGroup, L"Add to {0}", L"加入 {0}")
MIXBAR_STR(AddedToGroup, L"Added to {0}", L"已加入 {0}")
MIXBAR_STR(RemoveFromGroup, L"Remove from {0}", L"移出 {0}")
MIXBAR_STR(AlreadyInGroup, L"Already in {0}", L"已在 {0} 中")
MIXBAR_STR(TurnOffAb, L"Turn off A/B", L"关闭 A/B")
MIXBAR_STR(ClosedAbOff, L"Closed, A/B off", L"已退出，A/B 已关闭")
MIXBAR_STR(NotSwitchedForCommunications, L"Not switched for communications", L"通话设备未切换")
MIXBAR_STR(CouldNotSwitch, L"Couldn't switch", L"切换失败")
MIXBAR_STR(OtherDevicesExcluded, L"Other devices excluded", L"其他设备已排除")
MIXBAR_STR(CurrentDevice, L"Current device", L"当前设备")
MIXBAR_STR(Disconnected, L"Disconnected", L"已断开")
MIXBAR_STR(NothingPlaying, L"Nothing playing", L"无媒体播放")
MIXBAR_STR(NoNextTrack, L"No next track", L"无下一首")
MIXBAR_STR(NoPreviousTrack, L"No previous track", L"无上一首")
MIXBAR_STR(CannotSeek, L"Can't change the position", L"无法调整进度")
MIXBAR_STR(CannotPlay, L"Can't play", L"无法播放")
MIXBAR_STR(CannotPause, L"Can't pause", L"无法暂停")
MIXBAR_STR(CannotPlayOrPause, L"Can't play or pause", L"无法播放或暂停")
MIXBAR_STR(NotResponding, L"Not responding", L"无响应")
MIXBAR_STR(ReplaySaved, L"Replay saved", L"已保存回放")
MIXBAR_STR(LengthSilent, L"{0}, silent", L"{0}，无声")
MIXBAR_STR(ReplayBufferOff, L"Replay buffer is off", L"回放缓冲未开启")
MIXBAR_STR(ReplayBufferEmpty, L"Replay buffer is empty", L"回放缓冲为空")
MIXBAR_STR(CouldNotSave, L"Couldn't save", L"保存失败")
MIXBAR_STR(DiskFull, L"Not enough disk space", L"磁盘空间不足")
MIXBAR_STR(CannotWriteToFolder, L"Can't write to the folder", L"无法写入文件夹")
MIXBAR_STR(FolderNotThere, L"Folder doesn't exist", L"文件夹不存在")
MIXBAR_STR(WriteError, L"Write error {0}", L"写入错误 {0}")
MIXBAR_STR(LessThanASecond, L"Less than 1 s", L"不足 1 秒")
// The names of the files the replay buffer saves, before the date: 「Replay 2026-12-07 14-03-22.wav」.
MIXBAR_STR(ReplayFile, L"Replay", L"回放")
MIXBAR_STR(ReplayFileOf, L"Replay {0}", L"回放 {0}")

// ---- What Mixbar says about its files and its hotkeys

MIXBAR_STR(SettingsBrokenAt, L"settings.json has an error on line {0}", L"settings.json 第 {0} 行有错误")
MIXBAR_STR(SettingsAfterItIgnored, L"Settings after it aren't applied", L"其后的设置未生效")
MIXBAR_STR(CannotOpenSettings, L"Couldn't open settings.json", L"无法打开 settings.json")
MIXBAR_STR(UsingDefaultSettings, L"Using defaults; changes won't be saved", L"使用默认设置，更改不会保存")
MIXBAR_STR(StateBroken, L"state.json is damaged", L"state.json 已损坏")
MIXBAR_STR(LayoutMayBeIncomplete, L"Layout may be incomplete", L"布局可能不完整")
MIXBAR_STR(CannotOpenState, L"Couldn't open state.json", L"无法打开 state.json")
MIXBAR_STR(LayoutNotRestored, L"Layout not restored; changes won't be saved", L"布局未恢复，更改不会保存")
MIXBAR_STR(NoPermissionToWrite, L"No permission to write", L"无写入权限")
MIXBAR_STR(ErrorNumber, L"Error {0}", L"错误 {0}")
MIXBAR_STR(CouldNotSaveSettings, L"Couldn't save settings", L"设置保存失败")
MIXBAR_STR(CouldNotSaveLayout, L"Couldn't save layout", L"布局保存失败")
// {0} is what the hotkey is for: Overlay, Mute app.
MIXBAR_STR(HotkeyInvalid, L"{0} hotkey “{1}” isn't valid", L"{0}热键「{1}」无效")
MIXBAR_STR(HotkeyOff, L"{0} hotkey is off", L"{0}热键未启用")
MIXBAR_STR(UsingKeys, L"Using {0}", L"使用 {0}")
MIXBAR_STR(HotkeySameAsWheel, L"{0} hotkey is the same as the wheel's", L"{0}热键与轮盘相同")
// {1} is the other hotkey, in the middle of a sentence: overlay. A notice has room for this and HotkeyOff in one line.
MIXBAR_STR(HotkeySameAsHotkey, L"{0} hotkey is the same as the {1}'s", L"{0}热键与{1}热键相同")
MIXBAR_STR(OverlayInSentence, L"overlay", L"叠层")
MIXBAR_STR(MuteAppInSentence, L"mute app", L"静音应用")
// The control that takes the next key: what it says while it waits, without a key, and the tip of its button.
MIXBAR_STR(PressAKey, L"Press a key", L"按下按键")
MIXBAR_STR(NoKey, L"None", L"无")
// For a moment, after a key that cannot be chosen.
MIXBAR_STR(KeyNotAvailable, L"Not available", L"不可用")
MIXBAR_STR(ClearKey, L"Clear", L"清除")
// Keys, where they are not called what is printed on them. {0} is Ctrl, Alt, Shift or Win; or a number, for a key without a name.
MIXBAR_STR(LeftKey, L"Left {0}", L"左 {0}")
MIXBAR_STR(RightKey, L"Right {0}", L"右 {0}")
MIXBAR_STR(SpaceKey, L"Space", L"空格")
MIXBAR_STR(VolumeUpKey, L"Volume up", L"音量增大")
MIXBAR_STR(VolumeDownKey, L"Volume down", L"音量减小")
MIXBAR_STR(VolumeMuteKey, L"Volume mute", L"静音")
MIXBAR_STR(KeyNumber, L"Key {0}", L"按键 {0}")
MIXBAR_STR(UnknownSector, L"Unknown sector “{0}”", L"未知扇区「{0}」")
MIXBAR_STR(WheelSectorsInSettings, L"wheel.sectors in settings.json", L"settings.json 的 wheel.sectors")
MIXBAR_STR(StartAtSignIn, L"Start at sign-in", L"登录时启动")
MIXBAR_STR(CouldNotChange, L"Couldn't change", L"更改失败")
MIXBAR_STR(Exit, L"Exit", L"退出")
// In message boxes, which stay until they are answered.
MIXBAR_STR(NoHotkeys, L"Couldn't install the keyboard hook; hotkeys aren't available", L"无法安装键盘钩子，热键不可用")
MIXBAR_STR(CannotStart, L"Mixbar couldn't start: the wheel window or the graphics device couldn't be created\n\nLog: {0}",
           L"Mixbar 无法启动：创建轮盘窗口或图形设备失败\n\n日志：{0}")

// ---- In the panels

// App volume
MIXBAR_STR(MasterVolume, L"Master volume", L"主音量")
MIXBAR_STR(Closed, L"Closed", L"已退出")
MIXBAR_STR(NoAppsUsingAudio, L"No apps using audio", L"无应用使用音频")
MIXBAR_STR(TurnOffSolo, L"Turn off Solo", L"关闭 Solo")
// Output devices
MIXBAR_STR(DefaultForCommunications, L"Default for communications", L"通话设备")
MIXBAR_STR(IncludeInWheelSwitching, L"Include in wheel switching", L"加入轮盘切换")
MIXBAR_STR(ExcludeFromWheelSwitching, L"Exclude from wheel switching", L"从轮盘切换中排除")
MIXBAR_STR(Display, L"Display", L"显示器")
// The output device of an app, in App volume: in the list of devices, and the tips of the button that opens it.
MIXBAR_STR(FollowDefault, L"Default", L"跟随默认")
MIXBAR_STR(OutputDeviceDefault, L"Output device: default", L"输出设备：跟随默认")
MIXBAR_STR(PlaysOn, L"Plays on {0}", L"输出到 {0}")
MIXBAR_STR(DeviceAway, L"{0}, disconnected", L"{0}，已断开")
// What the current output device is set to. {0} is 44.1 or 48, {1} 16 or 24.
MIXBAR_STR(SampleFormatWords, L"{0} kHz, {1}-bit", L"{0} kHz，{1} 位")
MIXBAR_STR(ExclusiveMode, L"Exclusive mode", L"独占模式")
MIXBAR_STR(CouldNotChangeFormat, L"Couldn't change the format", L"格式更改失败")
// Media
MIXBAR_STR(Auto, L"Auto", L"自动")
// Timers: the panel, its two halves, which are sectors of the wheel as well, and the widget
MIXBAR_STR(Timers, L"Timers", L"定时")
MIXBAR_STR(TimedMute, L"Timed mute", L"临时静音")
MIXBAR_STR(SleepTimer, L"Sleep timer", L"睡眠定时")
MIXBAR_STR(Countdown, L"Countdown", L"倒计时")
MIXBAR_STR(Start, L"Start", L"开始")
// {0} is a time with its unit: 14 min left, 45 s left.
MIXBAR_STR(TimeLeft, L"{0} left", L"剩余 {0}")
MIXBAR_STR(Shorter, L"Shorter", L"缩短")
MIXBAR_STR(Longer, L"Longer", L"延长")
MIXBAR_STR(AlreadyMuted, L"Already muted", L"已处于静音")
MIXBAR_STR(PlaybackPaused, L"Playback paused", L"已暂停播放")
// Somebody ended it before its time; Off above is for what is not on.
MIXBAR_STR(TurnedOff, L"Off", L"已关闭")
// Sound history and live sources
MIXBAR_STR(PlayingNow, L"Playing now", L"正在发声")
MIXBAR_STR(Since, L"Since {0}", L"自 {0} 起")
MIXBAR_STR(SinceOrEarlier, L"Since {0} or earlier", L"至少自 {0} 起")
MIXBAR_STR(EndedLastedAtLeast, L"Ended {0}, lasted at least {1}", L"{0} 结束，至少持续 {1}")
MIXBAR_STR(AtLasted, L"{0}, lasted {1}", L"{0}，持续 {1}")
MIXBAR_STR(Now, L"Now", L"现在")
MIXBAR_STR(NoAppsPlaying, L"No apps playing", L"无应用发声")
// Replay buffer
MIXBAR_STR(SystemAudio, L"System audio", L"系统音频")
MIXBAR_STR(WaitingFor, L"Waiting for {0} to play", L"等待{0}播放")
MIXBAR_STR(DeviceInExclusiveUse, L"Output device in exclusive use", L"输出设备被独占")
MIXBAR_STR(CannotRecordOneApp, L"Single app not supported", L"此版本 Windows 不支持录制单个应用")
MIXBAR_STR(CouldNotRecord, L"Couldn't record", L"录制出错")
MIXBAR_STR(AppClosed, L"{0} closed", L"{0}已退出")
MIXBAR_STR(AppMuted, L"{0} muted", L"{0}已静音")
MIXBAR_STR(RecordingMutedByAnotherApp, L"Recording muted by another app", L"录制被其他应用静音")
MIXBAR_STR(Save, L"Save", L"保存")
MIXBAR_STR(SaveLast, L"Save last {0}", L"保存最近 {0}")
MIXBAR_STR(Saving, L"Saving", L"正在保存")
MIXBAR_STR(OpenFolder, L"Open folder", L"打开文件夹")
MIXBAR_STR(SourceIs, L"Source: {0}", L"来源：{0}")
MIXBAR_STR(BeforeSwitching, L"{0} before switching", L"切换前的 {0}")
MIXBAR_STR(FileNotThere, L"File not found", L"文件不存在")
MIXBAR_STR(Silent, L"Silent", L"无声")
MIXBAR_STR(Saved, L"Saved", L"已保存")
// Microphone: the panel, the sectors of the wheel, what is said about it, and the widget
MIXBAR_STR(Microphone, L"Microphone", L"麦克风")
MIXBAR_STR(RailMicrophone, L"Mic", L"麦克风")
MIXBAR_STR(NoMicrophone, L"No microphone", L"无麦克风")
MIXBAR_STR(PushToTalk, L"Push to talk", L"按住说话")
MIXBAR_STR(MuteMicrophone, L"Mute microphone", L"静音麦克风")
MIXBAR_STR(InputVolume, L"Input volume", L"录入音量")
MIXBAR_STR(MicrophoneUsedBy, L"{0} is using the microphone", L"{0} 正在使用麦克风")
MIXBAR_STR(ListSeparator, L", ", L"、")
MIXBAR_STR(NoMicrophonePermission, L"No microphone permission", L"无麦克风权限")
MIXBAR_STR(MicrophoneInExclusiveUse, L"Microphone in exclusive use", L"麦克风被独占")
// Trying it out: what the button says in the meantime, and what came of it. {0} and {1} are like -21: how loud the voice was
// and the room.
MIXBAR_STR(Listen, L"Listen", L"侦听")
MIXBAR_STR(Test, L"Test", L"试音")
MIXBAR_STR(Recording, L"Recording", L"正在录音")
MIXBAR_STR(PlayingBack, L"Playing back", L"正在回放")
MIXBAR_STR(LevelGood, L"Level good", L"音量合适")
MIXBAR_STR(TooQuiet, L"Too quiet", L"音量偏低")
MIXBAR_STR(TooLoud, L"Too loud", L"音量过高")
MIXBAR_STR(BackgroundNoise, L"Background noise", L"背景噪音")
MIXBAR_STR(VoiceAndRoom, L"Voice {0} dB, background {1} dB", L"人声 {0} dB，背景 {1} dB")
// The voice memo: its sector, also while it records, what is said of it, and the names of its files, before the date.
MIXBAR_STR(VoiceMemo, L"Voice memo", L"录音备忘")
MIXBAR_STR(SaveMemo, L"Save memo", L"保存备忘")
MIXBAR_STR(MemoSaved, L"Memo saved", L"已保存备忘")
MIXBAR_STR(MemoFile, L"Memo", L"备忘")
// The wheel's sectors, 84 DIPs wide.
MIXBAR_STR(WheelMuteMicrophone, L"Mute mic", L"静音麦克风")
MIXBAR_STR(WheelUnmuteMicrophone, L"Unmute mic", L"取消静音")
MIXBAR_STR(WheelNoMicrophone, L"No mic", L"无麦克风")
MIXBAR_STR(WheelTestMicrophone, L"Test mic", L"试音")
MIXBAR_STR(WheelInput, L"Input", L"输入设备")
// Settings
MIXBAR_STR(OverlayBackground, L"Overlay background", L"叠层背景")
MIXBAR_STR(Dim, L"Dim", L"变暗")
MIXBAR_STR(Blur, L"Blur", L"模糊")
MIXBAR_STR(NoDiscreteGpu, L"No discrete GPU found; blur keeps the GPU busy while the overlay is shown",
           L"未检测到独立显卡　模糊背景在叠层显示期间持续占用显卡")
MIXBAR_STR(UseBlur, L"Use blur", L"使用模糊")
MIXBAR_STR(Cancel, L"Cancel", L"取消")
MIXBAR_STR(ReplayBufferLength, L"Replay buffer length", L"回放缓冲时长")
// Named in both languages, so that whoever cannot read the one of the moment finds it.
MIXBAR_STR(LanguageBoth, L"Language / 语言", L"Language / 语言")
MIXBAR_STR(English, L"English", L"English")
MIXBAR_STR(Chinese, L"中文", L"中文")
// Rules: what Mixbar does by itself when something happens, and what it says when it has
MIXBAR_STR(Rules, L"Rules", L"规则")
MIXBAR_STR(VolumeLimit, L"Volume limit", L"音量上限")
MIXBAR_STR(KeepAppVolumes, L"Keep app volumes", L"记住应用音量")
MIXBAR_STR(NewAppVolume, L"New app volume", L"新应用音量")
MIXBAR_STR(PauseWhenUnplugged, L"Pause when headphones are unplugged", L"拔出耳机时暂停")
MIXBAR_STR(AppNotificationSounds, L"App notification sounds", L"应用通知声音")
MIXBAR_STR(VolumeKeyNotice, L"Volume key notice", L"音量键提示")
MIXBAR_STR(NoAppsWithNotifications, L"No apps with notifications", L"无应用发送通知")
MIXBAR_STR(KeepsBeingTurnedUp, L"Keeps being turned up", L"被反复调高")
// Around every panel
MIXBAR_STR(Close, L"Close", L"关闭")
MIXBAR_STR(Expand, L"Expand", L"展开")
MIXBAR_STR(Collapse, L"Collapse", L"折叠")

// ---- Widgets

MIXBAR_STR(MoveToThisDisplay, L"Move to this display", L"移到此显示器")
MIXBAR_STR(Remove, L"Remove", L"删除")
MIXBAR_STR(Opacity, L"Opacity", L"不透明度")
MIXBAR_STR(Background, L"Background", L"背景")
// When the microphone widget can be seen.
MIXBAR_STR(ShowWhen, L"Show", L"显示")
MIXBAR_STR(Always, L"Always", L"始终")
MIXBAR_STR(WhileRecording, L"While in use", L"使用时")
MIXBAR_STR(WhileMuted, L"While muted", L"静音时")
MIXBAR_STR(HideInFullScreen, L"Hide in full screen", L"全屏时隐藏")
MIXBAR_STR(HideFromScreenCapture, L"Hide from screen capture", L"录屏时隐藏")
MIXBAR_STR(NoEffectWhileOverlayIsOpen, L"No effect while the overlay is open", L"叠层打开时不生效")
MIXBAR_STR(Line, L"Line", L"线条")
MIXBAR_STR(Filled, L"Filled", L"填充")
MIXBAR_STR(Bars, L"Bars", L"柱状")
MIXBAR_STR(Source, L"Source", L"来源")
MIXBAR_STR(Color, L"Color", L"颜色")
MIXBAR_STR(AccentColor, L"Accent color", L"强调色")
MIXBAR_STR(White, L"White", L"白色")
MIXBAR_STR(Thickness, L"Thickness", L"粗细")
MIXBAR_STR(Smoothing, L"Smoothing", L"平滑")
MIXBAR_STR(Mirror, L"Mirror", L"镜像")
MIXBAR_STR(FadeWhenSilent, L"Fade out when silent", L"无声时淡出")
MIXBAR_STR(WaitingForPlayback, L"Waiting for playback", L"等待播放")
// Beside the name of a widget on its card, where there is room for a few words.
MIXBAR_STR(CannotCaptureOneApp, L"Single app not supported", L"此版本 Windows 不支持单个应用")
MIXBAR_STR(CouldNotGetAudio, L"Couldn't get audio", L"无法获取音频")
MIXBAR_STR(CaptureMutedByAnotherApp, L"Capture muted by another app", L"音频采集被其他应用静音")

// ---- Scenes: the panel, the sectors of the wheel, and what is said when one comes or goes

MIXBAR_STR(Scenes, L"Scenes", L"场景")
MIXBAR_STR(WheelScene, L"Scene", L"场景")
MIXBAR_STR(SceneMeeting, L"Meeting", L"会议")
MIXBAR_STR(SceneGame, L"Game", L"游戏")
MIXBAR_STR(SceneMusic, L"Music", L"音乐")
MIXBAR_STR(SceneMovie, L"Movie", L"影视")
MIXBAR_STR(SceneNight, L"Night", L"夜间")
MIXBAR_STR(SceneWork, L"Work", L"工作")
MIXBAR_STR(SceneStreaming, L"Streaming", L"直播")
MIXBAR_STR(AddScene, L"Add scene", L"添加场景")
MIXBAR_STR(EditScenes, L"Edit", L"编辑")
MIXBAR_STR(Back, L"Back", L"返回")
MIXBAR_STR(SceneIcon, L"Icon", L"图标")
MIXBAR_STR(UpdateToCurrent, L"Update to current", L"更新为当前状态")
MIXBAR_STR(InputDevice, L"Input device", L"输入设备")
// What a scene has for the microphone, beside its name.
MIXBAR_STR(NotMuted, L"Unmuted", L"未静音")
MIXBAR_STR(OneApp, L"1 app", L"1 个应用")
MIXBAR_STR(SomeApps, L"{0} apps", L"{0} 个应用")
// {0} is Microphone, {1} Muted or Unmuted, as above.
MIXBAR_STR(MicrophoneIs, L"{0}: {1}", L"{0}：{1}")
MIXBAR_STR(SceneOn, L"Scene on", L"场景已应用")
MIXBAR_STR(SceneOff, L"Scene off", L"已恢复原状")
MIXBAR_STR(CouldNotTurnOnScene, L"Couldn't turn on", L"场景应用失败")
// After SceneOn or SceneOff, in the same line: what is not as it is meant to be, or must not be missed.
MIXBAR_STR(AndAlso, L"{0}, {1}", L"{0}，{1}")
MIXBAR_STR(MicrophoneUnmutedInSentence, L"microphone unmuted", L"麦克风已取消静音")
MIXBAR_STR(DisconnectedInSentence, L"{0} disconnected", L"{0} 已断开")
MIXBAR_STR(CouldNotSwitchToInSentence, L"couldn't switch to {0}", L"未能切换到 {0}")

// ---- What Windows shows of Mixbar, and what it calls the sounds it makes itself

MIXBAR_STR(OverlayWindow, L"Mixbar overlay", L"Mixbar 叠层")
MIXBAR_STR(WidgetWindow, L"Mixbar widget", L"Mixbar 挂件")
MIXBAR_STR(SystemSounds, L"System sounds", L"系统声音")
MIXBAR_STR(ProcessNumber, L"Process {0}", L"进程 {0}")

// ---- Times and lengths, with a space between the number and the unit

MIXBAR_STR(Seconds, L"{0} s", L"{0} 秒")
MIXBAR_STR(MinutesAndSeconds, L"{0} min {1} s", L"{0} 分 {1} 秒")
MIXBAR_STR(Minutes, L"{0} min", L"{0} 分钟")
MIXBAR_STR(HoursAndMinutes, L"{0} h {1} min", L"{0} 小时 {1} 分")
MIXBAR_STR(Hours, L"{0} h", L"{0} 小时")
MIXBAR_STR(DaysAndHours, L"{0} d {1} h", L"{0} 天 {1} 小时")
MIXBAR_STR(Days, L"{0} d", L"{0} 天")
MIXBAR_STR(JustNow, L"Just now", L"刚刚")
MIXBAR_STR(SecondsAgo, L"{0} s ago", L"{0} 秒前")
MIXBAR_STR(MinuteAgo, L"1 min ago", L"1 分钟前")
// {0} is the month as below, {1} the day, {2} the time on the clock.
MIXBAR_STR(MonthDay, L"{0} {1}", L"{0} {1} 日")
MIXBAR_STR(MonthDayTime, L"{0} {1}, {2}", L"{0} {1} 日 {2}")
MIXBAR_STR(January, L"Jan", L"1 月")
MIXBAR_STR(February, L"Feb", L"2 月")
MIXBAR_STR(March, L"Mar", L"3 月")
MIXBAR_STR(April, L"Apr", L"4 月")
MIXBAR_STR(May, L"May", L"5 月")
MIXBAR_STR(June, L"Jun", L"6 月")
MIXBAR_STR(July, L"Jul", L"7 月")
MIXBAR_STR(August, L"Aug", L"8 月")
MIXBAR_STR(September, L"Sep", L"9 月")
MIXBAR_STR(October, L"Oct", L"10 月")
MIXBAR_STR(November, L"Nov", L"11 月")
MIXBAR_STR(December, L"Dec", L"12 月")

// ---- The setup program

MIXBAR_STR(Install, L"Install", L"安装")
MIXBAR_STR(Reinstall, L"Reinstall", L"重新安装")
MIXBAR_STR(Update, L"Update", L"更新")
MIXBAR_STR(Uninstall, L"Uninstall", L"卸载")
MIXBAR_STR(Installing, L"Installing", L"正在安装")
MIXBAR_STR(Uninstalling, L"Uninstalling", L"正在卸载")
MIXBAR_STR(StartMixbar, L"Start Mixbar", L"启动 Mixbar")
MIXBAR_STR(Done, L"Done", L"完成")
MIXBAR_STR(Installed, L"Installed", L"已安装")
MIXBAR_STR(InstalledVersion, L"Version {0} installed", L"已安装 {0}")
MIXBAR_STR(Updated, L"Updated", L"已更新")
MIXBAR_STR(Uninstalled, L"Uninstalled", L"已卸载")
MIXBAR_STR(AlsoRemoveSettings, L"Also remove settings and layouts", L"同时删除设置和布局")
MIXBAR_STR(AdministratorPermissionRequired, L"Administrator permission required", L"需要管理员权限")
MIXBAR_STR(CouldNotInstall, L"Couldn't install", L"安装失败")
MIXBAR_STR(CouldNotUninstall, L"Couldn't uninstall", L"卸载失败")
MIXBAR_STR(CouldNotCloseMixbar, L"Couldn't close Mixbar", L"Mixbar 未能退出")
MIXBAR_STR(CouldNotCreateInstallFolder, L"Couldn't create the install folder", L"无法创建安装文件夹")
MIXBAR_STR(CouldNotWriteInstallFolder, L"Couldn't write to the install folder", L"无法写入安装文件夹")
MIXBAR_STR(CouldNotCreateTask, L"Couldn't create the scheduled task", L"无法创建计划任务")
MIXBAR_STR(CouldNotRemoveTask, L"Couldn't remove the scheduled task", L"无法删除计划任务")
MIXBAR_STR(CouldNotCreateShortcut, L"Couldn't create the Start menu entry", L"无法创建开始菜单项")
MIXBAR_STR(CouldNotRemoveShortcut, L"Couldn't remove the Start menu entry", L"无法删除开始菜单项")
MIXBAR_STR(CouldNotAddToApps, L"Couldn't add Mixbar to installed apps", L"无法添加到应用列表")
MIXBAR_STR(CouldNotRemoveFromApps, L"Couldn't remove Mixbar from installed apps", L"无法从应用列表中删除")
MIXBAR_STR(CouldNotRemoveInstallFolder, L"Couldn't remove the install folder", L"无法删除安装文件夹")
MIXBAR_STR(CouldNotRemoveSettings, L"Couldn't remove settings and layouts", L"无法删除设置和布局")
// What went wrong: {0} is Couldn't install or Couldn't uninstall, {1} the step that went wrong, {2} what Windows says.
// The step says enough in English by itself.
MIXBAR_STR(ProblemAt, L"{1}", L"{0}　{1}")
MIXBAR_STR(ProblemAtBecause, L"{1}: {2}", L"{0}　{1}：{2}")
MIXBAR_STR(ProblemBecause, L"{0}: {1}", L"{0}　{1}")

// ---- The sample panels, for the check modes only

MIXBAR_STR(SampleSettings, L"Sample settings", L"示例设置")
MIXBAR_STR(SampleList, L"Sample list", L"示例列表")
MIXBAR_STR(SampleRecording, L"Sample recording", L"示例录制")

// ---- Widgets that show a sound: the spectrum, the oscilloscope, the level meter, and what they can be set to

MIXBAR_STR(Spectrum, L"Spectrum", L"频谱")
MIXBAR_STR(Oscilloscope, L"Oscilloscope", L"示波器")
MIXBAR_STR(LevelMeter, L"Level meter", L"电平表")
MIXBAR_STR(CircleStyle, L"Ring", L"圆环")
MIXBAR_STR(BarCount, L"Bars", L"柱数")
MIXBAR_STR(Frequency, L"Frequency", L"频率轴")
MIXBAR_STR(Logarithmic, L"Logarithmic", L"对数")
MIXBAR_STR(Linear, L"Linear", L"线性")
// How much of the sound the oscilloscope shows.
MIXBAR_STR(Duration, L"Duration", L"时长")
MIXBAR_STR(Milliseconds, L"{0} ms", L"{0} 毫秒")
// The second colour, and that there is none.
MIXBAR_STR(Gradient, L"Gradient", L"渐变")
MIXBAR_STR(NoGradient, L"None", L"无")
MIXBAR_STR(Amber, L"Amber", L"琥珀色")
MIXBAR_STR(Green, L"Green", L"绿色")
MIXBAR_STR(Violet, L"Violet", L"紫色")

// ---- Audio paths: which app plays on which device, and why a Bluetooth headset sounds like a telephone

MIXBAR_STR(AudioPaths, L"Audio paths", L"音频通路")
MIXBAR_STR(RailAudioPaths, L"Paths", L"通路")
// On the headset, while Bluetooth carries all its sound as it carries a call.
MIXBAR_STR(CallQuality, L"Call quality", L"通话音质")
MIXBAR_STR(MicrophoneInUseBy, L"Microphone in use by {0}", L"麦克风被 {0} 使用")
// A button that makes another microphone the default one.
MIXBAR_STR(UseAsMicrophone, L"Use {0} as the microphone", L"改用 {0} 录音")

// ---- App recorder: one app and nothing else into a file

MIXBAR_STR(AppRecorder, L"App recorder", L"录制应用")
MIXBAR_STR(RailAppRecorder, L"Record", L"录制")
MIXBAR_STR(Record, L"Record", L"录制")
// On the button and on the wheel, with the time that has passed.
MIXBAR_STR(Stop, L"Stop", L"停止")
MIXBAR_STR(RecordingSaved, L"Recording saved", L"已保存录音")
MIXBAR_STR(NothingRecorded, L"Nothing recorded", L"未录到声音")
// The name of the file, with that of the app, before the date: 「Recording Spotify 2026-12-07 14-03-22.wav」.
MIXBAR_STR(RecordingFileOf, L"Recording {0}", L"录音 {0}")

// ---- Widgets: now playing, output device

MIXBAR_STR(NowPlaying, L"Now playing", L"正在播放")
MIXBAR_STR(FadeWhenPaused, L"Fade out when paused", L"暂停时淡出")
// How the output device widget shows the volume.
MIXBAR_STR(VolumeBar, L"Bar", L"条形")
MIXBAR_STR(VolumeAlways, L"Always show volume", L"始终显示音量")

// ---- The styles of widgets: kept as presets, copied and pasted

MIXBAR_STR(Presets, L"Presets", L"预设")
MIXBAR_STR(KeepAsPreset, L"Keep as preset", L"存为预设")
// Why the plus is off.
MIXBAR_STR(AlreadyAPreset, L"Already a preset", L"已是预设")
MIXBAR_STR(PresetsAtMost, L"{0} presets at most", L"最多 {0} 个预设")
MIXBAR_STR(RemovePreset, L"Remove preset", L"删除预设")
MIXBAR_STR(CopyStyle, L"Copy style", L"复制样式")
MIXBAR_STR(PasteStyle, L"Paste style", L"粘贴样式")
MIXBAR_STR(StyleCopied, L"Copied", L"已复制")
MIXBAR_STR(CouldNotCopy, L"Couldn't copy", L"复制失败")
MIXBAR_STR(NotAWidgetStyle, L"Not a widget style", L"不是挂件样式")
// How round the background of a widget is, with the number.
MIXBAR_STR(Corners, L"Corners: {0}", L"圆角：{0}")

// ---- The rail, and the list of all panels

MIXBAR_STR(RailAll, L"All", L"全部")
MIXBAR_STR(AllPanels, L"All panels", L"全部面板")
// What the star on a line of the list does, or why it does nothing.
MIXBAR_STR(ShowOnRail, L"Show on the rail", L"放到面板栏")
MIXBAR_STR(RemoveFromRail, L"Remove from the rail", L"从面板栏移除")
MIXBAR_STR(RailFull, L"The rail is full", L"面板栏已满")
// It is on the rail, but this screen is too low to show it there.
MIXBAR_STR(NoRoomOnScreen, L"No room on this screen", L"此屏幕放不下")

// ---- The wheel, arranged in its panel

// In the settings: opens that panel.
MIXBAR_STR(EditWheel, L"Edit", L"编辑")
// The tip of a sector: a click gives it another function.
MIXBAR_STR(ChangeSector, L"Change", L"更换")
// The tip of the plus in the middle, while there is room for one more.
MIXBAR_STR(AddSector, L"Add", L"添加")
MIXBAR_STR(RemoveSector, L"Remove", L"移除")
// Back to the wheel that Mixbar comes with; and after that, back to what there was.
MIXBAR_STR(ResetWheel, L"Reset", L"恢复默认")
MIXBAR_STR(UndoReset, L"Undo", L"撤销")
