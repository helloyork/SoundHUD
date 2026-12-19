# Checks the panel in which the wheel is arranged, in a real SoundHUD: from the settings into the panel, another function, a
# swap through the card and one by dragging, Esc in the middle of it, removing, adding, Reset and Undo. After each step the
# wheel opens and says in the log what it has. Then a sector that was not there before runs, and all of it holds after a
# restart.
#
#   tools\check-sectors.ps1 -Work D:\tmp\soundhud-sectors [-Language en|zh-CN]
#
# SoundHUD runs on a hidden desktop with data of its own, and its windows get the messages that the keyboard hook and the mouse
# would send. Nothing plays: it sees no programs at all (--sessions-under an empty folder). Two sectors run, Sound history
# and a scene that has nothing in it but the volume of an app that is not there.
#
# Prints a line for each step and ends with the number of steps that went wrong. Pictures are in <Work>\*.png. About a minute.
param(
    [Parameter(Mandatory)][string]$Work,
    [string]$Bin = '',  # build\x64\bin\Release of this checkout
    [ValidateSet('en', 'zh-CN')][string]$Language = 'en',
    [switch]$Inner
)
$ErrorActionPreference = 'Stop'
if (-not $Bin) { $Bin = Join-Path $PSScriptRoot '..\build\x64\bin\Release' }
$Bin = (Resolve-Path -LiteralPath $Bin).Path
New-Item -ItemType Directory -Force "$Work\none", "$Work\data" | Out-Null
$Work = (Resolve-Path -LiteralPath $Work).Path
$data = "$Work\data"

. "$PSScriptRoot\sound-watch.ps1"
. "$PSScriptRoot\rail.ps1"
$heard = Get-Sound

if (-not $Inner) {
    foreach ($old in 'result.txt', 'data\state.json', 'data\settings.json', 'data\soundhud.log') { if (Test-Path "$Work\$old") { Remove-Item "$Work\$old" } }
    Get-ChildItem $Work -Filter *.png | Remove-Item
    & "$PSScriptRoot\run-hidden.ps1" -Exe powershell.exe -Seconds 240 -WorkingDirectory $Work `
        -Arguments "-NoProfile -ExecutionPolicy Bypass -File `"$PSCommandPath`" -Work `"$Work`" -Bin `"$Bin`" -Language $Language -Inner"
    $said = @(Get-Content -LiteralPath "$Work\result.txt" -Encoding utf8)
    $said
    if ($said[-1] -notmatch '^\d+ wrong$') { 'WRONG it was ended before it was through'; '1 wrong' }
    Show-Sound $heard
    return
}

# ---------------------------------------------------------------- on the hidden desktop

Add-Type -ReferencedAssemblies System.Drawing -TypeDefinition @'
using System;
using System.Drawing;
using System.Drawing.Imaging;
using System.Runtime.InteropServices;
using System.Text;
public static class Win {
    [StructLayout(LayoutKind.Sequential)] struct RECT { public int l, t, r, b; }
    delegate bool EnumProc(IntPtr h, IntPtr p);
    [DllImport("user32")] static extern bool EnumDesktopWindows(IntPtr d, EnumProc f, IntPtr p);
    [DllImport("user32", CharSet = CharSet.Unicode)] static extern int GetClassNameW(IntPtr h, StringBuilder s, int n);
    [DllImport("user32")] static extern uint GetWindowThreadProcessId(IntPtr h, out int pid);
    [DllImport("user32")] static extern bool GetWindowRect(IntPtr h, out RECT r);
    [DllImport("user32")] public static extern bool IsWindowVisible(IntPtr h);
    [DllImport("user32")] public static extern IntPtr SendMessageW(IntPtr h, uint m, IntPtr w, IntPtr l);
    [DllImport("user32")] static extern bool PrintWindow(IntPtr h, IntPtr dc, uint flags);
    [DllImport("user32")] static extern IntPtr SetThreadDpiAwarenessContext(IntPtr c);
    public static void Aware() { SetThreadDpiAwarenessContext((IntPtr)(-4)); }
    // The window of a process with this class that is at least this high.
    public static IntPtr Find(int pid, string cls, int height) {
        IntPtr found = IntPtr.Zero;
        EnumDesktopWindows(IntPtr.Zero, (h, p) => {
            int owner; GetWindowThreadProcessId(h, out owner);
            var s = new StringBuilder(256); GetClassNameW(h, s, 256);
            RECT r; GetWindowRect(h, out r);
            if (owner != pid || s.ToString() != cls || r.b - r.t < height) return true;
            found = h;
            return false;
        }, IntPtr.Zero);
        return found;
    }
    public static void Shot(IntPtr h, string path) {
        Aware();
        RECT r; GetWindowRect(h, out r);
        using (var bmp = new Bitmap(r.r - r.l, r.b - r.t, PixelFormat.Format32bppRgb)) {
            using (var g = Graphics.FromImage(bmp)) {
                IntPtr dc = g.GetHdc();
                PrintWindow(h, dc, 2);
                g.ReleaseHdc(dc);
            }
            bmp.Save(path, ImageFormat.Png);
        }
    }
    // Client pixels. The answer comes back when the window has dealt with it.
    static IntPtr Pack(int x, int y) { return (IntPtr)((y << 16) | (x & 0xFFFF)); }
    public static void Move(IntPtr h, int x, int y, bool held) { SendMessageW(h, 0x200, (IntPtr)(held ? 1 : 0), Pack(x, y)); }
    public static void Down(IntPtr h, int x, int y) { SendMessageW(h, 0x201, (IntPtr)1, Pack(x, y)); }
    public static void Up(IntPtr h, int x, int y) { SendMessageW(h, 0x202, IntPtr.Zero, Pack(x, y)); }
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
# The new lines of the log.
function LogSince {
    $lines = @((Get-RailLog "$data\soundhud.log") -split "`r?`n" | Where-Object { $_ })
    $new = @($lines | Select-Object -Skip $script:read)
    $script:read = $lines.Count
    $new -join "`n"
}

