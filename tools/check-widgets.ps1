# Checks the widgets as they are used, in a real SoundHUD: added, moved, set up, hidden, shown, and there again after a
# restart. Then one each of the spectrum, the oscilloscope and the level meter, with a tone whose place and level are known.
# Then the countdown, with the timers it shows: their sectors, their panel, and what is kept of them. Then the widgets of
# what is playing and of the output device. At last ready-made looks and presets: used, kept, copied, pasted and removed. A
# file in <Work>\data takes the place of the clipboard, which is the user's.
#
#   tools\check-widgets.ps1 -Work D:\tmp\soundhud-widgets [-Cost | -EachKind | -Presets] [-Language en|zh-CN]
#                           [-Device <part of an output's id>]
#
# SoundHUD runs on a hidden desktop with data of its own, sees no programs but copies of tone.exe (--sessions-under), and
# its windows get the messages that the keyboard hook and the mouse would send. Nothing is pressed or moved on the user's
# desktop, and no panel is open but Widgets and Timers. The timers would mute the device people listen to; a SoundHUD that is
# started for a check is refused that, and this is the place to see that it is, and that it says so.
#
# A new widget that shows a sound listens to everything the computer plays, so for a few seconds this one does too. It keeps nothing, and
# there are no pictures before it has been given one of the tones to listen to.
#
# Prints a line for each step and ends with the number of steps that went wrong. Pictures are in <Work>\*.png. What a
# window of a hidden desktop cannot show: Windows gives none of them the focus, so "takes no focus" is only known from
# the styles, and no program is ever in front, so hiding behind a full-screen program is left to the unit tests.
#
# It sees no players either, as a check is nobody's to show what somebody listens to: what the widget makes of one is for the
# unit tests and "widgets.exe playing", and that it stays away here is checked. The output device is the real one.
#
# -Device has the tones play on another output than the default one: one that nobody listens to (probe.exe outputs). What the
# sleep timer does when something still plays cannot be seen then.
#
# Four minutes. -Presets checks nothing but the presets, without any tone, in half a minute. -EachKind measures what SoundHUD uses with one of each kind of widget that shows a sound: while there
# is some, in silence and hidden, and what it holds after all of them have come and gone many times (seven minutes). -Cost
# measures the waveform, one and three of them, a timer that runs and the countdown, and what SoundHUD holds after a waveform
# has come and gone many times (five minutes). These widgets draw with DWM's frames, so both start with how often there is
# one: when the monitors are off it is about four times a second, and the numbers say nothing about a screen that is on.
param(
    [Parameter(Mandatory)][string]$Work,
    [string]$Bin = '',  # build\x64\bin\Release of this checkout
    [switch]$Cost,
    [switch]$EachKind,
    [switch]$Presets,
    [string]$Device = '',
    [ValidateSet('en', 'zh-CN')][string]$Language = 'en',  # what SoundHUD speaks: written into its settings.json
    [switch]$Inner
)
$ErrorActionPreference = 'Stop'
if (-not $Bin) { $Bin = Join-Path $PSScriptRoot '..\build\x64\bin\Release' }
$Bin = (Resolve-Path -LiteralPath $Bin).Path
New-Item -ItemType Directory -Force "$Work\tones", "$Work\data" | Out-Null
$Work = (Resolve-Path -LiteralPath $Work).Path
$tones = "$Work\tones"
$data = "$Work\data"

. "$PSScriptRoot\sound-watch.ps1"
$heard = Get-Sound  # both here and on the hidden desktop: what SoundHUD must leave alone

