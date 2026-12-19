# Checks scenes on the real sound stack, with programs of its own: what a scene sets, what it gives back, what becomes of it
# when SoundHUD is killed on the way, and what it costs.
#
#   tools\check-scenes.ps1 -Work D:\tmp\soundhud-scenes [-Language en|zh-CN]
#
# The programs are copies of tone.exe under different names, 70 dB below full scale. SoundHUD runs on a hidden desktop with
# data of its own and sees no programs but these (--sessions-under). It may touch neither the output device nor the master
# volume (src\core\reach.h), so scenes that change those are for tools\vm\check-scenes.ps1; here they are made, and asked
# for a device that is not there. How loud the programs are is read and written down by sessions.exe and rules.exe, with no
# code of SoundHUD's.
#
# The only microphone that SoundHUD knows is the virtual one of Steam, "Steam Streaming Microphone" (--microphone). It is muted
# and opened; nothing is recorded, and no other recording device is changed. Where it is not there, or somebody uses it,
# those steps are left out, and a line says so.
#
# Prints a line for each step and ends with the number of steps that went wrong. Takes four minutes, or more while others
# make sounds. Pictures are in <Work>\*.png. ASCII only, see check-microphone.ps1.
param(
    [Parameter(Mandatory)][string]$Work,
    [string]$Bin = '',  # build\x64\bin\Release of this checkout
    [ValidateSet('en', 'zh-CN')][string]$Language = 'en',  # what SoundHUD speaks: written into its settings.json
    [string]$Microphone = '',  # found by itself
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
Add-Type -ReferencedAssemblies System.Drawing -TypeDefinition ([IO.File]::ReadAllText("$PSScriptRoot\vm\desk.cs"))
# Read with desk.cs: .NET has one wrapper for the list of devices in each process, and it is of the class that asked first.
function Get-Sound {
    $ids = [Sound]::Defaults()
    if (-not $ids[0]) { return 'none' }
    "$($ids -join ' '); master volume: $('{0:0.0}' -f ([Sound]::Volume($ids[0]) * 100))%$(if ([Sound]::Muted($ids[0])) { ' muted' })"
}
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

if (-not $Inner) {
    foreach ($old in 'result.txt', 'trace.txt', 'data\settings.json', 'data\state.json', 'data\soundhud.log') { if (Test-Path "$Work\$old") { Remove-Item "$Work\$old" } }
    Get-ChildItem $Work -Filter *.png | Remove-Item
    foreach ($name in 'music', 'game', 'chat', 'later') { Copy-Item "$Bin\tone.exe" "$tones\$name.exe" -Force }
    foreach ($i in 1..10) { Copy-Item "$Bin\tone.exe" "$tones\many$i.exe" -Force }
    # Who else has sound: device, process, mute, volume. Not the peak, which is their business.
    function Others { & "$Bin\sessions.exe" | Where-Object { $_ -notlike "*$tones*" } | ForEach-Object { $_ -replace '  (playing|-      )  peak \S+', '' } }
    $before = @(Others)
    $Microphone = @([Sound]::Inputs() | Where-Object { $_ -match '\|.*\((\d+- )?Steam Streaming Microphone\)$' } | ForEach-Object { ($_ -split '\|')[0] })[0]
    $used = @(& "$Bin\probe.exe" inputs) -join "`n"
    if ($Microphone -and ([Sound]::Muted($Microphone) -or [Sound]::InputDefaults() -contains $Microphone -or $used.Substring($used.IndexOf($Microphone)) -match 'recorded by')) { $Microphone = '' }
    function Microphones { @([Sound]::InputDefaults() -join ' ') + @([Sound]::Inputs() | Where-Object { -not $Microphone -or -not $_.StartsWith($Microphone) } | ForEach-Object { $id = ($_ -split '\|')[0]; "$id $([Sound]::Volume($id)) $([Sound]::Muted($id))" }) }
    $inputs = @(Microphones)
    & "$PSScriptRoot\run-hidden.ps1" -Exe powershell.exe -Seconds 900 -WorkingDirectory $Work `
        -Arguments "-NoProfile -ExecutionPolicy Bypass -File `"$PSCommandPath`" -Work `"$Work`" -Bin `"$Bin`" -Language $Language$(if ($Microphone) { " -Microphone $Microphone" }) -Inner"
    $said = @(Get-Content -LiteralPath $result -Encoding utf8)
    $said
    if ($said[-1] -notmatch '^\d+ wrong$') { 'WRONG it was ended before it was through'; '1 wrong' }
    if ($Microphone -and [Sound]::Muted($Microphone)) { [Sound]::SetMuted($Microphone, $false); 'WRONG the virtual microphone was still muted at the end' }
    if (Compare-Object $inputs @(Microphones)) { 'WRONG other microphones have changed' } else { "ok    $($inputs.Count) lines about other microphones, identical" }
    $changed = @(Compare-Object $before @(Others))
    if ($changed) { "`nEverybody else, differences (programs that came or went, or were changed by somebody):"; $changed | ForEach-Object { "$($_.SideIndicator) $($_.InputObject)" } }
    else { "`nEverybody else: $($before.Count) lines, identical." }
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
    [DllImport("user32")] static extern bool PostMessageW(IntPtr h, uint m, IntPtr w, IntPtr l);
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
    public static void Move(IntPtr h, int x, int y) { SendMessageW(h, 0x200, IntPtr.Zero, At(x, y)); }
    // Returns at once, and not when SoundHUD has looked at it.
    public static double Click(IntPtr h, int x, int y) {
        PostMessageW(h, 0x200, IntPtr.Zero, At(x, y));
        PostMessageW(h, 0x201, (IntPtr)1, At(x, y));
        double now = Now();
        PostMessageW(h, 0x202, IntPtr.Zero, At(x, y));
        return now;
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
function Start-Tone([string]$name, [double]$seconds) {
    $p = Start-Process "$tones\$name.exe" "--seconds $seconds --db -70" -PassThru -WindowStyle Hidden -RedirectStandardOutput "$Work\$name.out"
    $null = $p.Handle
    $script:started[$name] = $p
}
function Stop-Tone([string]$name) { $p = $script:started[$name]; if ($p -and -not $p.HasExited) { Stop-Process -Id $p.Id -Force; $p.WaitForExit() } }
function Set-Tone([string]$name, [string]$to) { & "$Bin\sessions.exe" --under $tones --set $script:started[$name].Id $to | Out-Null }
# As Windows has it now: "0.90", or "0.90 muted"; "-" when it does not play.
function Get-Tone([string]$name) {
    $row = @(& "$Bin\sessions.exe" | Where-Object { $_ -match "pid $($script:started[$name].Id) " })[0]
    if (-not $row) { return '-' }
    ([double][regex]::Match($row, 'volume (\S+)').Groups[1].Value).ToString('0.00') + $(if ($row -cmatch '  MUTED ') { ' muted' })
}
function Tones([string[]]$names = @('music', 'game', 'chat')) { ($names | ForEach-Object { "$_ $(Get-Tone $_)" }) -join ', ' }
function Wait-Tones([string]$wanted, [string]$what, [int]$ms = 3000) {
    $null = Wait-For { (Tones) -eq $wanted } $ms
    Check $what ((Tones) -eq $wanted) (Tones)
}
# What happened to it, in order: what, at, volume, muted.
function Trace([string]$name, [double]$from = 0) {
    $id = $script:started[$name].Id
    foreach ($line in (Read-Shared "$Work\trace.txt") -split "`r?`n") {
        $what, $who, $at, $volume, $muted = $line -split ' '
        if ($who -eq "$id" -and [double]$at -ge $from) { [pscustomobject]@{ name = $name; what = $what; at = [double]$at; volume = [double]$volume; muted = $muted -eq 'muted' } }
    }
}
# What was done to the three since then, in the order in which Windows told of it.
function Changes([double]$from) { @('music', 'game', 'chat' | ForEach-Object { Trace $_ $from } | Where-Object { $_.what -eq 'volume' } | Sort-Object at) }
function Say-Changes($all, [double]$from) { ($all | ForEach-Object { '{0} {1:0.00}{2} {3:0.0} ms' -f $_.name, $_.volume, $(if ($_.muted) { ' muted' }), ($_.at - $from) }) -join ', ' }

# ---- SoundHUD

function Start-SoundHUD {
    Assert-Sound $heard
    $script:soundhud = Start-Guarded "$Bin\soundhud.exe" "--data `"$data`" --sessions-under `"$tones`" --screen 1920x1080@96$(if ($Microphone) { " --microphone $Microphone" })" "$data\soundhud.log"
    $found = Wait-For { $script:main = [Win]::Find($script:soundhud.Id, 'SoundHUD.Host', 0); $script:main -ne [IntPtr]::Zero } 10000
    if (-not $found) { throw 'SoundHUD did not start' }
    Start-Sleep -Milliseconds 1000
}
function Stop-SoundHUD {
    [void][Win]::SendMessageW($script:main, 0x10, [IntPtr]::Zero, [IntPtr]::Zero)
    $script:soundhud.WaitForExit(8000) | Out-Null
}
# What the keyboard hook sends (kMsgHook in src\app\main.cpp, wheel::Event): 5 the overlay's hotkey.
function Switch-Overlay { [void][Win]::SendMessageW($script:main, 0x8000 + 10, [IntPtr]5, [IntPtr]::Zero); Start-Sleep -Milliseconds 900 }
function Overlay { [Win]::Find($script:soundhud.Id, 'SoundHUD.Ui', 1080) }
function Click([int[]]$at) { [Win]::Click((Overlay), 100 + $at[0], 60 + $at[1]) }  # from the corner of the panel
$tile = @((64, 74), (172, 74), (280, 74), (64, 150), (172, 150), (280, 150))  # in lines of three
$way = 260, 20                                                             # the pencil, or the arrow back
$lines = 0..4 | ForEach-Object { , @(310, (56 + 36 * $_)) }                   # the switches
$icon = 36, 244; $update = 172, 244; $remove = 308, 244
function Settings { Start-Sleep -Milliseconds 700; (Read-Shared "$data\settings.json") | ConvertFrom-Json }
function Scenes-State { $s = Read-Shared "$data\state.json"; if ($s) { ($s | ConvertFrom-Json).scenes } }
function Scene-On { (Scenes-State).on.id }
function Owed { $s = Scenes-State; if ($s.apps -or $s.on -or $s.turning) { "owes $(@($s.apps).Count), on $($s.on.id), turning $($s.turning)" } else { '' } }

$perMs = [Win]::CyclesPerMs()
function Cpu { [Win]::Cycles($script:soundhud.Handle) / $perMs }
# What it holds, and what it uses while nobody does anything. Whoever starts or stops to play on this computer meanwhile
# wakes everybody who listens to sessions, so this goes on until there are ten seconds without any of that, up to twelve times.
function Get-Rest([string]$what) {
    Start-Sleep -Seconds 4
    $used = @()
    do { $from = Cpu; Start-Sleep -Seconds 10; $used += (Cpu) - $from } while ($used[-1] -ge 0.1 -and $used.Count -lt 12)
    $p = $script:soundhud; $p.Refresh()
    Check "at rest, $what" ($used[-1] -lt 0.1) ("{0:0.0} MB, {1} threads, {2} handles; ms of CPU in 10 s: {3}" -f ($p.PrivateMemorySize64 / 1MB), $p.Threads.Count, $p.HandleCount, (($used | ForEach-Object { $_.ToString('0.00') }) -join ', '))
}
# Ten programs start one after the other and stop again.
function Get-Busy([string]$what) {
    $from = Cpu
    $clock = [Diagnostics.Stopwatch]::StartNew()
    foreach ($i in 1..10) { Start-Tone "many$i" 2; Start-Sleep -Milliseconds 150 }
    foreach ($i in 1..10) { $script:started["many$i"].WaitForExit(20000) | Out-Null }
    Start-Sleep -Seconds 2
    Say ("      ten programs start and stop, {0,-20} {1:0.0} ms of CPU in {2:0} s" -f $what, ((Cpu) - $from), $clock.Elapsed.TotalSeconds)
}

$before = 'music 0.90, game 0.60, chat 0.50'
$quiet = 'music 0.20, game 0.60, chat 0.40 muted'
$loud = 'music 1.00, game 0.10 muted, chat 0.50'
try {
    $trace = Start-Process "$Bin\rules.exe" "--trace `"$tones`" 890" -PassThru -WindowStyle Hidden -RedirectStandardOutput "$Work\trace.txt"
    if (-not (Wait-For { (Read-Shared "$Work\trace.txt") -match 'ready' } 5000)) { throw 'rules.exe does not trace' }
    $app = { param($name, $volume, $muted) @{ name = $name; path = "$tones\$name.exe"; volume = $volume; muted = $muted } }
    $gone = @{ device = '{0.0.0.00000000}.{00000000-0000-0000-0000-000000000000}'; name = 'WH-1000XM5' }
    $none = 1..8 | ForEach-Object { 'none' }  # the wheel is not used here
    $settings = @{ language = $Language; wheel = @{ sectors = $none }; scenes = @(
            @{ id = 'night'; icon = 'night'; apps = @((& $app music 20 $false), (& $app chat 40 $true), (& $app later 30 $false)) },
            @{ id = 'game'; icon = 'game'; apps = @((& $app music 100 $false), (& $app game 10 $true)) },
            @{ id = 'away'; icon = 'movie'; output = $gone; volume = @{ device = $gone.device; name = $gone.name; percent = 50 }; apps = @(, (& $app music 50 $false)) },
            @{ id = 'hush'; icon = 'meeting'; microphone = 'muted' },
            @{ id = 'talk'; icon = 'streaming'; microphone = 'open' }) }
    [IO.File]::WriteAllText("$data\settings.json", ($settings | ConvertTo-Json -Depth 8))
    $panel = @{ id = 'scenes'; x = 100; y = 60; w = 344; h = 274; collapsed = $false }
    $state = @{ overlay = @{ open = @('scenes'); rail = @('scenes'); places = @(@{ width = 1920; height = 1080; dpi = 96; panels = @($panel) }) } }
    [IO.File]::WriteAllText("$data\state.json", ($state | ConvertTo-Json -Depth 8))
    foreach ($name in 'music', 'game', 'chat') { Start-Tone $name 880 }
    Start-Sleep -Milliseconds 800
    Set-Tone music 0.9; Set-Tone game 0.6; Set-Tone chat 0.5; foreach ($name in 'music', 'game', 'chat') { Set-Tone $name unmute }
    if ((Tones) -ne $before) { throw "the programs are not as they are to be: $(Tones)" }

    Say 'No scene on'
    Start-SoundHUD
    Get-Rest 'no scene on'
    Get-Busy 'no scene on'
    Switch-Overlay
    $x, $y = Get-RailButton "$data\soundhud.log" scenes
    Check 'the rail has the panel' ($x -gt 0) "$x,$y"
    [Win]::Shot((Overlay), "$Work\scenes-off.png")
    Get-Rest 'the panel is seen'

    Say 'One scene, another one, and back'
    $at = Click $tile[0]
    Wait-Tones $quiet 'a click on Night sets all of them'
    $all = Changes $at
    Check 'who is muted is so first, and all of it is done at once' ($all.Count -eq 3 -and $all[0].name -eq 'chat' -and $all[0].muted -and $all[2].at - $all[0].at -lt 50) (Say-Changes $all $at)
    Check 'state.json has what comes back' ((Scene-On) -eq 'night') (Owed)
    Start-Sleep -Milliseconds 600
    [Win]::Shot((Overlay), "$Work\scenes-night.png")
    Start-Tone later 4
    $null = Wait-For { @(Trace later | Where-Object { $_.what -eq 'volume' }).Count }
    $new = @(Trace later | Where-Object { $_.what -eq 'new' })[0]; $set = @(Trace later | Where-Object { $_.what -eq 'volume' })[0]
    Check 'a program that starts now gets its volume' ((Get-Tone later) -eq '0.30') "$(Get-Tone later), $(($set.at - $new.at).ToString('0')) ms after its session was there"
    $at = Click $tile[1]
    Wait-Tones $loud 'a click on Game goes from one to the other'
    $all = Changes $at
    Check 'the game is muted and down first, then others become louder' ($all.Count -ge 4 -and $all[0].name -eq 'game' -and $all[1].name -eq 'game' -and -not $all[-1].muted) (Say-Changes $all $at)
    $null = Click $tile[1]
    Wait-Tones $before 'a click on it once more brings back what was there before the first'
    $null = $script:started.later.WaitForExit(8000)
    Start-Tone later 3; Start-Sleep -Milliseconds 700
    Check 'the program that had started under the scene is at 100 % the next time' ((Get-Tone later) -eq '1.00') (Get-Tone later)
    $null = $script:started.later.WaitForExit(8000)
    Check 'nothing is owed any more' (-not (Owed)) (Owed)

    Say 'A device that is not there'
    $null = Click $tile[2]
    Wait-Tones 'music 0.50, game 0.60, chat 0.50' 'the rest of the scene is set'
    Start-Sleep -Milliseconds 300
    [Win]::Shot((Overlay), "$Work\scenes-away.png")
    $null = Click $tile[2]
    Wait-Tones $before 'and given back'

    Say 'What somebody changes meanwhile'
    $null = Click $tile[0]
    Wait-Tones $quiet 'Night'
    Start-Sleep -Milliseconds 3500  # nobody has only just started
    Set-Tone music 0.35
    Start-Sleep -Milliseconds 300
    $null = Click $tile[0]
    Wait-Tones 'music 0.35, game 0.60, chat 0.50' 'stays'
    Set-Tone music 0.9

    Say 'At rest with a scene on'
    $null = Click $tile[0]
    Wait-Tones $quiet 'Night'
    Switch-Overlay
    Get-Rest 'a scene on'
    Get-Busy 'a scene on'
    Switch-Overlay

    Say 'The microphone'
    if ($Microphone) {
        $null = Click $tile[0]
        Wait-Tones $before 'no scene on'
        function Wait-Muted([bool]$muted, [string]$what) { Check $what (Wait-For { [Sound]::Muted($Microphone) -eq $muted }) $(if ([Sound]::Muted($Microphone)) { 'muted' } else { 'open' }) }
        function By-Hand([bool]$muted) { [Sound]::SetMuted($Microphone, $muted); Start-Sleep -Milliseconds 500 }
        $null = Click $tile[3]; Wait-Muted $true 'a scene mutes it'
        $null = Click $tile[3]; Wait-Muted $false 'and it is open again after it'
        $null = Click $tile[3]; Wait-Muted $true 'muted once more'
        Start-Sleep -Milliseconds 500
        By-Hand $false; By-Hand $true
        $null = Click $tile[3]; Start-Sleep -Milliseconds 800
        Wait-Muted $true 'opened and muted by hand meanwhile, it stays muted'
        $null = Click $tile[4]; Wait-Muted $false 'a scene opens it'
        Start-Sleep -Milliseconds 300
        $null = Click $tile[4]; Wait-Muted $true 'and it is muted again after it'
        $null = Click $tile[4]; Wait-Muted $false 'open once more'
        Start-Sleep -Milliseconds 500
        By-Hand $true
        $null = Click $tile[4]; Start-Sleep -Milliseconds 800
        Wait-Muted $true 'muted by hand meanwhile, it stays muted'
        $null = Click $tile[4]; Wait-Muted $false 'open, and SoundHUD is killed'
        Start-Sleep -Milliseconds 500
        By-Hand $true
        Stop-Process -Id $soundhud.Id -Force; $soundhud.WaitForExit()
        Start-SoundHUD
        Start-Sleep -Milliseconds 1500
        Wait-Muted $true 'muted by hand before that, it is not opened by the next start'
        Switch-Overlay
        $null = Click $tile[4]; Start-Sleep -Milliseconds 800
        Wait-Muted $true 'nor when the scene goes'
        By-Hand $false
        $null = Click $tile[0]
        Wait-Tones $quiet 'Night'
    } else { Say '      left out: the virtual microphone is not there, or somebody uses it' }

    Say 'Making and changing them'
    $null = Click $tile[5]; Start-Sleep -Milliseconds 500
    [Win]::Shot((Overlay), "$Work\scenes-choose.png")
    $null = Click $tile[5]  # Work
    $made = @((Settings).scenes)[5]
    $apps = ($made.apps | Where-Object { $_.path } | Sort-Object path | ForEach-Object { "$(Split-Path -Leaf $_.path) $($_.volume)$(if ($_.muted) { ' muted' })" }) -join ', '
    Check 'a new one has the sound as it is' ($made.id -eq 'work' -and $apps -eq 'chat.exe 40 muted, game.exe 60, music.exe 20' -and $made.output.name -and $null -ne $made.volume.percent) "$($made.id): output $([bool]$made.output.name), master volume $($made.volume.percent), microphone $($made.microphone), $apps"
    $null = Click $way; Start-Sleep -Milliseconds 400
    Set-Tone game 0.7
    $null = Click $update; Start-Sleep -Milliseconds 500
    [Win]::Shot((Overlay), "$Work\scenes-edit.png")
    $night = @((Settings).scenes)[0]
    Check 'Update to current' (@($night.apps | Where-Object { $_.path -like '*game.exe' }).volume -eq 70 -and $night.id -eq 'night' -and -not $night.output) "game $(@($night.apps | Where-Object { $_.path -like '*game.exe' }).volume)"
    $null = Click $lines[4]; Start-Sleep -Milliseconds 300
    $parts = @((Settings).scenes)[0]
    Check 'a part is switched off' (-not $parts.apps) "$($parts.PSObject.Properties.Name)"
    $null = Click $lines[4]; Start-Sleep -Milliseconds 300
    Check 'and on again as it was' (@((Settings).scenes)[0].apps.Count -eq $night.apps.Count) ''
    $null = Click $way; Start-Sleep -Milliseconds 400
    $null = Click $tile[0]
    # The scene had nothing to do with the game until then, so its 70 % are only what somebody has set.
    Wait-Tones 'music 0.90, game 0.70, chat 0.50' 'taken off after that, what the scene had changed is as before it'
    Check 'nothing is owed any more' (-not (Owed)) (Owed)
    Set-Tone game 0.6

    Say 'SoundHUD ends and comes back'
    $null = Click $tile[1]
    Wait-Tones $loud 'Game'
    Stop-SoundHUD
    Check 'the scene stays when SoundHUD exits' ((Tones) -eq $loud) (Tones)
    Stop-Tone chat; Start-Tone chat 600; Start-Sleep -Milliseconds 500
    Start-SoundHUD
    Switch-Overlay
    Check 'and is on when it is back' ((Scene-On) -eq 'game') (Scene-On)
    $null = Click $tile[1]
    Wait-Tones $before 'taken off then'

    # Wherever it is at that moment, the next start can undo it.
    $ends = @()
    foreach ($ms in 0, 10, 16, 20, 23, 26, 29, 32, 35, 38, 41, 44, 47, 50, 60, 100) {
        $at = Click $tile[0]
        while ([Win]::Now() - $at -lt $ms) { }
        Stop-Process -Id $soundhud.Id -Force; $soundhud.WaitForExit()
        $left = Tones
        Start-SoundHUD
        $on = Scene-On
        Switch-Overlay
        if ($on) { $null = Click $tile[0] }
        $null = Wait-For { (Tones) -eq $before }
        Start-Sleep -Milliseconds 300
        $ends += "$ms ms: $(if ($left -eq $before) { 'nothing yet' } elseif ($left -eq $quiet) { 'all' } else { $left })$(if ($on) { ', on' })"
        if ((Tones) -ne $before -or (Owed)) { Check "killed $ms ms after the click" $false "$(Tones); $(Owed)"; break }
    }
    Check 'killed sixteen times after a click, all is as before each time' ($ends.Count -eq 16) ($ends -join '; ')

    Say 'Off again'
    Switch-Overlay
    Get-Rest 'no scene on'
    Get-Busy 'no scene on'
    Stop-SoundHUD
    Check 'SoundHUD ends' $soundhud.HasExited
} catch {
    $script:wrong++
    Say "WRONG $_ ($($_.InvocationInfo.ScriptLineNumber))"
} finally {
    foreach ($p in @($started.Values) + $soundhud + $trace) { if ($p -and -not $p.HasExited) { Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue } }
    Say "$wrong wrong"
}