# ---- SoundHUD

function Start-SoundHUD([string]$screen) {
    $script:height = [int]($screen -split '[x@]')[1]
    $script:soundhud = Start-Guarded "$Bin\soundhud.exe" "--data `"$data`" --sessions-under `"$Work\none`" --screen $screen" "$data\soundhud.log"
    for ($i = 0; $i -lt 400 -and -not $script:soundhud.HasExited; ++$i) {
        $script:main = [Win]::Find($script:soundhud.Id, 'SoundHUD.Host', 0)
        if ($script:main -ne [IntPtr]::Zero) { Start-Sleep -Milliseconds 1000; return }
        Start-Sleep -Milliseconds 25
    }
    throw 'SoundHUD did not start'
}
function Stop-SoundHUD {
    [void][Win]::SendMessageW($script:main, 0x10, [IntPtr]::Zero, [IntPtr]::Zero)
    $script:soundhud.WaitForExit(8000)
}
# What the keyboard hook sends (kMsgHook in src\app\main.cpp, wheel::Event): 1 the wheel opens, 2 a direction, 3 it is let go
# of, 4 it is cancelled, 5 the overlay's hotkey, 6 Esc.
function Hook([int]$event, [int]$with = 0) { [void][Win]::SendMessageW($script:main, 0x8000 + 10, [IntPtr]$event, [IntPtr]$with); Start-Sleep -Milliseconds 300 }
function Overlay { [Win]::Find($script:soundhud.Id, 'SoundHUD.Ui', $script:height) }
function Seen { $h = Overlay; $h -ne [IntPtr]::Zero -and [Win]::IsWindowVisible($h) }
function Picture([string]$name) { [Win]::Move((Overlay), 4, ($script:height - 4), $false); Start-Sleep -Milliseconds 300; [Win]::Shot((Overlay), "$Work\$name.png") }
# What is in the file once the last change is in it; none while the wheel is the default one.
function Kept {
    Start-Sleep -Milliseconds 900
    $wheel = ((Get-RailLog "$data\settings.json") | ConvertFrom-Json).wheel
    if ($wheel) { "$($wheel.sectors)" } else { 'none' }
}
# What the wheel has when it opens. It says so in the log when that is something else than the last time.
function Opened {
    Hook 1; Hook 4
    $lines = [regex]::Matches((Get-RailLog "$data\soundhud.log"), '(?m)\bsectors: ([^\r\n]+)')
    $lines[$lines.Count - 1].Groups[1].Value -replace ', ', ' '
}
function Check-Wheel([string]$what, [string]$expected, [string]$file = $expected) {
    $open = Opened; $kept = Kept
    Check $what ($open -eq $expected -and $kept -eq $file) $(if ($open -eq $expected) { $open } else { "$open; in the file $kept" })
}

