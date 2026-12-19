![SoundHUD：Windows 上的所有声音，一个热键就能掌控](docs/banner.png)

# SoundHUD

[English](README.md)

Windows 上的「声音 Game Bar」。按住热键呼出轮盘，指向一个方向再松开，即可切换输出设备、静音前台应用、只保留它的声音，或者保存最近 30 秒的声音。更细的操作在叠层上，波形、正在播放的曲目或倒计时可以常驻屏幕。闲置时不占用处理器。

支持 64 位的 Windows 11 和 Windows 10 2004 及以上版本，x64 和 ARM64。界面有英文和简体中文，跟随 Windows 的显示语言，也可以在「设置」面板中指定。[下载](https://github.com/helloyork/SoundHUD/releases/latest)

## 功能

- **轮盘**：按住 Win+Shift+Z 呼出，切换输出设备、播放/暂停、Solo、静音前台应用、隐藏挂件、保存回放、静音麦克风、打开发声记录，松开热键执行。按住热键滚动滚轮调节主音量。每一格的功能都可以在「轮盘」面板中更换，最多八格。Win+Shift+M 不打开轮盘，直接静音前台应用。
- **叠层**：Win+Shift+X 或单击托盘图标打开。应用音量（每个应用可以单独选输出设备）、输出设备、媒体、麦克风、定时、场景、发声记录、实时声源、音频通路、回放缓冲、录制应用、挂件、规则、轮盘和设置，每块面板都可以拖动、缩放和折叠，收起叠层后继续工作。
- **A/B**：两组应用轮流发声。音乐放 A，视频放 B，按一下就从一边换到另一边，两边都继续播放。
- **麦克风**：一次对所有应用静音，按住一个键说话，通话前先听听自己的声音，录一段录音备忘。
- **定时**：静音一段时间，或者到时间后让声音渐弱并暂停播放器。
- **挂件**：把正在播放的声音或麦克风显示为波形、频谱、示波器或电平表，显示曲目的封面和标题、输出设备和音量、定时的剩余时间，或者显示麦克风是否静音，位于其他窗口之上，不影响鼠标操作。样式可以存为预设，也可以复制成一行文字发给别人。
- **场景**：把开会、游戏或夜间用的设备、音量和麦克风状态存成场景，单击一次全部应用，再单击一次恢复原状。
- **规则**：每个输出设备的音量上限、记住应用音量、新应用的音量、拔出耳机时暂停，默认全部关闭。

不会自动切换设备，也不会自动静音应用。

用法（英文）：[轮盘和热键](docs/wheel.md)、[叠层、面板和挂件](docs/overlay.md)、[设置文件](docs/settings.md)。

## 安装

从 [Releases](https://github.com/helloyork/SoundHUD/releases/latest) 下载 `SoundHUD-Setup-…-x64.exe`，ARM 处理器的电脑下载 `SoundHUD-Setup-…-arm64.exe`。运行后点「安装」，在管理员权限提示中选「是」，完成后点「启动 SoundHUD」。SoundHUD 没有主窗口，只在任务栏右下角显示托盘图标；退出时右键单击托盘图标，选「退出」。

- 安装程序还没有数字签名，Windows 可能提示「Windows 已保护你的电脑」：点「更多信息」，再点「仍要运行」。管理员权限提示里显示「未知发布者」也是这个原因。
- 文件装在 `%ProgramFiles%\SoundHUD`，开始菜单和「设置 → 应用」中出现 SoundHUD。
- 安装后 SoundHUD 在登录时以管理员权限启动，不弹提示，因此以管理员身份运行的应用在前台时热键照样可用。不想随 Windows 启动，在托盘菜单中取消「登录时启动」。
- 更新：运行新版本的安装程序，点「更新」，设置和布局不变。
- 卸载：在「设置 → 应用」中卸载。勾选「同时删除设置和布局」时才删除 `%LOCALAPPDATA%\SoundHUD`；保存的回放从不删除。

不安装、直接运行 `soundhud.exe` 也可以，但它不以管理员权限运行，也不随 Windows 启动。

## 构建

需要 Visual Studio 2022 或更新版本的 C++ 生成工具（含 Windows SDK）和 CMake 3.25 以上，没有其他依赖。

```
cmake --preset x64
cmake --build build\x64 --config Release
build\x64\bin\Release\soundhud_tests.exe
```

生成 `build\x64\bin\Release\soundhud.exe` 和内含它的安装程序 `SoundHUDSetup.exe`；ARM64 用 `cmake --preset arm64`。参与开发见 [CONTRIBUTING.md](CONTRIBUTING.md)，各版本的变化见 [CHANGELOG.md](CHANGELOG.md)（均为英文）。

## 许可证

[Mozilla Public License 2.0](LICENSE)