if (-not $Inner) {
    foreach ($name in 'music', 'game') { Copy-Item "$Bin\tone.exe" "$tones\$name.exe" -Force }
    foreach ($old in 'result.txt', 'data\state.json', 'data\soundhud.log', 'data\clipboard.txt') { if (Test-Path "$Work\$old") { Remove-Item "$Work\$old" } }
    Get-ChildItem $Work -Filter *.png | Remove-Item
    $more = if ($Cost) { '-Cost' } elseif ($EachKind) { '-EachKind' } elseif ($Presets) { '-Presets' } else { '' }
    if ($Device) { $more += " -Device $Device" }
    & "$PSScriptRoot\run-hidden.ps1" -Exe powershell.exe -Seconds 600 -WorkingDirectory $Work `
        -Arguments "-NoProfile -ExecutionPolicy Bypass -File `"$PSCommandPath`" -Work `"$Work`" -Bin `"$Bin`" -Language $Language $more -Inner"
    Get-Content -LiteralPath "$Work\result.txt" -Encoding utf8
    Show-Sound $heard
    return
}

# ---------------------------------------------------------------- on the hidden desktop

Add-Type -ReferencedAssemblies System.Drawing -TypeDefinition @'
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Imaging;
using System.Runtime.InteropServices;
using System.Text;
public static class Win {
    [StructLayout(LayoutKind.Sequential)] struct RECT { public int l, t, r, b; }
    [StructLayout(LayoutKind.Sequential)] struct POINT { public int x, y; }
    delegate bool EnumProc(IntPtr h, IntPtr p);
    [DllImport("user32")] static extern bool EnumDesktopWindows(IntPtr d, EnumProc f, IntPtr p);
    [DllImport("user32", CharSet = CharSet.Unicode)] static extern int GetClassNameW(IntPtr h, StringBuilder s, int n);
    [DllImport("user32", CharSet = CharSet.Unicode)] static extern int GetWindowTextW(IntPtr h, StringBuilder s, int n);
    [DllImport("user32")] static extern uint GetWindowThreadProcessId(IntPtr h, out int pid);
    [DllImport("user32")] static extern bool GetWindowRect(IntPtr h, out RECT r);
    [DllImport("user32")] public static extern bool IsWindowVisible(IntPtr h);
    [DllImport("user32")] public static extern bool PostMessageW(IntPtr h, uint m, IntPtr w, IntPtr l);
    [DllImport("user32")] static extern IntPtr SendMessageW(IntPtr h, uint m, IntPtr w, IntPtr l);
    [DllImport("user32")] static extern bool PrintWindow(IntPtr h, IntPtr dc, uint flags);
    [DllImport("user32")] static extern IntPtr SetThreadDpiAwarenessContext(IntPtr c);
    [DllImport("user32")] static extern IntPtr WindowFromPoint(POINT p);
    [DllImport("user32")] static extern bool ClientToScreen(IntPtr h, ref POINT p);
    [DllImport("user32")] public static extern int GetWindowLongW(IntPtr h, int index);
    [DllImport("user32")] public static extern IntPtr GetForegroundWindow();
    [DllImport("user32")] static extern bool GetWindowDisplayAffinity(IntPtr h, out uint affinity);
    [DllImport("user32")] public static extern bool SetWindowPos(IntPtr h, IntPtr after, int x, int y, int w, int t, uint flags);
    [DllImport("kernel32")] static extern IntPtr OpenThread(uint access, bool inherit, int id);
    [DllImport("kernel32")] static extern bool CloseHandle(IntPtr h);
    [DllImport("kernel32")] static extern int GetThreadDescription(IntPtr thread, out IntPtr name);
    [DllImport("kernel32")] static extern IntPtr LocalFree(IntPtr p);
    [DllImport("kernel32")] static extern bool QueryProcessCycleTime(IntPtr process, out ulong cycles);
    [DllImport("kernel32")] static extern bool QueryThreadCycleTime(IntPtr thread, out ulong cycles);
    [DllImport("kernel32")] static extern IntPtr GetCurrentThread();
    [DllImport("dwmapi")] static extern int DwmFlush();
    public static void Aware() { SetThreadDpiAwarenessContext((IntPtr)(-4)); }
    public static double Now() { return System.Diagnostics.Stopwatch.GetTimestamp() * 1000.0 / System.Diagnostics.Stopwatch.Frequency; }
    // The windows of a process with this class and this title, or any title.
    public static IntPtr[] All(int pid, string cls, string title) {
        var found = new List<IntPtr>();
        EnumDesktopWindows(IntPtr.Zero, (h, p) => {
            int owner; GetWindowThreadProcessId(h, out owner);
            if (owner != pid) return true;
            var s = new StringBuilder(256); GetClassNameW(h, s, 256);
            var t = new StringBuilder(256); GetWindowTextW(h, t, 256);
            if (s.ToString() == cls && (title == "" || t.ToString() == title)) found.Add(h);
            return true;
        }, IntPtr.Zero);
        return found.ToArray();
    }
    public static int[] Bounds(IntPtr h) { Aware(); RECT r; GetWindowRect(h, out r); return new[] { r.l, r.t, r.r - r.l, r.b - r.t }; }
    public static IntPtr At(int x, int y) { Aware(); return WindowFromPoint(new POINT { x = x, y = y }); }
    public static uint Affinity(IntPtr h) { uint a; return GetWindowDisplayAffinity(h, out a) ? a : 99; }
    public static string ThreadName(int id) {
        IntPtr thread = OpenThread(0x0800, false, id), name;
        if (thread == IntPtr.Zero) return "";
        string s = GetThreadDescription(thread, out name) >= 0 ? Marshal.PtrToStringUni(name) : "";
        LocalFree(name);
        CloseHandle(thread);
        return s;
    }
    // All of a window, or a part of it.
    public static void Shot(IntPtr h, string path, int x, int y, int w, int t) {
        using (Bitmap all = Picture(h)) {
            if (w <= 0) all.Save(path, ImageFormat.Png);
            else using (var part = all.Clone(new Rectangle(x, y, w, t), all.PixelFormat)) part.Save(path, ImageFormat.Png);
        }
    }
    // Of a window: the first bright pixel in each column, from the top, and its height where there is none.
    public static int[] Tops(IntPtr h) {
        using (Bitmap b = Picture(h)) {
            var tops = new int[b.Width];
            for (int x = 0; x < b.Width; ++x) { int y = 0; while (y < b.Height && b.GetPixel(x, y).G < 150) ++y; tops[x] = y; }
            return tops;
        }
    }
    // How far bright pixels go to the right in a row.
    public static int Reach(IntPtr h, int y) {
        using (Bitmap b = Picture(h)) { int x = b.Width - 1; while (x >= 0 && b.GetPixel(x, y).G < 150) --x; return x + 1; }
    }
    // The share of the pixels, in hundredths, that are another in the second of two pictures `ms` apart.
    public static double Changed(IntPtr h, int ms) {
        using (Bitmap a = Picture(h)) {
            System.Threading.Thread.Sleep(ms);
            using (Bitmap b = Picture(h)) {
                int other = 0;
                for (int x = 0; x < a.Width; ++x) for (int y = 0; y < a.Height; ++y) if (Math.Abs(a.GetPixel(x, y).G - b.GetPixel(x, y).G) > 40) ++other;
                return 100.0 * other / (a.Width * a.Height);
            }
        }
    }
    static Bitmap Picture(IntPtr h) {
        Aware();
        RECT r; GetWindowRect(h, out r);
        var all = new Bitmap(r.r - r.l, r.b - r.t, PixelFormat.Format32bppRgb);
        using (var g = Graphics.FromImage(all)) { IntPtr dc = g.GetHdc(); PrintWindow(h, dc, 2); g.ReleaseHdc(dc); }
        return all;
    }
    static IntPtr Pack(int x, int y) { return (IntPtr)((y << 16) | (x & 0xFFFF)); }
    // Client pixels. The answer comes back when the window has dealt with it.
    public static void Move(IntPtr h, int x, int y, bool held) { SendMessageW(h, 0x200, (IntPtr)(held ? 1 : 0), Pack(x, y)); }
    public static void Down(IntPtr h, int x, int y) { SendMessageW(h, 0x201, (IntPtr)1, Pack(x, y)); }
    public static void Up(IntPtr h, int x, int y) { SendMessageW(h, 0x202, IntPtr.Zero, Pack(x, y)); }
    public static void Wheel(IntPtr h, int x, int y, int notches) {
        Aware();
        var p = new POINT { x = x, y = y };
        ClientToScreen(h, ref p);
        SendMessageW(h, 0x20A, (IntPtr)((notches * 120) << 16), Pack(p.x, p.y));
    }
    public static double FlushMs() {
        DwmFlush();
        double from = Now();
        for (int i = 0; i < 10; ++i) DwmFlush();
        return (Now() - from) / 10;
    }
    public static double Cycles(IntPtr process) { ulong n; QueryProcessCycleTime(process, out n); return n; }
    // That a running thread counts in a millisecond: the most of a few tries, as another thread may get in between.
    public static double CyclesPerMs() {
        double most = 0;
        for (int i = 0; i < 9; ++i) {
            ulong a, b; QueryThreadCycleTime(GetCurrentThread(), out a);
            double from = Now(), now = from;
            while (now - from < 4) now = Now();
            QueryThreadCycleTime(GetCurrentThread(), out b);
            most = Math.Max(most, (b - a) / (now - from));
        }
        return most;
    }
}
'@
[Win]::Aware()

$script:wrong = 0
$script:read = 0
function Say([string]$line) { Add-Content -LiteralPath "$Work\result.txt" -Value $line -Encoding utf8 }
function Check([string]$what, $ok, [string]$saw = '') {
    Assert-Sound $heard
    if (-not $ok) { $script:wrong++ }
    Say ("{0,-5} {1}{2}" -f $(if ($ok) { 'ok' } else { 'WRONG' }), $what, $(if ($saw) { "   [$saw]" }))
}
function Read-Shared([string]$path) {
    $file = [IO.File]::Open($path, 'Open', 'Read', 'ReadWrite, Delete')
    $reader = New-Object IO.StreamReader($file, [Text.Encoding]::UTF8)
    try { $reader.ReadToEnd() } finally { $reader.Close() }
}
# The new lines of the log.
function LogSince {
    $lines = @((Read-Shared "$data\soundhud.log") -split "`r?`n" | Where-Object { $_ })
    $new = @($lines | Select-Object -Skip $script:read)
    $script:read = $lines.Count
    $new -join "`n"
}

# ---- SoundHUD

function Start-SoundHUD([string]$more = '') {
    Assert-Sound $heard
    $script:soundhud = Start-Guarded "$Bin\soundhud.exe" "--data `"$data`" --sessions-under `"$tones`" --screen 1920x1080@96 $more" "$data\soundhud.log"
    for ($i = 0; $i -lt 400 -and -not $script:soundhud.HasExited; ++$i) {
        $script:main = @([Win]::All($script:soundhud.Id, 'SoundHUD.Host', ''))[0]
        if ($script:main) { Start-Sleep -Milliseconds 1200; return }
        Start-Sleep -Milliseconds 25
    }
    throw 'SoundHUD did not start'
}
function Stop-SoundHUD {
    [void][Win]::PostMessageW($script:main, 0x10, [IntPtr]::Zero, [IntPtr]::Zero)
    $script:soundhud.WaitForExit(8000)
}
# What the keyboard hook sends (kMsgHook in src\app\main.cpp, wheel::Event): 1 the wheel opens, 2 a sector is chosen,
# 3 let go, 5 the overlay's hotkey, 6 Esc.
function Hook([int]$event, [int]$param = 0) { Assert-Sound $heard; [void][Win]::PostMessageW($script:main, 0x8000 + 10, [IntPtr]$event, [IntPtr]$param); Start-Sleep -Milliseconds 400 }
# The sector of the widgets is the first one, at the top; the next ones are Timed mute and Sleep timer. With a name, there is
# a picture of the wheel before it is let go.
function Flick([string]$name = '', [int]$sector = 0) {
    Hook 1; Hook 2 $sector
    if ($name) { [Win]::Shot(@([Win]::All($script:soundhud.Id, 'Wheel.Window', ''))[0], "$Work\$name.png", 0, 0, 0, 0) }
    Hook 3
}
function Overlay {
    foreach ($h in [Win]::All($script:soundhud.Id, 'SoundHUD.Ui', '')) { if ([Win]::Bounds($h)[3] -ge 1080) { return $h } }
    [IntPtr]::Zero
}
function Seen { $h = Overlay; $h -ne [IntPtr]::Zero -and [Win]::IsWindowVisible($h) }
# The title of a widget's window, in the language SoundHUD speaks here.
$title = if ($Language -eq 'en') { 'SoundHUD widget' } else { 'SoundHUD ' + [char]0x6302 + [char]0x4EF6 }
function Windows { , @([Win]::All($script:soundhud.Id, 'SoundHUD.Ui', $title)) }
function ShownWindows { , @((Windows) | Where-Object { [Win]::IsWindowVisible($_) }) }
function Captures {
    $script:soundhud.Refresh()
    @($script:soundhud.Threads | Where-Object { [Win]::ThreadName($_.Id) -eq 'SoundHUD capture' }).Count
}
# Until the changes of the last action are in the file.
function State { Start-Sleep -Milliseconds 800; (Read-Shared "$data\state.json") | ConvertFrom-Json }
# Where a widget is, in pixels.
function Place([int]$id) { @((State).widgets.arrangements[0].places | Where-Object { $_.id -eq $id })[0] }
function Text($p) { "$($p.x),$($p.y) $($p.w)x$($p.h)" }