# ---- the mouse. The screens are at 96 dpi.

function Click([int]$x, [int]$y) { $h = Overlay; [Win]::Move($h, $x, $y, $false); [Win]::Down($h, $x, $y); [Win]::Up($h, $x, $y); Start-Sleep -Milliseconds 350 }
function Panel([string]$id) { @(((Get-RailLog "$data\state.json") | ConvertFrom-Json).overlay.places | Where-Object { $_.height -eq $script:height })[0].panels | Where-Object { $_.id -eq $id } }
# Where sector i of n is in the panel, which has the ring as large as on the screen: 150 to its edge, 106 to the symbols.
function Sector([int]$i, [int]$n, [double]$away = 106) {
    $p = Panel 'wheel'
    $angle = 2 * [Math]::PI * $i / $n
    [int]($p.x + 164 + $away * [Math]::Sin($angle)), [int]($p.y + 190 - $away * [Math]::Cos($angle))
}
function Click-Sector([int]$i, [int]$n) { $x, $y = Sector $i $n; Click $x $y }
function Click-Plus { $x, $y = Sector 0 8 0; Click $x $y }
# The lines of the card that has been opened last: "wheel card: output 512,300; ...".
function Card {
    $lines = [regex]::Matches((Get-RailLog "$data\soundhud.log"), '(?m)\bwheel card: ([^\r\n]+)')
    $card = [ordered]@{}
    foreach ($line in $lines[$lines.Count - 1].Groups[1].Value -split '; ') { $id, $at = $line -split ' '; $card[$id] = [int[]]($at -split ',') }
    $card
}
function Choose([string]$id) { $x, $y = (Card)[$id]; if (-not $x) { throw "the card has no $id" }; Click $x $y }
# Reset and Undo are at the right of the title bar, before the two buttons of every panel.
function Click-Bar { $p = Panel 'wheel'; Click ($p.x + $p.w - 92) ($p.y + 20) }
# From one sector to another, or to anywhere, and the hand stays closed.
function Carry([int[]]$from, [int[]]$to) {
    $h = Overlay
    [Win]::Move($h, $from[0], $from[1], $false); [Win]::Down($h, $from[0], $from[1])
    foreach ($i in 1..20) { [Win]::Move($h, [int]($from[0] + ($to[0] - $from[0]) * $i / 20), [int]($from[1] + ($to[1] - $from[1]) * $i / 20), $true); Start-Sleep -Milliseconds 8 }
    Start-Sleep -Milliseconds 100
}
function Let-Go([int[]]$at) { [Win]::Up((Overlay), $at[0], $at[1]); Start-Sleep -Milliseconds 300 }

$default = 'output media.play_pause solo mute.foreground widgets replay.save mic.mute who'
$functions = 'output input mute.foreground solo ab mute.timed sleep.timer scene media.previous media.play_pause media.next mic.mute mic.test memo replay.save record who overlay widgets'

