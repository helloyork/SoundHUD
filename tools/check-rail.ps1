# Checks the rail of the overlay and the list of all panels in a real SoundHUD: what is there at first, a star taken away and
# given back, a panel from the list, a button dragged to another place, Esc in the middle of it, a rail with no room for
# more, and all of it again after a restart.
#
#   tools\check-rail.ps1 -Work D:\tmp\soundhud-rail [-Language en|zh-CN]
#
# SoundHUD runs on a hidden desktop with data of its own, and its window gets the messages the mouse would send. Nothing plays:
# it sees no programs at all (--sessions-under an empty folder), no panel but Scenes is opened, and that one empty.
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
    foreach ($old in 'result.txt', 'data\state.json', 'data\soundhud.log') { if (Test-Path "$Work\$old") { Remove-Item "$Work\$old" } }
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
# What the keyboard hook sends (kMsgHook in src\app\main.cpp, wheel::Event): 5 the overlay's hotkey, 6 Esc.
function Hook([int]$event) { [void][Win]::SendMessageW($script:main, 0x8000 + 10, [IntPtr]$event, [IntPtr]::Zero); Start-Sleep -Milliseconds 400 }
function Overlay { [Win]::Find($script:soundhud.Id, 'SoundHUD.Ui', $script:height) }
function Seen { $h = Overlay; $h -ne [IntPtr]::Zero -and [Win]::IsWindowVisible($h) }
function Picture([string]$name) { [Win]::Shot((Overlay), "$Work\$name.png") }
# Until the changes of the last action are in the file.
function Kept { Start-Sleep -Milliseconds 900; "$(((Get-RailLog "$data\state.json") | ConvertFrom-Json).overlay.rail)" }
function Rail { "$(@((Get-Rail "$data\soundhud.log").Keys))" }

# ---- the mouse. The screens are at 96 dpi.

function Click([int]$x, [int]$y) { $h = Overlay; [Win]::Move($h, $x, $y, $false); [Win]::Down($h, $x, $y); [Win]::Up($h, $x, $y); Start-Sleep -Milliseconds 350 }
function Click-Button([string]$id) { $x, $y = Get-RailButton "$data\soundhud.log" $id; Click $x $y }
function Click-Line([string]$id) { $x, $y, $star = (Get-RailList "$data\soundhud.log")[$id]; Click $x $y }
function Click-Star([string]$id) { $x, $y, $star = (Get-RailList "$data\soundhud.log")[$id]; Click $star $y }
# A button to the place that another one has, and the hand stays closed.
function Carry([string]$id, [string]$to) {
    $h = Overlay
    $x, $y = Get-RailButton "$data\soundhud.log" $id
    $null, $end = Get-RailButton "$data\soundhud.log" $to
    [Win]::Move($h, $x, $y, $false); [Win]::Down($h, $x, $y)
    foreach ($i in 1..30) { [Win]::Move($h, $x, [int]($y + ($end - $y) * $i / 30), $true); Start-Sleep -Milliseconds 8 }
    Start-Sleep -Milliseconds 250
    $x, $end
}
function Let-Go([int[]]$at) { [Win]::Up((Overlay), $at[0], $at[1]); Start-Sleep -Milliseconds 350 }

$first = 'volume output media mic who noise replay widgets'
$all = 'volume output media mic timers scenes who noise paths replay record widgets rules wheel'

function Test-Rail {
    Say '-- at first, 1920x1080'
    Start-SoundHUD '1920x1080@96'
    Hook 5
    Check 'the rail has what is wanted every day, All and the settings' ((Rail) -eq "$first all settings") (Rail)
    Picture '1-first'
    Click-Button 'all'
    $list = "$(@((Get-RailList "$data\soundhud.log").Keys))"
    Check 'All opens the list of every panel but the settings' ($list -eq $all) $list
    Picture '2-list'
    Click-Star 'media'
    Check 'a star taken away takes the panel off the rail, at once' ((Rail) -eq 'volume output mic who noise replay widgets all settings') (Rail)
    Check 'and state.json has the rest' ((Kept) -eq 'volume output mic who noise replay widgets') (Kept)
    Click-Star 'media'
    Check 'given back, it is where it was' ((Rail) -eq "$first all settings" -and (Kept) -eq $first) (Rail)
    Click-Star 'rules'
    Check 'another star puts a panel at the end' ((Rail) -eq "$first rules all settings" -and (Kept) -eq "$first rules") (Rail)
    [void](LogSince)
    Click-Line 'scenes'
    Check 'a name opens its panel, and the rail stays as it is' ((LogSince) -match 'panel scenes starts' -and (Rail) -eq "$first rules all settings")
    Hook 6
    Check 'the list is closed by then: Esc puts the overlay away' (-not (Seen))
    Hook 5; Click-Button 'all'; Hook 6
    Check 'with the list open, Esc closes only that' (Seen)
    Click-Button 'all'; Click 1500 900
    Check 'so does a click beside it' (Seen)

    Say '-- dragging'
    $at = Carry 'rules' 'output'
    Picture '3-dragging'
    Check 'nothing is written while a button is in the hand' ((Kept) -eq "$first rules") (Kept)
    Let-Go $at
    $moved = 'volume rules output media mic who noise replay widgets'
    Check 'let go, it is there' ((Rail) -eq "$moved all settings" -and (Kept) -eq $moved) (Rail)
    [void](LogSince)
    $at = Carry 'widgets' 'volume'
    Hook 6
    Let-Go $at
    Check 'Esc puts it back, the overlay stays, and no panel opens' ((Seen) -and (Kept) -eq $moved -and (LogSince) -notmatch 'panel \S+ (starts|stops)') (Kept)
}

