# Checks the rules on the real sound stack, with programs of its own, and how long each takes.
#
#   tools\check-rules.ps1 -Work D:\tmp\soundhud-rules [-Language en|zh-CN]
#
# The programs are copies of tone.exe under different names, 70 dB below full scale. SoundHUD runs on a hidden desktop with
# data of its own and sees no programs but these (--sessions-under); it may touch neither the output device nor the master
# volume (src\core\reach.h). What happens to the programs is written down by rules.exe, with no code of SoundHUD's, and when
# a tone came out of the device is said by tone.exe, on the same clock.
#
# "Pause when headphones are unplugged" runs in rules.exe, over output devices that it makes up and players that play
# nothing (tools\player). Those have to be on the desktop in use, as Windows lists no others; there is nothing to see or
# hear. For those seconds the media keys of the keyboard may go to one of them.
#
# "Volume limit", "Volume key notice" and "App notification sounds" change what is the user's, so they are only switched on
# here; tools\vm\check-rules.ps1 is for them.
#
# Windows remembers every program that was ever heard, so the new ones have new names each time: five small files that the
# next run deletes, and an entry of Windows' for each. Prints a line for each step and ends with the number of steps that
# went wrong. Takes three minutes, or up to five while others make sounds. Pictures are in <Work>\*.png.
param(
    [Parameter(Mandatory)][string]$Work,
    [string]$Bin = '',  # build\x64\bin\Release of this checkout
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
$result = "$Work\result.txt"
. "$PSScriptRoot\sound-watch.ps1"
. "$PSScriptRoot\rail.ps1"
$heard = Get-Sound  # both here and on the hidden desktop: what SoundHUD must leave alone

$script:wrong = 0
function Say([string]$line) { Add-Content -LiteralPath $result -Value $line -Encoding utf8 }
function Check([string]$what, $ok, [string]$saw = '') {
    Assert-Sound $heard
    if (-not $ok) { $script:wrong++ }
    Say ("{0,-5} {1}{2}" -f $(if ($ok) { 'ok' } else { 'WRONG' }), $what, $(if ($saw) { "   [$saw]" }))
}
function Read-Shared([string]$path) {
    if (-not (Test-Path -LiteralPath $path)) { return '' }
    $file = [IO.File]::Open($path, 'Open', 'Read', 'ReadWrite, Delete')
    $reader = New-Object IO.StreamReader($file, [Text.Encoding]::UTF8)
    try { $reader.ReadToEnd() } finally { $reader.Close() }
}
function Wait-For([scriptblock]$condition, [int]$ms = 3000) {
    $clock = [Diagnostics.Stopwatch]::StartNew()
    do { if (& $condition) { return $true }; Start-Sleep -Milliseconds 20 } while ($clock.ElapsedMilliseconds -lt $ms)
    $false
}

# ---------------------------------------------------------------- headphones, on this desktop

function Test-Unplugged {
    Say 'Pause when headphones are unplugged'
    $players = @()
    try {
        foreach ($name in 'A', 'B', 'C') {
            Copy-Item "$Bin\player.exe" "$Work\SoundHUD.Test.$name.exe" -Force
            if (Test-Path "$Work\player-$name.log") { Remove-Item "$Work\player-$name.log" }
            $how = if ($name -eq 'C') { '--paused' } else { '' }
            $players += Start-Process "$Work\SoundHUD.Test.$name.exe" "--id SoundHUD.Test.$name.exe --log `"$Work\player-$name.log`" --seconds 40 $how" -PassThru -WindowStyle Hidden
            $null = Wait-For { (Read-Shared "$Work\player-$name.log") -match 'ready' }
        }
        $said = (& "$Bin\rules.exe" --unplug 2) -join "`n"
        $commands = { param($name) (@((Read-Shared "$Work\player-$name.log") -split "`r?`n" | Where-Object { $_ -match '^command' }) -join ', ') }
        Check 'two that play are paused, once' ((& $commands A) -eq 'command pause' -and (& $commands B) -eq 'command pause') "$(& $commands A); $(& $commands B)"
        Check 'one that is paused hears nothing' ((& $commands C) -eq '') (& $commands C)
        $first, $second = $said -split "`n"
        Check 'a notice says so' ($first -match '^paused 1 ([\d.]+): WH-1000XM5' -and [double]$Matches[1] -lt 1000) $first
        Check 'with nothing playing there is none' ($second -eq 'nothing 2') $second
    } finally {
        foreach ($p in $players) { if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force } }
    }
}

if (-not $Inner) {
    foreach ($old in 'result.txt', 'trace.txt', 'data\settings.json', 'data\state.json', 'data\soundhud.log') { if (Test-Path "$Work\$old") { Remove-Item "$Work\$old" } }
    Get-ChildItem $Work -Filter *.png | Remove-Item
    Get-ChildItem $tones -Filter new-*.exe | Remove-Item
    $stamp = Get-Date -Format 'MMddHHmmss'
    foreach ($i in 1..5) { Copy-Item "$Bin\tone.exe" "$tones\new-$stamp-$i.exe"; Copy-Item "$Bin\tone.exe" "$tones\kept$i.exe" -Force }
    foreach ($i in 1..10) { Copy-Item "$Bin\tone.exe" "$tones\many$i.exe" -Force }
    foreach ($name in 'alone', 'insists') { Copy-Item "$Bin\tone.exe" "$tones\$name.exe" -Force }
    # Who else has sound: device, process, mute, volume. Not the peak, which is their business.
    function Others { & "$Bin\sessions.exe" | Where-Object { $_ -notlike "*$tones*" } | ForEach-Object { $_ -replace '  (playing|-      )  peak \S+', '' } }
    $before = @(Others)
    Test-Unplugged
    Say "$wrong wrong so far"
    & "$PSScriptRoot\run-hidden.ps1" -Exe powershell.exe -Seconds 660 -WorkingDirectory $Work `
        -Arguments "-NoProfile -ExecutionPolicy Bypass -File `"$PSCommandPath`" -Work `"$Work`" -Bin `"$Bin`" -Language $Language -Inner"
    $said = @(Get-Content -LiteralPath $result -Encoding utf8)
    $said
    if ($said[-1] -notmatch '^\d+ wrong$') { 'WRONG it was ended before it was through'; '1 wrong' }
    $changed = @(Compare-Object $before @(Others))
    if ($changed) { "`nEverybody else, differences (programs that came or went, or were changed by somebody):"; $changed | ForEach-Object { "$($_.SideIndicator) $($_.InputObject)" } }
    else { "`nEverybody else: $($before.Count) lines, identical." }
    Show-Sound $heard
    return
}

# ---------------------------------------------------------------- on the hidden desktop

$script:wrong = [int]([regex]::Match((Read-Shared $result), '(\d+) wrong so far').Groups[1].Value)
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
    [DllImport("kernel32")] static extern bool QueryProcessCycleTime(IntPtr process, out ulong cycles);
    [DllImport("kernel32")] static extern bool QueryThreadCycleTime(IntPtr thread, out ulong cycles);
    [DllImport("kernel32")] static extern IntPtr GetCurrentThread();
    public static void Aware() { SetThreadDpiAwarenessContext((IntPtr)(-4)); }
    public static double Now() { return System.Diagnostics.Stopwatch.GetTimestamp() * 1000.0 / System.Diagnostics.Stopwatch.Frequency; }
    // The overlay has the class of the notices and is as high as the screen.
    public static IntPtr Find(int pid, string cls, int height) {
        IntPtr found = IntPtr.Zero;
        EnumDesktopWindows(IntPtr.Zero, (h, p) => {
            int owner; GetWindowThreadProcessId(h, out owner);
            var s = new StringBuilder(256); GetClassNameW(h, s, 256);
            RECT r; GetWindowRect(h, out r);
            if (owner == pid && s.ToString() == cls && r.b - r.t >= height) { found = h; return false; }
            return true;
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
    static IntPtr At(int x, int y) { return (IntPtr)((y << 16) | (x & 0xFFFF)); }
    public static void Click(IntPtr h, int x, int y) {
        SendMessageW(h, 0x200, IntPtr.Zero, At(x, y));
        SendMessageW(h, 0x201, (IntPtr)1, At(x, y));
        SendMessageW(h, 0x202, IntPtr.Zero, At(x, y));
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

# ---- the programs

$script:started = @{}
function Start-Tone([string]$name, [double]$seconds = 3, [string]$more = '') {
    $p = Start-Process "$tones\$name.exe" "--seconds $seconds --db -70 --say-when $more" -PassThru -WindowStyle Hidden -RedirectStandardOutput "$Work\$name.out"
    $null = $p.Handle
    $script:started[$name] = $p
}
function Wait-Tone([string]$name) { $script:started[$name].WaitForExit(20000) | Out-Null }
# When it came out of the device. After it has ended.
function Heard([string]$name) { [double]([regex]::Match((Read-Shared "$Work\$name.out"), 'heard ([\d.]+)').Groups[1].Value) }
# What happened to it, in order: what, at, volume.
function Trace([string]$name) {
    $id = $script:started[$name].Id
    foreach ($line in (Read-Shared "$Work\trace.txt") -split "`r?`n") {
        $what, $who, $at, $volume, $null = $line -split ' '
        if ($who -eq "$id") { [pscustomobject]@{ what = $what; at = [double]$at; volume = [double]$volume } }
    }
}
function Set-Tone([string]$name, [double]$to) { & "$Bin\sessions.exe" --under $tones --set $script:started[$name].Id $to | Out-Null }
# Plays them one after the other, and reads from Core Audio in the middle of each how loud it is set.
$script:found = @{}
function Play-Each([string[]]$names) {
    foreach ($name in $names) {
        Start-Tone $name 2
        Start-Sleep -Milliseconds 1000
        $row = @(& "$Bin\sessions.exe" | Where-Object { $_ -match "pid $($script:started[$name].Id) " })[0]
        $script:found[$name] = [double]([regex]::Match("$row", 'volume (\S+)').Groups[1].Value)
        Wait-Tone $name
    }
}
# All of them are set to this, and how long it took: after the first sound (before it when negative) and after the session
# was there, in milliseconds. Windows does not always tell everybody of a change, so the times are of those it told of.
function Say-Late([string]$what, [string[]]$names, [double]$to) {
    $late = @(); $after = @()
    foreach ($name in $names) {
        $all = @(Trace $name)
        $set = @($all | Where-Object { $_.what -eq 'volume' -and [Math]::Abs($_.volume - $to) -lt 0.005 })[0]
        if ($set) { $late += $set.at - (Heard $name); $after += $set.at - $all[0].at }
    }
    $right = -not @($names | Where-Object { [Math]::Abs($script:found[$_] - $to) -gt 0.005 })
    Check $what ($right -and $late.Count -ge $names.Count - 1 -and ($late | Measure-Object -Maximum).Maximum -lt 60) `
        ("set to $(($names | ForEach-Object { $script:found[$_].ToString('0.00') }) -join ' '); ms after the first sound: $(($late | ForEach-Object { $_.ToString('0') }) -join ', '); after the session: $(($after | ForEach-Object { $_.ToString('0') }) -join ', ')")
}
# Has Windows remember 100 % for these. With no rule on that would mind.
function Reset-Tones([string[]]$names) {
    foreach ($name in $names) { Start-Tone $name 2.5 }
    Start-Sleep -Milliseconds 700
    foreach ($name in $names) { Set-Tone $name 1 }
    foreach ($name in $names) { Wait-Tone $name }
}
function Volumes([string[]]$names) { ($names | ForEach-Object { $last = @(Trace $_ | Where-Object { $_.what -in 'new', 'volume' })[-1]; if ($last) { '{0:0.00}' -f $last.volume } else { 'none' } }) -join ' ' }

# ---- SoundHUD

function Start-SoundHUD {
    Assert-Sound $heard
    $script:soundhud = Start-Guarded "$Bin\soundhud.exe" "--data `"$data`" --sessions-under `"$tones`" --screen 1920x1080@96" "$data\soundhud.log"
    $found = Wait-For { $script:main = [Win]::Find($script:soundhud.Id, 'SoundHUD.Host', 0); $script:main -ne [IntPtr]::Zero } 10000
    if (-not $found) { throw 'SoundHUD did not start' }
    Start-Sleep -Milliseconds 1500
}
function Stop-SoundHUD {
    [void][Win]::SendMessageW($script:main, 0x10, [IntPtr]::Zero, [IntPtr]::Zero)
    $script:soundhud.WaitForExit(8000) | Out-Null
}
# What the keyboard hook sends (kMsgHook in src\app\main.cpp, wheel::Event): 5 the overlay's hotkey.
function Switch-Overlay { [void][Win]::SendMessageW($script:main, 0x8000 + 10, [IntPtr]5, [IntPtr]::Zero); Start-Sleep -Milliseconds 900 }
function Overlay { [Win]::Find($script:soundhud.Id, 'SoundHUD.Ui', 1080) }
function Settings { Start-Sleep -Milliseconds 900; (Read-Shared "$data\settings.json") | ConvertFrom-Json }
function State { Start-Sleep -Milliseconds 900; (Read-Shared "$data\state.json") | ConvertFrom-Json }
# The lines of the panel, from the top: 0 Volume limit, 1 Volume key notice, 2 Keep app volumes, 3 New app volume,
# 4 Pause when headphones are unplugged, 5 App notification sounds.
function Switch-Rules([int[]]$lines) {
    $p = @(@((State).overlay.places)[0].panels | Where-Object { $_.id -eq 'rules' })[0]
    foreach ($line in $lines) { [Win]::Click((Overlay), ($p.x + $p.w - 34), ($p.y + 56 + 40 * $line)); Start-Sleep -Milliseconds 400 }
}
function Rules { $r = (Settings).rules; "keys $($r.volumeKeys), keep $($r.keepAppVolumes), new $($r.newAppVolume), unplug $($r.pauseOnUnplug)" }

$perMs = [Win]::CyclesPerMs()
function Cpu { [Win]::Cycles($script:soundhud.Handle) / $perMs }
# What it holds, and what it uses while nobody does anything. Whoever starts or stops to play on this computer meanwhile
# wakes everybody who listens to sessions, so this goes on until there are ten seconds without any of that, up to twelve times.
function Get-Rest([string]$what) {
    Start-Sleep -Seconds 3
    $used = @()
    do { $from = Cpu; Start-Sleep -Seconds 10; $used += (Cpu) - $from } while ($used[-1] -ge 0.1 -and $used.Count -lt 12)
    $p = $script:soundhud; $p.Refresh()
    Say ("      {0,-34} {1,5:0.0} MB | {2,3} threads | {3,4} handles | ms of CPU in 10 s: {4}" -f $what, ($p.PrivateMemorySize64 / 1MB), $p.Threads.Count, $p.HandleCount, (($used | ForEach-Object { $_.ToString('0.00') }) -join ', '))
    $used[-1]
}
# Ten programs start one after the other and stop again.
function Get-Busy([string]$what) {
    $from = Cpu
    $clock = [Diagnostics.Stopwatch]::StartNew()
    foreach ($i in 1..10) { Start-Tone "many$i" 2; Start-Sleep -Milliseconds 150 }
    foreach ($i in 1..10) { Wait-Tone "many$i" }
    Start-Sleep -Seconds 6  # until nothing is in its first seconds
    Say ("      {0,-34} {1:0.0} ms of CPU in {2:0} s" -f $what, ((Cpu) - $from), $clock.Elapsed.TotalSeconds)
}

try {
    $trace = Start-Process "$Bin\rules.exe" "--trace `"$tones`" 650" -PassThru -WindowStyle Hidden -RedirectStandardOutput "$Work\trace.txt"
    if (-not (Wait-For { (Read-Shared "$Work\trace.txt") -match 'ready' } 5000)) { throw 'rules.exe does not trace' }
    $new = @(Get-ChildItem $tones -Filter new-*.exe | ForEach-Object { $_.BaseName } | Sort-Object)
    $kept = 1..5 | ForEach-Object { "kept$_" }
    # No sector, for the wheel is not used here, and nothing else that would do something by itself.
    $none = (1..8 | ForEach-Object { '"none"' }) -join ', '
    Set-Content -LiteralPath "$data\settings.json" -Value "{ `"language`": `"$Language`", `"wheel`": { `"sectors`": [$none] } }" -Encoding ascii
    Set-Content -LiteralPath "$data\state.json" -Value '{ "overlay": { "rail": ["rules"] } }' -Encoding ascii

    Say 'Everything off'
    Start-SoundHUD
    $null = Get-Rest 'at rest'
    Get-Busy 'ten programs start and stop'
    Check 'their volume stays as it was' ((Volumes (1..10 | ForEach-Object { "many$_" })) -eq ((1..10 | ForEach-Object { '1.00' }) -join ' ')) (Volumes (1..10 | ForEach-Object { "many$_" }))

    Reset-Tones ($kept + 'insists')  # what they had in an earlier run

    Say 'The panel'
    Start-Tone alone 12
    Switch-Overlay
    $x, $y = Get-RailButton "$data\soundhud.log" rules
    [Win]::Click((Overlay), $x, $y); Start-Sleep -Milliseconds 600
    Switch-Rules 1, 2, 3, 4
    Check 'four rules are on in settings.json' ((Rules) -eq 'keys True, keep True, new 50, unplug True') (Rules)
    [Win]::Shot((Overlay), "$Work\rules-on.png")
    Switch-Overlay
    $known = Wait-For { (Read-Shared "$data\soundhud.log") -match 'Windows has heard \d+ programs' } 5000
    Check 'and the programs are known that Windows has heard' $known ([regex]::Match((Read-Shared "$data\soundhud.log"), 'Windows has heard \d+ programs').Value)
    Wait-Tone alone
    Check 'one that was playing is left alone' ((Volumes alone) -eq '1.00') (Volumes alone)

    Say 'New app volume'
    Play-Each $new
    Say-Late 'five new programs, one after the other, are at 50 %' $new 0.5
    Start-Tone $new[0] 8; Start-Sleep -Milliseconds 5500; Set-Tone $new[0] 0.8; Wait-Tone $new[0]
    Start-Tone $new[0] 2; Wait-Tone $new[0]
    Check 'set to 80 % by its user, it is that the next time' ((Volumes $new[0]) -eq '0.80') (Volumes $new[0])
    foreach ($i in 1..10) { Start-Tone "many$i" 1 }
    foreach ($i in 1..10) { Wait-Tone "many$i" }
    Check 'ten that have been heard before are left alone' ((Volumes (1..10 | ForEach-Object { "many$_" })) -notmatch '0.50') (Volumes (1..10 | ForEach-Object { "many$_" }))

    Say 'Keep app volumes'
    foreach ($name in $kept) { Start-Tone $name 12 }  # what is set has to stand for two seconds
    Start-Sleep -Milliseconds 6000
    foreach ($name in $kept) { Set-Tone $name 0.3 }
    foreach ($name in $kept) { Wait-Tone $name }
    $entries = @((State).rules.volumes | Where-Object { $_.app -match '\\kept\d\.exe' -and [Math]::Abs($_.volume - 0.3) -lt 0.005 }).Count
    Check 'five programs set to 30 % by hand are in state.json' ($entries -eq 5) "$entries"
    Stop-Process -Id $soundhud.Id -Force; $soundhud.WaitForExit()
    Reset-Tones $kept
    Check 'SoundHUD is killed: Windows has them at 100 % again' ((Volumes $kept) -eq '1.00 1.00 1.00 1.00 1.00') (Volumes $kept)
    # From here on there is a limit for the current device as well, for what it costs. Nothing comes of it: it is nearly all
    # there is, and this SoundHUD may not change the volume.
    $settings = (Read-Shared "$data\settings.json") | ConvertFrom-Json
    $settings.rules | Add-Member volumeLimits ([pscustomobject]@{ [SoundWatch]::DefaultId(0) = 99 })
    [IO.File]::WriteAllText("$data\settings.json", ($settings | ConvertTo-Json -Depth 8))
    Start-SoundHUD
    Play-Each $kept
    Say-Late 'with SoundHUD, each is at 30 % when it starts' $kept 0.3

    Say 'A program that sets its own volume'
    Start-Tone insists 10; Start-Sleep -Milliseconds 6000; Set-Tone insists 0.3; Wait-Tone insists
    Start-Tone insists 10
    Start-Sleep -Milliseconds 500
    $id = $started.insists.Id
    $set = @(& "$Bin\rules.exe" --insist $tones $id 1 1 0.2)[0]
    Start-Sleep -Milliseconds 300
    $undone = @(Trace insists | Where-Object { $_.what -eq 'volume' -and $_.volume -lt 0.31 })[-1]
    Check 'once, half a second after it has started: undone' ((Volumes insists) -eq '0.30') ("after $(($undone.at - [double]($set -split ' ')[2]).ToString('0')) ms")
    $from = Cpu; $count = @(Trace insists).Count
    & "$Bin\rules.exe" --insist $tones $id 1 20 2 | Out-Null
    $undone = @(Trace insists | Select-Object -Skip $count | Where-Object { $_.what -eq 'volume' -and $_.volume -lt 0.31 }).Count
    Check 'forty times in two seconds: undone twice more and then left alone' ($undone -eq 2 -and (Volumes insists) -eq '1.00') ("$undone times, $(((Cpu) - $from).ToString('0.0')) ms of CPU")
    Wait-Tone insists
    $now = @((State).rules.volumes | Where-Object { $_.app -match '\\insists\.exe' }).volume
    Check 'what is kept is still 30 %' ([Math]::Abs($now - 0.3) -lt 0.005) "$now"

    Say 'All rules on'
    Check 'the limit as well' ((Read-Shared "$data\settings.json") -match '"volumeLimits"') ''
    $restOn = Get-Rest 'at rest'
    Check 'nothing is done at rest' ($restOn -lt 0.1) ("$($restOn.ToString('0.00')) ms in 10 s")
    Get-Busy 'ten programs start and stop'

    Say 'Off again'
    Switch-Overlay
    if ((Read-Shared "$data\settings.json") -match 'keepAppVolumes') { Switch-Rules 0, 1, 2, 3, 4 }
    Check 'settings.json has none' ((Rules) -eq 'keys , keep , new , unplug ' -and (Read-Shared "$data\settings.json") -notmatch 'volumeLimits') (Rules)
    [Win]::Shot((Overlay), "$Work\rules-off.png")
    Switch-Overlay
    $null = Get-Rest 'at rest'
    Get-Busy 'ten programs start and stop'
    Start-Tone $kept[0] 1.5; Start-Sleep -Milliseconds 700; Set-Tone $kept[0] 1; Wait-Tone $kept[0]
    Start-Tone $kept[0] 2; Wait-Tone $kept[0]
    Check 'nobody is turned down any more' ((Volumes $kept[0]) -eq '1.00') (Volumes $kept[0])
    Stop-SoundHUD
    Check 'SoundHUD ends' $soundhud.HasExited
} catch {
    $script:wrong++
    Say "WRONG $_ ($($_.InvocationInfo.ScriptLineNumber))"
} finally {
    foreach ($p in @($started.Values) + $soundhud + $trace) { if ($p -and -not $p.HasExited) { Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue } }
    Say "$wrong wrong"
}