# ---- the mouse. The screen is at 96 dpi, so these are pixels and DIPs.

function Click([int]$x, [int]$y) { Assert-Sound $heard; $h = Overlay; [Win]::Move($h, $x, $y, $false); [Win]::Down($h, $x, $y); [Win]::Up($h, $x, $y); Start-Sleep -Milliseconds 500 }
function Scroll([int]$x, [int]$y, [int]$notches) { Assert-Sound $heard; $h = Overlay; [Win]::Move($h, $x, $y, $false); [Win]::Wheel($h, $x, $y, $notches); Start-Sleep -Milliseconds 400 }
function Leave { [Win]::Move((Overlay), 1500, 60, $false); Start-Sleep -Milliseconds 400 }
function Carry([int[]]$from, [int[]]$to) {
    $h = Overlay
    [Win]::Move($h, $from[0], $from[1], $false); [Win]::Down($h, $from[0], $from[1])
    for ($i = 1; $i -le 50; ++$i) { [Win]::Move($h, [int]($from[0] + ($to[0] - $from[0]) * $i / 50), [int]($from[1] + ($to[1] - $from[1]) * $i / 50), $true); Start-Sleep -Milliseconds 15 }
    Start-Sleep -Milliseconds 150
}
function Drop([int[]]$at) { [Win]::Up((Overlay), $at[0], $at[1]); Start-Sleep -Milliseconds 500 }
function Picture([string]$name) { [Win]::Shot((Overlay), "$Work\$name.png", 0, 0, 0, 0) }

# The panel is where state.json puts it. Below its title bar of 40, which has the switch for all of them, are two tiles of
# 152x84 in a row, with 8 between; the one after the last widget adds another.
$panel = @{ x = 100; y = 12; w = 340; h = 231 }
function Click-Tile([int]$tile) { Click ($panel.x + 90 + 160 * (($tile - 1) % 2)) ($panel.y + 82 + 92 * [Math]::Floor(($tile - 1) / 2)) }
# It asks which, in a list below the tile: 0 a waveform, 1 a spectrum, 2 an oscilloscope, 3 a level meter, 4 a countdown,
# 5 the microphone, 6 what is playing, 7 the output device.
function Add-Widget([int]$after, [int]$type = 0, [string]$name = '') {
    Click-Tile ($after + 1)
    if ($name) { Leave; Picture $name }
    Click ($panel.x + 90 + 160 * ($after % 2)) ($panel.y + 82 + 92 * [Math]::Floor($after / 2) + 69 + 34 * $type)
}
function Click-Switch { Click ($panel.x + 250) ($panel.y + 20) }
# A settings card is 320 wide and as high as its type needs, 12 to the right of its widget, and as far up as half of the
# difference in height, unless the screen ends before that.
$high = @{ waveform = 350; meter = 330 }
function Card($widget, [string]$type = 'waveform') { @(($widget.x + $widget.w + 12), [int][Math]::Max(12, [Math]::Min($widget.y + $widget.h / 2 - $high[$type] / 2, 1068 - $high[$type]))) }
# From the upper left corner of that of a waveform, in either language. On the title bar what it shows, and the fourth in the
# list of that. Below it four ready-made looks fill the line, up to the place with the plus or the minus; with one of the user
# they scroll, and at their end that one is where the fourth was. Then the names of the pages, and what is on these: the name
# of its page is the third number. In place of the spots with the colours, once `own` is pressed, are the strips on which one is
# mixed, with the way back above them and at the right what takes a colour away. From the bottom up the words at the foot.
$on = @{ source = 262, 20; fourth = 220, 162; ready = 101, 62; last = 219, 62; place = 278, 62
    style = 45, 110; color = 109, 110; background = 190, 110; behavior = 268, 110
    filled = 160, 160, 'style'; white = 88, 157, 'color'; blueViolet = 184, 205, 'color'; across = 250, 248, 'color'; own = 280, 205, 'color'; dark = 123, 160, 'background'; light = 197, 160, 'background'; capture = 284, 228, 'behavior'
    back = 25, 152; less = 295, 152; hues = 160, 183
    copy = 45, -24; paste = 120, -24; remove = 279, -24 }
function Click-Card($widget, [string]$what, [string]$type = 'waveform') {
    $c = Card $widget $type
    $x, $y, $page = $on[$what]
    if ($page) { Click-Card $widget $page $type }
    Click ($c[0] + $x) ($c[1] + $y + $(if ($y -lt 0) { $high[$type] } else { 0 }))
}
function Scroll-Presets($widget, [int]$notches) { $c = Card $widget; Scroll ($c[0] + $on.last[0]) ($c[1] + $on.last[1]) $notches }

function Start-Tone([string]$name, [string]$arguments) {
    $p = Start-Process "$tones\$name.exe" "$(if ($Device) { "--device $Device " })$arguments" -PassThru -WindowStyle Hidden -RedirectStandardOutput "$Work\$name.out"
    $null = $p.Handle
    $p
}
$playing = '--seconds 290 --db -50 --hz 300 --on 700 --off 300'
function Wait-Until([scriptblock]$what, [int]$ms) {
    $clock = [Diagnostics.Stopwatch]::StartNew()
    while (-not (& $what)) { if ($clock.ElapsedMilliseconds -gt $ms) { return $false }; Start-Sleep -Milliseconds 50 }
    $true
}