function Test-Again {
    Say '-- the next time, 960x540'
    Check 'SoundHUD ends' (Stop-SoundHUD)
    Start-SoundHUD '960x540@96'
    Hook 5
    Check 'as many as there is room for, in the order they were left in, with All and the settings' ((Rail) -eq 'volume rules output media mic who noise all settings') (Rail)
    Click-Button 'all'
    Picture '4-full'
    Click-Star 'timers'
    Check 'the rail is full: a star does nothing' ((Rail) -eq 'volume rules output media mic who noise all settings' -and (Kept) -eq 'volume rules output media mic who noise replay widgets') (Kept)
    foreach ($id in 'rules', 'media', 'replay') { Click-Star $id }
    Check 'those that had no room take the places of others' ((Rail) -eq 'volume output mic who noise widgets all settings') (Rail)
    Click-Star 'timers'
    Check 'and there is room for one more' ((Rail) -eq 'volume output mic who noise widgets timers all settings') (Rail)
    foreach ($id in 'volume', 'output', 'mic', 'who', 'noise', 'widgets', 'timers') { Click-Star $id }
    Check 'nothing at all is a choice too' ((Rail) -eq 'all settings' -and (Kept) -eq '') (Rail)
    Hook 6
    Check 'SoundHUD ends' (Stop-SoundHUD)
    Start-SoundHUD '1920x1080@96'
    Hook 5
    Check 'and holds after a restart' ((Rail) -eq 'all settings') (Rail)

    Say '-- what it costs'
    $hold = { $script:soundhud.Refresh(); $script:soundhud.HandleCount }
    foreach ($i in 1..5) { Click-Button 'all'; Click 1500 900 }
    $before = & $hold
    foreach ($i in 1..30) { Click-Button 'all'; Click 1500 900 }
    $after = & $hold
    Check 'the list leaves nothing behind' ($after -le $before + 4) "$before handles, $after after 30 more"
    Click-Button 'all'
    Start-Sleep -Seconds 2
    $script:soundhud.Refresh(); $cpu = $script:soundhud.TotalProcessorTime.TotalMilliseconds
    Start-Sleep -Seconds 10
    $script:soundhud.Refresh(); $cpu = $script:soundhud.TotalProcessorTime.TotalMilliseconds - $cpu
    Say ("      the list open and nobody there: {0:0.0} ms of CPU in 10 s" -f $cpu)
    Check 'and ends' (Stop-SoundHUD)
    $complaints = @((Get-RailLog "$data\soundhud.log") -split "`r?`n" | Where-Object { $_ -match 'could not|failed|refused|no such' })
    Check 'nothing in the log is a complaint' ($complaints.Count -eq 0) (($complaints | Select-Object -First 3) -join ' / ')
}

$script:soundhud = $null
try {
    $none = (1..8 | ForEach-Object { '"none"' }) -join ', '
    [IO.File]::WriteAllText("$data\settings.json", "{ `"language`": `"$Language`", `"wheel`": { `"sectors`": [$none] } }")
    [IO.File]::WriteAllText("$data\state.json", '{ "overlay": { "open": [] } }')
    Test-Rail
    Test-Again
} catch {
    $script:wrong++
    Say "WRONG $_ at line $($_.InvocationInfo.ScriptLineNumber)"
} finally {
    if ($script:soundhud -and -not $script:soundhud.HasExited) { [void](Stop-SoundHUD); if (-not $script:soundhud.HasExited) { $script:soundhud.Kill() } }
    Say "$script:wrong wrong"
}