function Test-Arranging {
    Say '-- the wheel as it comes, 1366x768'
    Start-SoundHUD '1366x768@96'
    Check-Wheel 'it has the eight' $default 'none'
    Hook 5
    Click-Button 'settings'
    $s = Panel 'settings'
    Picture '1-settings'
    Say 'look  1-settings.png must show: the settings with five lines, the first one Wheel with the button Edit'
    Click ($s.x + $s.w - 30) ($s.y + 56)
    Check 'Edit in the first line of the settings opens the panel' ((LogSince) -match 'panel wheel starts')
    Click ($s.x + $s.w - 20) ($s.y + 20)  # the settings are closed, and out of the way
    Picture '2-wheel'

    Say '-- another function'
    Click-Sector 0 8
    $card = "$(@((Card).Keys))"
    Check 'a click on a sector opens every function, the scene and Remove, all of it in sight' ($card -eq ($functions -replace 'sleep.timer scene', 'sleep.timer scene scene.late') + ' remove') $card
    Picture '3-card'
    Choose 'input'
    Check-Wheel 'it is on the wheel the next time that opens, and in settings.json' ($default -replace '^output', 'input')
    Click-Sector 0 8
    Choose 'who'
    $now = 'who media.play_pause solo mute.foreground widgets replay.save mic.mute input'
    Check-Wheel 'one that is elsewhere on the wheel swaps' $now
    Click-Sector 3 8; Hook 6
    Check 'Esc closes the card, and the overlay stays' (Seen)
    Check-Wheel 'and the wheel is as it was' $now

    Say '-- dragging'
    $to = Sector 4 8
    Carry (Sector 2 8) $to
    Check 'nothing has happened while a sector is in the hand' ((Kept) -eq $now)
    [Win]::Shot((Overlay), "$Work\4-dragging.png")
    Let-Go $to
    $now = 'who media.play_pause widgets mute.foreground solo replay.save mic.mute input'
    Check-Wheel 'let go over another one, the two have swapped' $now
    Carry (Sector 1 8) (Sector 5 8); Hook 6; Let-Go (Sector 5 8)
    Check 'Esc puts it back, and the overlay stays' ((Seen) -and (Kept) -eq $now)
    foreach ($away in 0, 170) { $end = Sector 5 8 $away; Carry (Sector 1 8) $end; Let-Go $end }
    Check-Wheel 'let go in the middle or beside the ring, nothing has happened' $now

    Say '-- while the wheel itself is open'
    Hook 1
    Click-Sector 1 8
    Choose 'memo'
    $open = [regex]::Matches((Get-RailLog "$data\soundhud.log"), '(?m)\bsectors: ([^\r\n]+)')
    Check 'it keeps what it was opened with' (($open[$open.Count - 1].Groups[1].Value -replace ', ', ' ') -eq $now)
    Hook 4
    $now = $now -replace 'media.play_pause', 'memo'
    Check-Wheel 'and has the change the next time' $now

    Say '-- fewer and more'
    for ($n = 8; $n -gt 2; --$n) { Click-Sector 1 $n; Choose 'remove' }
    Check-Wheel 'removed down to two' 'who input'
    Click-Sector 1 2
    Check 'two are the fewest' (-not (Card).Contains('remove'))
    Hook 6
    Picture '5-two'
    Click-Plus
    Check 'the plus offers what is not there yet' (-not (Card).Contains('who') -and -not (Card).Contains('remove') -and (Card).Contains('output')) "$(@((Card).Keys).Count) functions"
    Choose 'scene.late'
    Check-Wheel 'it goes to the end' 'who input scene.late'
    foreach ($id in 'ab', 'overlay', 'record', 'media.next', 'memo') { Click-Plus; Choose $id }
    $now = 'who input scene.late ab overlay record media.next memo'
    Check-Wheel 'up to eight' $now
    [void](LogSince)
    Click-Plus
    Check 'and then there is no plus' ((LogSince) -notmatch 'wheel card')

    Say '-- Reset and Undo'
    Click-Bar
    Check-Wheel 'Reset brings back the eight, and settings.json says nothing about them' $default 'none'
    Click-Bar
    Check-Wheel 'Undo brings back what there was' $now
    Click-Bar
    $to = Sector 1 8; Carry (Sector 0 8) $to; Let-Go $to
    Click-Bar
    Check-Wheel 'after another change there is only Reset' $default 'none'
    Click-Bar
    $arranged = 'media.play_pause output solo mute.foreground widgets replay.save mic.mute who'
    Check-Wheel 'which can be undone as well' $arranged
    Click-Sector 1 8; Choose 'scene.late'
    Click-Sector 0 8; Choose 'who'
    $script:last = 'who scene.late solo mute.foreground widgets replay.save mic.mute media.play_pause'
    Check-Wheel 'two more for what follows' $script:last

    Say '-- what is there now runs'
    Hook 5
    Check 'the overlay is away' (-not (Seen))
    [void](LogSince)
    Hook 1; Hook 2 1; Hook 3
    Start-Sleep -Milliseconds 600
    $log = LogSince
    Check 'a scene from its sector' ($log -match 'scene\.late for ' -and $log -notmatch 'no such sector' -and ((Get-RailLog "$data\state.json") | ConvertFrom-Json).scenes.on.id -eq 'late') (($log -split "`n" | Where-Object { $_ -match 'scene' } | Select-Object -First 2) -join ' / ')
    Hook 1; Hook 2 0; Hook 3
    Check 'Sound history at the top' ((LogSince) -match 'panel who starts' -and (Seen))
}