function Test-Widgets {
    $music = Start-Tone 'music' $playing
    $game = Start-Tone 'game' '--seconds 230 --db -70 --visible-window'
    [void](Wait-Until { (Get-Content "$Work\game.out" -Raw) -match 'window 0x' } 4000)
    $below = [IntPtr][Convert]::ToInt64([regex]::Match((Get-Content "$Work\game.out" -Raw), 'window (0x\S+)').Groups[1].Value, 16)
    [void][Win]::SetWindowPos($below, [IntPtr]::Zero, 100, 360, 1200, 600, 0x10)

    Say '-- with no widget'
    Start-SoundHUD
    Check 'there is no window, and nobody listens' ((Windows).Count -eq 0 -and (Captures) -eq 0)
    Flick 'wheel-1-none'
    Check 'the sector opens the panel to add one' ((Seen) -and (LogSince) -match 'panel widgets starts')
    Leave; Picture '1-empty'

    Say '-- added'
    Add-Widget 0 0 '1-which'
    $log = LogSince
    Check 'it runs, on the overlay' ($log -match 'widget 1, waveform, starts' -and $log -match 'widget 1 on the overlay')
    Check 'its window is not shown' ((Windows).Count -eq 1 -and (ShownWindows).Count -eq 0)
    Check 'one thread listens' ((Captures) -eq 1) "$(Captures)"
    $w = Place 1
    Check 'it is at the bottom in the middle, above the taskbar' ((Text $w) -eq '780,924 360x96') (Text $w)
    Click-Card $w 'source'; Click-Card $w 'fourth'  # everything, the microphone, game, music
    $settings = @((State).widgets.all)[0].settings
    Check 'on its card it is given one program to listen to' ($settings.programName -eq 'music') $settings.program
    Check 'still one thread' ((Captures) -eq 1) "$(Captures)"
    Start-Sleep -Milliseconds 5000
    Leave; Picture '2-card'

    Say '-- moved, resized, set up'
    Carry @(960, 972) @(640, 500); Drop @(640, 500)
    $w = Place 1
    Check 'moved freely' ((Text $w) -eq '460,452 360x96') (Text $w)
    Carry @(640, 500) @(963, 543)
    Picture '3-dragged'
    Drop @(963, 543)
    $w = Place 1
    Check 'the middle of the screen holds it' ((Text $w) -eq '780,492 360x96') (Text $w)
    Carry @(960, 540) @(640, 500); Drop @(640, 500)
    Carry @(822, 500) @(922, 500); Drop @(922, 500)
    $w = Place 1
    Check 'wider by its right edge' ((Text $w) -eq '460,452 460x96') (Text $w)
    Carry @(690, 500) @(900, 700); Hook 6; Drop @(900, 700)
    Check 'Esc in the middle of a drag: it is where it was, and the overlay is there' ((Seen) -and (Text (Place 1)) -eq '460,452 460x96')
    Click-Card $w 'blueViolet'; Click-Card $w 'across'; Click-Card $w 'own'
    $kept = @((State).widgets.all)[0].settings
    Check 'a gradient with one click, and from left to right with another' ($kept.colour -eq 'blue' -and $kept.gradient -eq 'violet' -and $kept.direction -eq 'horizontal') "$($kept.colour), $($kept.gradient), $($kept.direction)"
    $c = Card $w; $strip = $c[1] + $on.hues[1]
    Carry @(($c[0] + 60), $strip) @(($c[0] + 240), $strip)
    Picture '4-mixing'
    $during = @((State).widgets.all)[0].settings
    Drop @(($c[0] + 240), $strip)
    $kept = @((State).widgets.all)[0].settings
    Check 'one end of it is mixed on a strip, and written down once that is let go' ($during.colour -eq 'blue' -and $kept.colour -match '^#[0-9A-F]{6}$' -and $kept.gradient -eq 'violet') "$($during.colour), $($kept.colour), $($kept.gradient)"
    Click-Card $w 'less'
    $kept = @((State).widgets.all)[0].settings
    Check 'that end is taken away, and the other is left' ($kept.colour -eq 'violet' -and $kept.gradient -eq 'none') "$($kept.colour), $($kept.gradient)"
    Click-Card $w 'back'
    Click-Card $w 'filled'; Click-Card $w 'white'
    $kept = @((State).widgets.all)[0]
    Check 'another style and colour' ($kept.settings.style -eq 'filled' -and $kept.settings.colour -eq 'white') "$($kept.settings.style), $($kept.settings.colour)"
    Leave; Picture '4-set-up'
    Hook 6
    Check 'Esc closes the card first' (Seen)
    Leave; Picture '5-card-closed'
    Hook 6
    Check 'and then the overlay' (-not (Seen))

    Say '-- in its window'
    $front = [Win]::GetForegroundWindow()
    $all = ShownWindows
    Check 'there is one' ($all.Count -eq 1)
    $h = $all[0]
    Check 'where it was put' (([Win]::Bounds($h) -join ' ') -eq '460 452 460 96') ([Win]::Bounds($h) -join ' ')
    $style = [Win]::GetWindowLongW($h, -20)
    Check 'on top, never active, not on the taskbar, and the mouse goes through' (($style -band 0x080800A8) -eq 0x080800A8) ('0x{0:X8}' -f $style)
    Check 'what is under the mouse there is the window below it' ([Win]::At(690, 500) -eq $below)
    Check 'the window in front is the same' ([Win]::GetForegroundWindow() -eq $front)
    Check 'it can be in screenshots' ([Win]::Affinity($h) -eq 0) "$([Win]::Affinity($h))"
    [Win]::Shot($h, "$Work\6-alone.png", 0, 0, 0, 0)
    Hook 5
    Click 690 500
    Click-Card $w 'capture'; Click-Card $w 'light'
    Check 'its card gives it a light background' (@((State).widgets.all)[0].look.background -eq 'light')
    Leave; Picture '7-light'
    Click-Card $w 'dark'
    $look = @((State).widgets.all)[0].look
    Check 'its card keeps it out of them, and gives it a dark background' ($look.hideFromCapture -and $look.background -eq 'dark')
    Leave; Picture '7-background'
    Hook 6; Hook 6
    $h = (ShownWindows)[0]
    Check 'and so it is' ([Win]::Affinity($h) -eq 0x11) "$([Win]::Affinity($h))"

    Say '-- silence'
    Stop-Process -Id $music.Id
    $gone = Wait-Until { (ShownWindows).Count -eq 0 } 8000
    Check 'the program ends: the widget fades away' $gone
    Start-Sleep -Milliseconds 800
    $cycles = [Win]::Cycles($script:soundhud.Handle); Start-Sleep -Seconds 3
    $used = ([Win]::Cycles($script:soundhud.Handle) - $cycles) / $perMs / 30
    Check 'nobody listens any more, and it costs nothing' ((Captures) -eq 0 -and $used -lt 0.05) ('{0:0.00} % of a core, {1} threads' -f $used, (Captures))
    $music = Start-Tone 'music' $playing
    Check 'it plays again, as another process: the widget is back' (Wait-Until { (ShownWindows).Count -eq 1 } 5000)

    Say '-- hidden and shown'
    [void](LogSince)
    Flick 'wheel-2-shown'
    Check 'the sector hides it: no window, and nobody listens' ((Windows).Count -eq 0 -and (Captures) -eq 0) "$((Windows).Count) windows, $(Captures) threads"
    Check 'and that is written down' ((State).widgets.hidden)
    $cycles = [Win]::Cycles($script:soundhud.Handle); Start-Sleep -Seconds 5
    $used = ([Win]::Cycles($script:soundhud.Handle) - $cycles) / $perMs
    Check 'nothing is worked out any more' ($used -lt 3) ('{0:0.00} ms of CPU in 5 s' -f $used)
    Check 'SoundHUD ends' (Stop-SoundHUD)
    Start-SoundHUD
    Check 'it starts, and the widget is still hidden' ((Windows).Count -eq 0 -and (Captures) -eq 0 -and (LogSince) -match '1 widgets, hidden')
    Hook 5; Leave; Picture '8-hidden'; Hook 6
    Flick 'wheel-3-hidden'
    $all = ShownWindows
    Check 'the sector shows it where it was' ($all.Count -eq 1 -and ([Win]::Bounds($all[0]) -join ' ') -eq '460 452 460 96' -and (Captures) -eq 1)
    Check 'SoundHUD ends' (Stop-SoundHUD)
    Start-SoundHUD
    $all = ShownWindows
    Check 'it starts, and the widget is there' ($all.Count -eq 1 -and ([Win]::Bounds($all[0]) -join ' ') -eq '460 452 460 96' -and (Captures) -eq 1)
    Check 'the overlay is not' (-not (Seen))
    Check 'set up as it was' ([Win]::Affinity($all[0]) -eq 0x11)

    Say '-- several'
    Hook 5
    Add-Widget 1; Add-Widget 2
    Check 'three run, two of them on everything that plays: two threads' (((State).widgets.all).Count -eq 3 -and (Captures) -eq 2) "$(Captures)"
    Hook 6; Hook 6
    Start-Sleep -Milliseconds 300
    Check 'three windows' ((Windows).Count -eq 3)
    Hook 5
    Click-Switch
    Check 'the switch on the panel hides them all' ((State).widgets.hidden -and (Captures) -eq 0) "$(Captures)"
    Leave; Picture '9-all-hidden'
    Click-Switch
    Check 'and shows them' (-not (State).widgets.hidden -and (Captures) -eq 2) "$(Captures)"
    Click-Tile 3; Click-Card (Place 3) 'remove'
    Check 'a tile opens the card, and there it is deleted' (((State).widgets.all).Count -eq 2 -and (LogSince) -match 'widget 3 removed')
    Click-Tile 2; Click-Card (Place 2) 'remove'
    Check 'the next one' (@((State).widgets.all).Count -eq 1 -and (LogSince) -match 'widget 2 removed')
    Check 'and who listened for them has stopped' ((Captures) -eq 1) "$(Captures)"
    Click-Tile 1; Click-Card (Place 1) 'remove'
    Check 'the last one' (@((State).widgets.all).Count -eq 0 -and (Windows).Count -eq 0 -and (Captures) -eq 0)
    Check 'SoundHUD ends with the overlay up' (Stop-SoundHUD)
    Check 'without a complaint' (-not ((Read-Shared "$data\soundhud.log") -match 'could not|failed'))
}