function Test-Again {
    Say '-- the next time, 960x540'
    Check 'SoundHUD ends' (Stop-SoundHUD)
    [IO.File]::WriteAllText("$data\state.json", '{ "overlay": { "open": [] } }')
    Start-SoundHUD '960x540@96'
    Check-Wheel 'the wheel is as it was left' $script:last
    Hook 5
    Click-Button 'all'
    $x, $y, $star = (Get-RailList "$data\soundhud.log")['wheel']
    Click $x $y
    $p = Panel 'wheel'
    Check 'the list of all panels opens the panel, as large as the whole ring' ($p.w -eq 328 -and $p.h -eq 354) "$($p.w)x$($p.h)"
    Click-Sector 0 8
    $card = "$(@((Card).Keys))"
    Check 'all of the card is in sight here too' ($card -match '^output .* remove$') "$(@((Card).Keys).Count) lines"
    Picture '6-low'
    Hook 6

    Say '-- what it costs'
    $hold = { $script:soundhud.Refresh(); $script:soundhud.HandleCount }
    foreach ($i in 1..5) { Click-Sector 0 8; Hook 6 }
    $before = & $hold
    foreach ($i in 1..20) { Click-Sector 0 8; Hook 6 }
    $after = & $hold
    Check 'the card leaves nothing behind' ($after -le $before + 4) "$before handles, $after after 20 more"
    $rest = { param($seconds) $script:soundhud.Refresh(); $cpu = $script:soundhud.TotalProcessorTime.TotalMilliseconds; Start-Sleep -Seconds $seconds; $script:soundhud.Refresh(); $script:soundhud.TotalProcessorTime.TotalMilliseconds - $cpu }
    Start-Sleep -Seconds 2
    Say ("      the panel in sight and nobody there: {0:0.0} ms of CPU in 10 s" -f (& $rest 10))
    Hook 6
    Start-Sleep -Seconds 2
    $cpu = & $rest 10
    Check 'nothing runs once the overlay is away' ($cpu -lt 16) ("{0:0.0} ms of CPU in 10 s, with the panel Wheel open" -f $cpu)
    Check 'and ends' (Stop-SoundHUD)
    $complaints = @((Get-RailLog "$data\soundhud.log") -split "`r?`n" | Where-Object { $_ -match 'could not|failed|refused|no such' })
    Check 'nothing in the log is a complaint' ($complaints.Count -eq 0) (($complaints | Select-Object -First 3) -join ' / ')
}

function Click-Button([string]$id) { $x, $y = Get-RailButton "$data\soundhud.log" $id; Click $x $y }

$script:soundhud = $null
try {
    $scene = '{ "id": "late", "icon": "night", "apps": [ { "name": "none", "path": "C:\\none\\none.exe", "volume": 50 } ] }'
    [IO.File]::WriteAllText("$data\settings.json", "{ `"language`": `"$Language`", `"scenes`": [ $scene ] }")
    [IO.File]::WriteAllText("$data\state.json", '{ "overlay": { "open": [] } }')
    Test-Arranging
    Test-Again
} catch {
    $script:wrong++
    Say "WRONG $_ at line $($_.InvocationInfo.ScriptLineNumber)"
} finally {
    if ($script:soundhud -and -not $script:soundhud.HasExited) { [void](Stop-SoundHUD); if (-not $script:soundhud.HasExited) { $script:soundhud.Kill() } }
    Say "$script:wrong wrong"
}