# ---- the spectrum, the oscilloscope and the level meter

# Widgets one below the other that listen to one program: each has a type, settings as json, and a size.
function Set-Widgets([object[]]$widgets, [bool]$hidden = $false) {
    $key = "$tones\music.exe".ToLower().Replace('\', '\\')
    $all = @(); $places = @(); $y = 60
    for ($i = 0; $i -lt $widgets.Count; ++$i) {
        $w = $widgets[$i]
        $own = if ($w.settings) { ", $($w.settings)" } else { '' }
        $all += "{ `"id`": $($i + 1), `"type`": `"$($w.type)`", `"settings`": { `"program`": `"$key`", `"programName`": `"music`"$own } }"
        $places += "{ `"id`": $($i + 1), `"monitor`": 0, `"x`": 780, `"y`": $y, `"w`": $($w.w), `"h`": $($w.h) }"
        $y += $w.h + 24
    }
    $arrangement = "{ `"monitors`": [ { `"x`": 0, `"y`": 0, `"width`": 1920, `"height`": 1080, `"dpi`": 96 } ], `"places`": [ $($places -join ', ') ] }"
    [IO.File]::WriteAllText("$data\state.json", "{ `"overlay`": { `"open`": [] }, `"widgets`": { `"hidden`": $("$hidden".ToLower()), `"all`": [ $($all -join ', ') ], `"arrangements`": [ $arrangement ] } }")
}
function Test-Visuals {
    Say '-- a spectrum, an oscilloscope, a level meter'
    [IO.File]::WriteAllText("$data\state.json", '{ "overlay": { "open": ["widgets"], "places": [ { "width": 1920, "height": 1080, "dpi": 96, "panels": [' +
        ' { "id": "widgets", "x": 100, "y": 12, "w": 340, "h": 231, "collapsed": false } ] } ] } }')
    $script:read = 0
    Remove-Item "$data\soundhud.log" -ErrorAction SilentlyContinue
    # Nothing else may play under this name.
    Get-Process -Name music, game -ErrorAction SilentlyContinue | Where-Object { $_.Path -like "$tones\*" } | Stop-Process
    $tone = Start-Tone 'music' '--seconds 60 --db -50 --hz 1000'
    Start-SoundHUD
    Hook 5
    $n = 0
    foreach ($kind in 'spectrum', 'scope', 'meter') {
        [void](LogSince)
        Add-Widget $n ($n + 1)
        $n++
        Check "$kind can be added" ((LogSince) -match "widget $n, $kind, starts")
    }
    Check 'all of them listen through one thread' ((Captures) -eq 1) "$(Captures)"
    Check 'SoundHUD ends' (Stop-SoundHUD)

    Set-Widgets @(@{ type = 'spectrum'; settings = '"colour": "white", "bars": 32'; w = 320; h = 120 }, @{ type = 'spectrum'; settings = '"colour": "white", "style": "ring"'; w = 170; h = 170 },
        @{ type = 'scope'; settings = '"colour": "white"'; w = 320; h = 120 }, @{ type = 'meter'; settings = '"colour": "white"'; w = 320; h = 56 })
    Start-SoundHUD
    Start-Sleep -Milliseconds 2500
    $all = ShownWindows
    $all = @($all | Sort-Object { [Win]::Bounds($_)[1] })
    Check 'four windows, one thread' ($all.Count -eq 4 -and (Captures) -eq 1) "$($all.Count), $(Captures)"
    $names = '20-spectrum', '21-ring', '22-scope', '23-meter'
    for ($i = 0; $i -lt 4; ++$i) { [Win]::Shot($all[$i], "$Work\$($names[$i]).png", 0, 0, 0, 0) }

    # 32 bars of 10 pixels from 32 to 16000 Hz, each as much higher than the last.
    $tops = [Win]::Tops($all[0])
    $highest = [int]($tops | Measure-Object -Minimum).Minimum
    $bar = [Math]::Floor([Array]::IndexOf($tops, $highest) / 10)
    $right = [Math]::Floor([Math]::Log(1000 / 32) / [Math]::Log(500) * 32)
    Check 'the highest bar is the one of 1000 Hz' ($bar -eq $right) "bar $bar, at $([Math]::Round(32 * [Math]::Pow(500, $bar / 32))) to $([Math]::Round(32 * [Math]::Pow(500, ($bar + 1) / 32))) Hz"
    $others = @(for ($x = 0; $x -lt $tops.Count; ++$x) { if ([Math]::Abs($x / 10 - $bar - 0.5) -gt 2) { $tops[$x] } }) | Measure-Object -Minimum
    Check 'and the only one' ($others.Minimum -gt 110) "the others begin at $($others.Minimum) of 120"
    # From -70 to 0 dB in 316 pixels, after 2 at the edge. The meter is the louder of two that are the same.
    foreach ($channel in @('left', 12), @('right', 30)) {
        $db = ([Win]::Reach($all[3], $channel[1]) - 2) / 316 * 70 - 70
        Check "the meter shows the level of the $($channel[0]) channel" ([Math]::Abs($db + 50) -lt 1) ('{0:0.0} dB, and it is -50' -f $db)
    }
    $changed = [Win]::Changed($all[2], 500)
    Check 'the oscilloscope stands still' ($changed -lt 1) ('{0:0.00} % of the pixels are others after half a second' -f $changed)

    Stop-Process -Id $tone.Id
    $gone = Wait-Until { (ShownWindows).Count -eq 0 } 9000
    Check 'in silence all of them fade away' $gone "still there: $((ShownWindows | ForEach-Object { $_ } | ForEach-Object { ([Win]::Bounds($_) -join ' ') }) -join ', ')"
    $tone = Start-Tone 'music' '--seconds 30 --db -50 --hz 1000'
    Check 'and come back' (Wait-Until { (ShownWindows).Count -eq 4 } 5000)
    Flick
    Check 'hidden, nobody listens' ((Windows).Count -eq 0 -and (Captures) -eq 0)
    Stop-Process -Id $tone.Id
    Check 'SoundHUD ends' (Stop-SoundHUD)

    # A check knows no microphone unless it is told of one, and then there is none to listen to.
    $microphone = [IO.File]::ReadAllText("$data\state.json") -replace '"program": "[^"]*"', '"microphone": true'
    [IO.File]::WriteAllText("$data\state.json", $microphone.Replace('"hidden": true', '"hidden": false'))
    Start-SoundHUD
    Check 'of the microphone they stay, also in silence' (-not (Wait-Until { (ShownWindows).Count -lt 4 } 4000))
    Check 'SoundHUD ends' (Stop-SoundHUD)
}

# ---- the countdown and the timers

$timers = @{ x = 100; y = 300; w = 360; h = 268 }
# 0 is Timed mute, on the left, 1 the sleep timer.
function Click-Timer([int]$half, [string]$what) {
    $middle = $timers.x + 90 + 180 * $half
    switch ($what) {
        'button' { Click $middle ($timers.y + $timers.h - 30) }
        'less' { Click ($middle - 60) ($timers.y + $timers.h - 73) }
        'more' { Click ($middle + 60) ($timers.y + $timers.h - 73) }
    }
}
function Seconds-Left { $t = (State).timers.sleep; if ($t.ends) { [int]($t.ends - ([DateTime]::UtcNow - [DateTime]'1970-01-01').TotalSeconds) } else { 0 } }
# What Windows shows of the notices: windows of the same class, in no list of widgets and not the overlay.
function Notice([string]$name) {
    $known = @(Windows | ForEach-Object { $_ }) + (Overlay)
    $notice = @([Win]::All($script:soundhud.Id, 'SoundHUD.Ui', '') | Where-Object { $known -notcontains $_ -and [Win]::IsWindowVisible($_) })[0]
    if ($notice) { [Win]::Shot($notice, "$Work\$name.png", 0, 0, 0, 0) }
    [bool]$notice
}
function Set-Countdown([string]$timers = '{}', [string]$open = '"timers"') {
    [IO.File]::WriteAllText("$data\state.json", ('{ "overlay": { "open": [' + $open + '], "places": [ { "width": 1920, "height": 1080, "dpi": 96, "panels": [' +
        ' { "id": "widgets", "x": 100, "y": 12, "w": 340, "h": 231, "collapsed": false },' +
        ' { "id": "timers", "x": 100, "y": 300, "w": 360, "h": 268, "collapsed": false } ] } ] }, "timers": ' + $timers + ',' +
        ' "widgets": { "hidden": false, "all": [ { "id": 1, "type": "countdown", "settings": {} } ], "arrangements": [ { "monitors": [ { "x": 0, "y": 0, "width": 1920, "height": 1080, "dpi": 96 } ],' +
        ' "places": [ { "id": 1, "monitor": 0, "x": 780, "y": 500, "w": 216, "h": 72 } ] } ] } }'))
}
function Test-Timers {
    $script:read = 0
    Remove-Item "$data\soundhud.log"
    Set-Countdown '{}' '"widgets", "timers"'
    Say '-- the countdown, with no timer'
    Start-SoundHUD
    Check 'it has a window that is not shown' ((Windows).Count -eq 1 -and (ShownWindows).Count -eq 0)
    Hook 5; Leave; Picture '10-timers-off'
    Click-Tile 1; Leave; Picture '11-countdown-card'
    Hook 6; Hook 6
    Check 'nor after the overlay' (-not (Seen) -and (ShownWindows).Count -eq 0)

    Say '-- the sectors'
    [void](LogSince)
    Flick '12-wheel-off' 1
    Start-Sleep -Milliseconds 300
    Check 'a notice says what came of the mute' (Notice '13-notice-refused')
    $log = LogSince
    Check 'this SoundHUD may not mute the device, and knows it' ($log -match 'refused to change the mute of the output device' -and $log -match 'timers: the device could not be muted') $log
    $kept = (State).timers
    Check 'so no timer runs, and nobody is owed a sound' (-not $kept.mute.ends -and -not $kept.owed -and (ShownWindows).Count -eq 0) ($kept | ConvertTo-Json -Compress -Depth 5)
    Start-Sleep -Milliseconds 2500
    Flick '' 2
    Start-Sleep -Milliseconds 300
    Check 'a notice says that the sleep timer runs' (Notice '14-notice-sleep')
    $left = Seconds-Left
    Check 'it has half an hour and the half minute in which the volume falls' ($left -gt 1815 -and $left -le 1830) "$left s"
    Check 'the countdown is there' ((ShownWindows).Count -eq 1)
    [Win]::Shot((Windows)[0], "$Work\15-countdown.png", 0, 0, 0, 0)
    Start-Sleep -Milliseconds 2500
    Hook 1; Hook 2 2
    [Win]::Shot(@([Win]::All($script:soundhud.Id, 'Wheel.Window', ''))[0], "$Work\16-wheel-on.png", 0, 0, 0, 0)
    Hook 6

    Say '-- over the end of SoundHUD'
    Check 'SoundHUD ends' (Stop-SoundHUD)
    Start-SoundHUD
    Check 'and the timer goes on' ((LogSince) -match 'the sleep timer goes on' -and (Seconds-Left) -gt 1700) "$(Seconds-Left) s"
    Check 'with the countdown' ((ShownWindows).Count -eq 1)

    Say '-- the panel'
    Hook 5; Leave; Picture '17-timers-on'
    Click-Timer 1 'button'
    Check 'Cancel ends it' ((Seconds-Left) -eq 0 -and (LogSince) -match 'sleep.* ended by hand')
    Click-Timer 1 'less'; Click-Timer 1 'less'; Click-Timer 0 'more'
    $kept = (State).timers
    Check 'the buttons change the minutes of each' ($kept.sleep.minutes -eq 10 -and $kept.mute.minutes -eq 30) "$($kept.sleep.minutes), $($kept.mute.minutes)"
    Click-Timer 1 'button'
    $left = Seconds-Left
    Check 'Start starts it with them' ($left -gt 615 -and $left -le 630) "$left s"
    Leave; Picture '18-timers-started'
    Click-Timer 0 'button'
    Check 'Start of the mute is refused as well' ((LogSince) -match 'refused to change the mute')
    Hook 6
    Check 'the countdown stays' ((ShownWindows).Count -eq 1)
    Start-Sleep -Milliseconds 2500
    Flick '' 2
    Start-Sleep -Milliseconds 900
    Check 'the sector ends it, and the countdown goes' ((Seconds-Left) -eq 0 -and (ShownWindows).Count -eq 0)
    Check 'SoundHUD ends again' (Stop-SoundHUD)

    Say '-- the end of the time, with minutes of a second'
    $music = Start-Tone 'music' '--seconds 60 --db -50 --hz 300'
    Set-Countdown '{ "sleep": { "minutes": 5 } }'
    $script:read = 0
    Remove-Item "$data\soundhud.log"
    Start-SoundHUD '--short-minutes'
    Flick '' 2
    $seen = Wait-Until { (Read-Shared "$data\soundhud.log") -match 'timers: the volume falls' } 15000
    Check 'the volume is to fall, and may not' ($seen -and (Wait-Until { (Read-Shared "$data\soundhud.log") -match 'refused to change the master volume' } 3000))
    if ($Device) {
        Say 'note  what the timer does when something still plays is not checked: the tone is not on the device that it would mute'
        $null = Wait-Until { $t = (State).timers; -not $t.sleep.ends -and -not $t.owed } 45000
    } else {
        $seen = Wait-Until { (Read-Shared "$data\soundhud.log") -match 'timers: something still plays' } 45000
        Check 'half a minute later the tone is heard, and the device is to be muted, and may not' ($seen -and (Wait-Until { (Read-Shared "$data\soundhud.log") -match 'refused to change the mute' } 3000))
    }
    Start-Sleep -Milliseconds 1200
    $kept = (State).timers
    Check 'it is over, and nobody is owed anything' (-not $kept.sleep.ends -and -not $kept.owed -and (ShownWindows).Count -eq 0) ($kept | ConvertTo-Json -Compress -Depth 5)
    Stop-Process -Id $music.Id
    Check 'SoundHUD ends once more' (Stop-SoundHUD)
}

# ---- what is playing, and the output device

function Test-Playing {
    Say '-- what is playing, and the output device'
    [IO.File]::WriteAllText("$data\state.json", '{ "overlay": { "open": ["widgets"], "places": [ { "width": 1920, "height": 1080, "dpi": 96, "panels": [' +
        ' { "id": "widgets", "x": 100, "y": 12, "w": 340, "h": 231, "collapsed": false } ] } ] } }')
    $script:read = 0
    Remove-Item "$data\soundhud.log" -ErrorAction SilentlyContinue
    Start-SoundHUD
    Hook 5
    $n = 0
    foreach ($kind in @('media', 6), @('output', 7)) {
        [void](LogSince)
        Add-Widget $n $kind[1]
        $n++
        Check "$($kind[0]) can be added" ((LogSince) -match "widget $n, $($kind[0]), starts")
    }
    Leave; Picture '24-playing-output'
    $all = @((State).widgets.all)
    Check 'they are kept with all their settings' ($all.Count -eq 2 -and $all[0].settings.fade -eq $false -and $all[0].settings.colour -eq 'accent' -and
        $all[1].settings.style -eq 'bar' -and $all[1].settings.always -eq $false) ($all | ConvertTo-Json -Compress -Depth 5)
    Hook 6; Hook 6
    # Both have a window. A check sees nobody's players, so the first one has nothing to show and the second one is there.
    Check 'the output device is there, and nothing of what somebody plays' ((Windows).Count -eq 2 -and (Wait-Until { (ShownWindows).Count -eq 1 } 3000)) "$((ShownWindows).Count) of $((Windows).Count)"
    $place = Place 2
    $at = [Win]::Bounds((ShownWindows)[0])
    Check 'where it was put' ($at[0] -eq $place.x -and $at[1] -eq $place.y -and $at[2] -eq $place.w -and $at[3] -eq $place.h) "$at, and kept is $(Text $place)"
    [Win]::Shot((ShownWindows)[0], "$Work\25-output.png", 0, 0, 0, 0)
    Start-Sleep -Seconds 3
    $cycles = [Win]::Cycles($script:soundhud.Handle)
    Start-Sleep -Seconds 10
    $ms = ([Win]::Cycles($script:soundhud.Handle) - $cycles) / $perMs
    Check 'while nothing changes they do nothing' ($ms -lt 10) ('{0:0.0} ms of CPU in 10 s' -f $ms)
    Flick
    Check 'hidden, they are gone' ((Windows).Count -eq 0)
    Flick
    Check 'and come back' (Wait-Until { (Windows).Count -eq 2 -and (ShownWindows).Count -eq 1 } 3000)
    Check 'SoundHUD ends' (Stop-SoundHUD)
    Start-SoundHUD
    Check 'there again after a restart' ((Windows).Count -eq 2 -and (ShownWindows).Count -eq 1)
    Check 'SoundHUD ends again' (Stop-SoundHUD)
}

# ---- presets

# As settings.json has them.
function Presets { Start-Sleep -Milliseconds 800; , @(((Read-Shared "$data\settings.json") | ConvertFrom-Json).widgets.presets) }
function Test-Presets {
    Say '-- presets'
    $script:read = 0
    Remove-Item "$data\soundhud.log", "$data\clipboard.txt" -ErrorAction SilentlyContinue
    # One in the file that this SoundHUD cannot read, and which has to stay there.
    $file = (Read-Shared "$data\settings.json") | ConvertFrom-Json
    $file | Add-Member -Force widgets @{ presets = @(@{ format = 1; type = 'comet'; settings = @{ tail = 3 } }) }
    [IO.File]::WriteAllText("$data\settings.json", ($file | ConvertTo-Json -Depth 6))
    $look = '"look": { "background": true, "corners": 30, "opacity": 0.8 }'
    $state = ('{ "overlay": { "open": ["widgets"], "places": [ { "width": 1920, "height": 1080, "dpi": 96, "panels": [' +
        ' { "id": "widgets", "x": 100, "y": 12, "w": 340, "h": 231, "collapsed": false } ] } ] }, "widgets": { "hidden": false, "all": [' +
        ' { "id": 1, "type": "waveform", ' + $look + ', "settings": { "program": "c:\\none\\one.exe", "programName": "one", "style": "filled", "colour": "white" } },' +
        ' { "id": 2, "type": "waveform", "look": { "hideFromCapture": true }, "settings": { "program": "c:\\none\\two.exe", "programName": "two" } },' +
        ' { "id": 3, "type": "meter", "settings": { "program": "c:\\none\\two.exe", "programName": "two" } } ],' +
        ' "arrangements": [ { "monitors": [ { "x": 0, "y": 0, "width": 1920, "height": 1080, "dpi": 96 } ], "places": [ { "id": 1, "monitor": 0, "x": 780, "y": 100, "w": 360, "h": 96 },' +
        ' { "id": 2, "monitor": 0, "x": 780, "y": 700, "w": 360, "h": 96 }, { "id": 3, "monitor": 0, "x": 780, "y": 400, "w": 320, "h": 56 } ] } ] } }')
    [IO.File]::WriteAllText("$data\state.json", $state)
    Start-SoundHUD
    $one = Place 1; $two = Place 2
    Hook 5
    Click-Tile 1; Click-Card $one 'ready'
    $w = @((State).widgets.all)[0]
    Check 'a ready-made look is put on with one click, and the program stays' ($w.settings.colour -eq 'violet' -and $w.settings.gradient -eq 'amber' -and $w.look.background -eq 'gradient' -and $w.settings.programName -eq 'one') ($w | ConvertTo-Json -Compress -Depth 5)
    Click-Card $one 'place'
    Check 'it is there already: the plus does nothing' ((Presets).Count -eq 1)
    Leave; Picture '26-ready-made'
    [void](Stop-SoundHUD)
    [IO.File]::WriteAllText("$data\state.json", $state)
    Start-SoundHUD
    Hook 5
    Click-Tile 1; Click-Card $one 'place'
    $all = Presets
    Check 'the plus keeps the style, and what cannot be read stays' ($all.Count -eq 2 -and $all[0].type -eq 'comet' -and $all[0].settings.tail -eq 3 -and
        $all[1].type -eq 'waveform' -and $all[1].settings.style -eq 'filled' -and $all[1].look.corners -eq 30) ($all[1] | ConvertTo-Json -Compress -Depth 5)
    Check 'without the program' (($all[1] | ConvertTo-Json -Depth 5) -notmatch 'program|microphone|\.exe')
    Leave; Picture '26-preset'
    Click-Card $one 'place'
    Check 'where the plus was is a minus, which takes it away' ((Presets).Count -eq 1)
    Click-Card $one 'place'
    Check 'and then the plus again' ((Presets).Count -eq 2)
    Click-Tile 2; Scroll-Presets $two -3; Click-Card $two 'last'
    $w = @((State).widgets.all)[1]
    Check 'another widget takes it, and listens to whom it did and hides when it did' ($w.look.hideFromCapture -and $w.settings.style -eq 'filled' -and $w.settings.colour -eq 'white' -and $w.look.background -eq 'dark' -and $w.look.corners -eq 30 -and
        $w.look.opacity -eq 0.8 -and $w.settings.programName -eq 'two') ($w | ConvertTo-Json -Compress -Depth 5)

    Click-Card $two 'copy'
    $text = if (Wait-Until { Test-Path "$data\clipboard.txt" } 3000) { Read-Shared "$data\clipboard.txt" } else { '' }
    Check 'its style is copied as one line, without the program and when it hides' ($text.StartsWith('soundhud-widget:{"format":1,"type":"waveform"') -and $text -notmatch 'two|program|microphone|hide|\n') $text
    Leave; Picture '27-copied'
    # Somebody has put another style into it, and a source.
    $sly = $text.Replace('"style":"filled"', '"style":"line","microphone":true,"program":"c:\\none\\three.exe","programName":"three"').Replace('"corners":30', '"corners":3000,"hideFromCapture":true,"hideOverFullScreen":true')
    [IO.File]::WriteAllText("$data\clipboard.txt", "  $sly`r`n")
    Click-Tile 1; Click-Card $one 'paste'
    $w = @((State).widgets.all)[0]
    Check 'pasted, it changes how a widget looks, and neither what it shows nor when it hides' (-not $w.look.hideFromCapture -and -not $w.look.hideOverFullScreen -and $w.settings.style -eq 'line' -and $w.look.corners -eq 48 -and $w.settings.programName -eq 'one' -and
        $w.settings.microphone -eq $false) ($w | ConvertTo-Json -Compress -Depth 5)
    $before = (State).widgets | ConvertTo-Json -Compress -Depth 8
    [void](LogSince)
    foreach ($junk in 'hello', $text.Substring(0, $text.Length - 1), ('soundhud-widget:' + '[' * 5000), ($text.Replace('"format":1', '"format":2')), ('x' * 3000000)) {
        [IO.File]::WriteAllText("$data\clipboard.txt", $junk)
        Click-Card $one 'paste'
        Check "what begins with $($junk.Substring(0, [Math]::Min(24, $junk.Length))) and has $($junk.Length) characters is no style" ((LogSince) -match 'is no style for it')
    }
    Leave; Picture '28-no-style'
    [IO.File]::WriteAllText("$data\clipboard.txt", $text)
    Click-Tile 3
    Click-Card (Place 3) 'paste' 'meter'
    Check 'nor is that of a waveform one for a level meter' ((LogSince) -match 'widget 3: what was to be pasted is no style for it')
    Check 'and nothing has changed' (((State).widgets | ConvertTo-Json -Compress -Depth 8) -eq $before)

    # In the list below the plus they are beside the name of their type, four of them in sight, and the user's at the end.
    Click-Tile 4; Leave; Picture '29-which'
    $at = ($panel.x + 90 + 160 - 76 + $(if ($Language -eq 'en') { 337 } else { 320 })), ($panel.y + 82 + 92 + 69)
    Scroll $at[0] $at[1] -3
    Click $at[0] $at[1]
    $w = @((State).widgets.all)[3]
    Check 'a new widget can begin with it' ((LogSince) -match 'widget 4, waveform, added as a preset' -and $w.settings.style -eq 'filled' -and $w.look.corners -eq 30 -and $w.settings.program -eq '')
    Click-Card (Place 4) 'remove'
    Check 'SoundHUD ends' (Stop-SoundHUD)

    Start-SoundHUD
    Hook 5
    Click-Tile 2; Leave; Picture '30-again'
    Click-Card $two 'place'
    $all = Presets
    Check 'after a restart it is there, and can be removed' ($all.Count -eq 1 -and $all[0].type -eq 'comet')
    Check 'the widget keeps the style' (@((State).widgets.all)[1].settings.style -eq 'filled')
    Check 'nobody asked for the real clipboard' (-not ((Read-Shared "$data\soundhud.log") -match 'the clipboard'))
    Check 'SoundHUD ends again' (Stop-SoundHUD)
}

# ---- what it costs

function Measure-SoundHUD([string]$what) {
    $cycles = [Win]::Cycles($script:soundhud.Handle)
    $from = [Win]::Now()
    Start-Sleep -Seconds 10
    $ms = ([Win]::Cycles($script:soundhud.Handle) - $cycles) / $perMs
    $took = [Win]::Now() - $from
    $listening = Captures
    Say ("  {0,-26} {1,7:0.0} ms of CPU in {2:0.0} s = {3:0.00} % of a core | {4} of {5} windows shown | {6} threads, {7} of them listen | {8:0.0} MB" -f `
        $what, $ms, ($took / 1000), ($ms / $took * 100), (ShownWindows).Count, (Windows).Count, $script:soundhud.Threads.Count, $listening, ($script:soundhud.PrivateMemorySize64 / 1MB))
}
function Say-Held([string]$what) {
    Start-Sleep -Seconds 3
    $script:soundhud.Refresh()
    Say ("  {0,-40} {1} handles | {2} threads | {3:0.0} MB" -f $what, $script:soundhud.HandleCount, $script:soundhud.Threads.Count, ($script:soundhud.PrivateMemorySize64 / 1MB))
}
# The ring of the countdown has 240 steps, and in the last minute the number is another one each second.
function Measure-Timers {
    Say 'a sleep timer, and the countdown'
    $now = { [int]([DateTime]::UtcNow - [DateTime]'1970-01-01').TotalSeconds }
    Set-Countdown '{}' ''
    Start-SoundHUD
    Start-Sleep -Seconds 3
    Measure-SoundHUD 'no timer'
    Flick '' 2
    Start-Sleep -Seconds 5
    Measure-SoundHUD '30 min, with the countdown'
    Flick; Start-Sleep -Seconds 3  # hides it
    Measure-SoundHUD '30 min, nobody looks'
    Flick; Start-Sleep -Seconds 1
    Flick '' 2; Start-Sleep -Seconds 5
    Measure-SoundHUD 'cancelled'
    [void](Stop-SoundHUD)
    Set-Countdown "{ `"sleep`": { `"minutes`": 5, `"ends`": $((& $now) + 58), `"length`": 330 } }" ''
    Start-SoundHUD
    Start-Sleep -Seconds 2
    Measure-SoundHUD 'the last minute, counting'
    Flick '' 2
    [void](Stop-SoundHUD)
}
# One of each at the same size, and the ring in a square with as many pixels.
function Measure-Kinds {
    Say-Frames
    foreach ($kind in @('waveform', 'bars', 360, 96), @('waveform', 'filled', 360, 96), @('spectrum', 'bars', 360, 96), @('spectrum', 'line', 360, 96), @('spectrum', 'ring', 186, 186), @('scope', '', 360, 96), @('meter', '', 360, 96)) {
        Say "$($kind[0]) $($kind[1])"
        $music = Start-Tone 'music' $playing
        Set-Widgets @(@{ type = $kind[0]; settings = "`"style`": `"$($kind[1])`""; w = $kind[2]; h = $kind[3] })
        Start-SoundHUD
        Start-Sleep -Seconds 3
        Measure-SoundHUD 'with sound'
        Stop-Process -Id $music.Id
        Start-Sleep -Seconds 10
        Measure-SoundHUD 'in silence'
        Flick
        Start-Sleep -Seconds 4
        Measure-SoundHUD 'hidden'
        [void](Stop-SoundHUD)
    }
    Say 'one of each, again and again'
    $music = Start-Tone 'music' $playing
    Set-Widgets @(@{ type = 'waveform'; w = 320; h = 60 }, @{ type = 'spectrum'; w = 320; h = 60 }, @{ type = 'spectrum'; settings = '"style": "ring"'; w = 120; h = 120 },
        @{ type = 'scope'; w = 320; h = 60 }, @{ type = 'meter'; settings = '"gradient": "amber"'; w = 320; h = 56 })
    Start-SoundHUD
    Start-Sleep -Seconds 3
    Measure-SoundHUD 'five with sound'
    foreach ($round in 1..4) { Hide-And-Show; Say-Held 'hidden and shown 20 times' }
    [void](Stop-SoundHUD)
}
function Hide-And-Show {
    foreach ($i in 1..40) { foreach ($event in 1, 2, 3) { [void][Win]::PostMessageW($script:main, 0x8000 + 10, [IntPtr]$event, [IntPtr]::Zero); Start-Sleep -Milliseconds 70 } }
}
function Say-Frames {
    $flush = [Win]::FlushMs()
    Say ("DWM has a frame every {0:0.0} ms, {1:0} a second{2}" -f $flush, (1000 / $flush), $(if ($flush -gt 40) { ': the monitors are off, and the numbers with sound are too low' }))
}
function Measure-Widgets {
    Say-Frames
    foreach ($count in 1, 3) {
        Say "$count of them"
        $music = Start-Tone 'music' $playing
        Set-Widgets (@(@{ type = 'waveform'; w = 360; h = 96 }) * $count)
        Start-SoundHUD
        Start-Sleep -Seconds 3
        Measure-SoundHUD 'with sound'
        Stop-Process -Id $music.Id
        Start-Sleep -Seconds 10
        Measure-SoundHUD 'in silence'
        Flick
        Start-Sleep -Seconds 5
        Measure-SoundHUD 'hidden'
        [void](Stop-SoundHUD)
    }
    Measure-Timers
    # The numbers are for reading, not checked. Handles rise by some 30, together with a few threads, and stay level
    # after about 120 times hidden and shown, which is more than there are here: to see that, let the first loop run 9 times
    # and give the tones and run-hidden.ps1 the minutes it takes.
    Say 'one of them, again and again'
    $music = Start-Tone 'music' $playing
    Set-Widgets @(@{ type = 'waveform'; w = 360; h = 96 })
    Start-SoundHUD
    foreach ($round in 1..3) {
        Hide-And-Show
        Say-Held 'hidden and shown 20 times'
    }
    foreach ($round in 1..3) {
        foreach ($i in 1..40) { [void][Win]::PostMessageW($script:main, 0x8000 + 10, [IntPtr]5, [IntPtr]::Zero); Start-Sleep -Milliseconds 220 }
        Say-Held 'the overlay shown and put away 20 times'
    }
    Check 'it is still there' ((ShownWindows).Count -eq 1 -and (Captures) -eq 1 -and -not (Seen))
    [void](Stop-SoundHUD)
}

$perMs = [Win]::CyclesPerMs()
try {
    Set-Content -LiteralPath "$data\settings.json" -Encoding ascii -Value "{ `"language`": `"$Language`", `"wheel`": { `"sectors`": [`"widgets`", `"mute.timed`", `"sleep.timer`", `"none`", `"none`", `"none`", `"none`", `"none`"] } }"
    Set-Content -LiteralPath "$data\state.json" -Encoding ascii -Value ('{ "overlay": { "open": [], "places": [ { "width": 1920, "height": 1080, "dpi": 96, "panels": [' +
        ' { "id": "widgets", "x": 100, "y": 12, "w": 340, "h": 231, "collapsed": false } ] } ] } }')
    if ($Cost) { Measure-Widgets } elseif ($EachKind) { Measure-Kinds } elseif ($Presets) { Test-Presets } else { Test-Widgets; Test-Visuals; Test-Timers; Test-Playing; Test-Presets }
} catch {
    $script:wrong++
    Say "WRONG $_ at line $($_.InvocationInfo.ScriptLineNumber)"
} finally {
    Get-Process -Name music, game, soundhud -ErrorAction SilentlyContinue | Where-Object { $_.Path -like "$tones\*" -or $_.Id -eq $script:soundhud.Id } | Stop-Process
    Say "$script:wrong wrong"
}
