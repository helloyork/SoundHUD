# Checks A/B, the two groups of apps that take turns, on the real sound stack with programs of its own.
#
#   tools\check-ab.ps1 -Work D:\tmp\soundhud-ab [-Switches 50] [-Kills 20] [-Language en|zh-CN]
#
# The programs are copies of tone.exe under different names, 60 dB below full scale. SoundHUD runs on a hidden desktop with
# its own data folder and with --sessions-under, so that it neither sees nor changes the sound of anything else. It gets
# the messages that its keyboard hook would send; no key is pressed. After each step the mutes are read back from Core
# Audio by sessions.exe, which uses none of SoundHUD's code for it. The sessions of everybody else are listed before and after.
#
# A second sessions.exe writes down when Windows announces each mute, on the clock this script reads when it sends the
# press. From that come the times: from the press to the last mute, and for how long nobody of either group was heard, or
# somebody of both. The last is wrong whenever it happens. The other times are for reading: they mean little while
# something else keeps the computer busy, and the first line says when a compiler does.
#
# Prints a line for each step and ends with the number of steps that went wrong.
param(
    [Parameter(Mandatory)][string]$Work,
    [string]$Bin = '',  # build\x64\bin\Release of this checkout
    [int]$Switches = 50,
    [int]$Kills = 20,
    [ValidateSet('en', 'zh-CN')][string]$Language = 'en',  # what SoundHUD speaks: written into its settings.json
    [switch]$Inner
)
$ErrorActionPreference = 'Stop'
if (-not $Bin) { $Bin = Join-Path $PSScriptRoot '..\build\x64\bin\Release' }
$Bin = (Resolve-Path -LiteralPath $Bin).Path
. "$PSScriptRoot\sound-watch.ps1"
$heard = Get-Sound  # both here and on the hidden desktop: what SoundHUD must leave alone
$tones = Join-Path $Work 'tones'
$result = Join-Path $Work 'result.txt'

if (-not $Inner) {
    New-Item -ItemType Directory -Force $tones | Out-Null
    $Work = (Resolve-Path -LiteralPath $Work).Path
    $tones = Join-Path $Work 'tones'
    foreach ($name in 'music', 'player', 'chat', 'call', 'late', 'game') { Copy-Item "$Bin\tone.exe" "$tones\$name.exe" -Force }
    foreach ($old in $result, "$Work\data\state.json", "$Work\data\soundhud.log") { if (Test-Path $old) { Remove-Item $old } }
    # Who else has sound: device, process, mute, volume. Not the peak, which is their business.
    function Others { & "$Bin\sessions.exe" | Where-Object { $_ -notlike "*$tones*" } | ForEach-Object { $_ -replace '  (playing|-      )  peak \S+', '' } }
    $before = @(Others)
    & "$PSScriptRoot\run-hidden.ps1" -Exe powershell.exe -Seconds (300 + $Switches + 5 * $Kills) -WorkingDirectory $Work `
        -Arguments "-NoProfile -ExecutionPolicy Bypass -File `"$PSCommandPath`" -Work `"$Work`" -Bin `"$Bin`" -Switches $Switches -Kills $Kills -Language $Language -Inner"
    $after = @(Others)
    Get-Content -LiteralPath $result -Encoding utf8
    $changed = @(Compare-Object $before $after)
    if ($changed) { "`nEverybody else, differences (programs that came or went, or were changed by somebody):"; $changed | ForEach-Object { "$($_.SideIndicator) $($_.InputObject)" } }
    else { "`nEverybody else: $($before.Count) sessions, identical." }
    Show-Sound $heard
    return
}

# ---------------------------------------------------------------- on the hidden desktop

Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;

public static class Win {
    [DllImport("user32", CharSet = CharSet.Unicode)] public static extern IntPtr FindWindowW(string cls, string title);
    [DllImport("user32")] public static extern bool PostMessageW(IntPtr h, uint msg, IntPtr wp, IntPtr lp);
    [DllImport("kernel32")] static extern bool QueryProcessCycleTime(IntPtr process, out ulong cycles);
    [DllImport("kernel32")] static extern bool QueryThreadCycleTime(IntPtr thread, out ulong cycles);
    [DllImport("kernel32")] static extern IntPtr GetCurrentThread();

    // The milliseconds of QueryPerformanceCounter.
    public static double Now() { return System.Diagnostics.Stopwatch.GetTimestamp() * 1000.0 / System.Diagnostics.Stopwatch.Frequency; }
    public static double Cycles(IntPtr process) { ulong n; QueryProcessCycleTime(process, out n); return n; }
    // What a thread that does nothing but this uses in a millisecond: the best of a few, one that nobody interrupted.
    public static double CyclesPerMs() {
        double best = 0;
        for (int i = 0; i < 20; ++i) {
            ulong a, b; QueryThreadCycleTime(GetCurrentThread(), out a);
            double t = Now();
            while (Now() - t < 10) { }
            QueryThreadCycleTime(GetCurrentThread(), out b);
            best = Math.Max(best, (b - a) / (Now() - t));
        }
        return best;
    }
}
'@
$script:wrong = 0
$script:tone = @{}  # key -> pid and window
function Say([string]$line) { Add-Content -LiteralPath $result -Value $line -Encoding utf8 }
function Check([string]$what, [bool]$good, [string]$saw = '') {
    if (-not $good) { $script:wrong++ }
    Say ("{0,-5} {1,-74} {2}" -f $(if ($good) { 'ok' } else { 'WRONG' }), $what, $saw)
}

# Starts a tone. Its pid, and its window if it has one, are in $script:tone[$key].
function Start-Tone([string]$name, [string]$arguments = '', [string]$key = $name) {
    $out = Join-Path $Work "$key.out"
    $p = Start-Process "$tones\$name.exe" "--seconds 600 $arguments" -PassThru -WindowStyle Hidden -RedirectStandardOutput $out
    $want = 1 + [int]($arguments -match 'window')
    for ($i = 0; $i -lt 200 -and @(Get-Content $out).Count -lt $want; ++$i) { Start-Sleep -Milliseconds 20 }
    $info = @{}
    foreach ($line in Get-Content $out) { $k, $v = $line -split ' '; $info[$k] = $v }
    $script:tone[$key] = $info
}
function Stop-Tone([string]$key) { Stop-Process -Id $script:tone[$key].pid -Force; Start-Sleep -Milliseconds 100 }
function Set-Tone([string]$key, [string]$to) { & "$Bin\sessions.exe" --under $tones --set $script:tone[$key].pid $to | Out-Null }

# Who is muted, from Core Audio: key -> heard, MUTED or gone. Several sessions of one process must agree.
function Get-Mutes {
    $rows = & "$Bin\sessions.exe" | Where-Object { $_ -like "*$tones*" }
    $state = [ordered]@{}
    foreach ($key in $script:tone.Keys | Sort-Object) {
        $mine = @($rows | Where-Object { $_ -match "pid $($script:tone[$key].pid) " } | ForEach-Object { if ($_ -match 'MUTED') { 'MUTED' } else { 'heard' } } | Sort-Object -Unique)
        $state[$key] = if ($mine) { $mine -join '/' } else { 'gone' }
    }
    $state
}
# The same as one hashtable for each step: these are heard, and all the others that play are not.
function Only([string[]]$heard) {
    $want = @{}
    foreach ($key in $script:tone.Keys) { $want[$key] = if ($heard -contains $key) { 'heard' } else { 'MUTED' } }
    foreach ($key in $script:gone) { $want[$key] = 'gone' }
    $want
}
$script:gone = @()

# Waits for what is expected; it must also stay that way. Says what is there in any case.
function Expect([string]$step, [hashtable]$want, [switch]$Quickly) {
    Assert-Sound $heard
    $clock = [Diagnostics.Stopwatch]::StartNew()
    do {
        $now = Get-Mutes
        $bad = @($want.Keys | Where-Object { $now[$_] -ne $want[$_] })
        if ($bad) { Start-Sleep -Milliseconds 20 }
    } while ($bad -and $clock.ElapsedMilliseconds -lt 4000)
    if ($Quickly) { if ($bad) { Check $step $false (($now.Keys | ForEach-Object { "$_ $($now[$_])" }) -join ' | ') }; return }
    if (-not $bad) { Start-Sleep -Milliseconds 400; $now = Get-Mutes; $bad = @($want.Keys | Where-Object { $now[$_] -ne $want[$_] }) }
    $cells = ($now.Keys | ForEach-Object { "$_ $($now[$_])" }) -join ' | '
    if ($bad) { $cells += '   expected ' + (($bad | ForEach-Object { "$_ $($want[$_])" }) -join ', ') }
    Check $step (-not $bad) $cells
}

# What the file has to give back: who was heard before, and who was silent.
function Get-Owed {
    $solo = (Get-Content -LiteralPath "$Work\data\state.json" -Raw -Encoding utf8 | ConvertFrom-Json).solo
    $sound = @($solo.muted | Where-Object { $_ } | ForEach-Object { $_.name } | Sort-Object) -join ' '
    $silence = @($solo.unmuted | Where-Object { $_ } | ForEach-Object { $_.name } | Sort-Object) -join ' '
    "sound to [$sound], silence to [$silence]"
}
function Expect-Owed([string]$sound, [string]$silence = '', [switch]$Quickly) {
    $want = "sound to [$sound], silence to [$silence]"
    for ($i = 0; $i -lt 100 -and (Get-Owed) -ne $want; ++$i) { Start-Sleep -Milliseconds 20 }
    $owed = Get-Owed
    if ($Quickly -and $owed -eq $want) { return }
    Check '      state.json has to give back' ($owed -eq $want) $owed
}

function Read-Shared([string]$path) {
    $reader = New-Object IO.StreamReader ([IO.File]::Open($path, 'Open', 'Read', 'ReadWrite, Delete')), ([Text.Encoding]::UTF8)
    try { $reader.ReadToEnd() } finally { $reader.Close() }
}
# Every mute and unmute so far: when, whose, what.
function Get-Events {
    foreach ($line in (Read-Shared "$Work\mutes.out") -split "`r?`n") {
        if ($line -match '^([\d.]+) pid (\d+) (MUTED|heard)$') {
            [pscustomobject]@{ at = [double]::Parse($Matches[1], [Globalization.CultureInfo]::InvariantCulture); pid = $Matches[2]; muted = $Matches[3] -eq 'MUTED' }
        }
    }
}

# Not by its log: a line that SoundHUD writes while somebody reads the file is lost. Messages sent before it gets to its
# message loop wait there.
function Start-SoundHUD {
    Assert-Sound $heard
    $script:soundhud = Start-Guarded "$Bin\soundhud.exe" "--data `"$Work\data`" --sessions-under `"$tones`"" "$Work\data\soundhud.log"
    [void]$script:soundhud.WaitForInputIdle(10000)
    for ($i = 0; $i -lt 400 -and -not $script:soundhud.HasExited; ++$i) {
        $script:hostWindow = [Win]::FindWindowW('SoundHUD.Host', 'SoundHUD')
        if ($script:hostWindow -ne [IntPtr]::Zero) { Start-Sleep -Milliseconds 300; return }
        Start-Sleep -Milliseconds 25
    }
    throw 'SoundHUD did not start'
}
function Kill-SoundHUD { Stop-Process -Id $script:soundhud.Id -Force; $script:soundhud.WaitForExit() }
function Quit-SoundHUD { & "$Bin\soundhud.exe" --quit | Out-Null; [void]$script:soundhud.WaitForExit(6000) }
$message = 0x8000 + 10  # kMsgHook in src\app\main.cpp; the events are wheel::Event
function GameWindow { [IntPtr][Convert]::ToInt64($script:tone.game.window, 16) }
# The hotkey of A/B is the third, after those of the overlay and of the mute. Returns when it was pressed.
function Press-Ab {
    $at = [Win]::Now()
    [void][Win]::PostMessageW($script:hostWindow, $message, [IntPtr](5 + (2 -shl 16)), (GameWindow))
    $at
}
function Use-Sector([int]$place) {
    Assert-Sound $heard
    [void][Win]::PostMessageW($script:hostWindow, $message, [IntPtr]1, (GameWindow))
    Start-Sleep -Milliseconds 60
    [void][Win]::PostMessageW($script:hostWindow, $message, [IntPtr]2, [IntPtr]$place)
    [void][Win]::PostMessageW($script:hostWindow, $message, [IntPtr]3, [IntPtr]::Zero)
}
# What SoundHUD holds, and what it uses the processor for in ten seconds in which nothing happens; or in which the volume of
# an app changes twenty times, which is heard by whoever listens to what Windows says about apps, and by nobody else. Not
# by its handles: Core Audio keeps some seventy in every process that has asked it once.
function Cost([string]$what, [switch]$Busy) {
    Start-Sleep -Seconds 4  # the last notice goes away
    $p = $script:soundhud
    $clock = [Diagnostics.Stopwatch]::StartNew()
    $cycles = [Win]::Cycles($p.Handle)
    if ($Busy) { foreach ($i in 1..10) { Set-Tone game 0.9; Set-Tone game 1 } }
    Start-Sleep -Milliseconds ([Math]::Max(0, 10000 - $clock.ElapsedMilliseconds))
    $ms = ([Win]::Cycles($p.Handle) - $cycles) / $perMs
    $p.Refresh()
    Say ('note  {0,-40} {1:0.00} ms of CPU in 10 s | {2} threads | {3} handles | {4:0.0} MB' -f $what, $ms, $p.Threads.Count, $p.HandleCount, ($p.PrivateMemorySize64 / 1MB))
    [pscustomobject]@{ Ms = $ms; Handles = $p.HandleCount; Threads = $p.Threads.Count }
}
function Middle([double[]]$of) { ($of | Sort-Object)[[int][Math]::Floor($of.Count / 2)] }

# The wheel has Solo and A/B. Other sectors would switch the output device or the player of whoever uses the computer.
function Write-Settings([bool]$groups) {
    $in = { param($names) '[' + (($names | ForEach-Object { '{ "name": "' + $_ + '", "path": "' + ("$tones\$_.exe" -replace '\\', '\\') + '" }' }) -join ', ') + ']' }
    $ab = if ($groups) { ', "a": ' + (& $in @('music', 'player')) + ', "b": ' + (& $in @('chat', 'call', 'late')) } else { '' }
    [IO.File]::WriteAllText("$Work\data\settings.json", '{ "language": "' + $Language + '", "ab": { "hotkey": "win+shift+b"' + $ab +
        ' }, "wheel": { "sectors": ["none", "none", "solo", "ab", "none", "none", "none", "none"] } }')
}

try {
    New-Item -ItemType Directory -Force "$Work\data" | Out-Null
    $busy = @(Get-Process cl, link -ErrorAction SilentlyContinue).Count
    Say $(if ($busy) { "note  $busy compilers are running: the times below mean little" } else { 'note  nobody is compiling' })
    Start-Tone music '--streams 2 --db -66 --hz 400'
    Start-Tone player '--hz 450'
    Start-Tone chat '--hz 500'
    Start-Tone call '--hz 550'
    Start-Tone game '--window --hz 300'
    Start-Sleep -Milliseconds 500
    # Windows remembers a mute for the next program at the same path, so a check that was cut short would be felt here.
    foreach ($key in @($script:tone.Keys)) { Set-Tone $key unmute }
    Set-Tone chat mute
    $perMs = [Win]::CyclesPerMs()
    $watcher = Start-Process "$Bin\sessions.exe" "--under `"$tones`" --mutes 600" -PassThru -WindowStyle Hidden -RedirectStandardOutput "$Work\mutes.out"
    for ($i = 0; $i -lt 200 -and (Read-Shared "$Work\mutes.out") -notmatch 'ready'; ++$i) { Start-Sleep -Milliseconds 20 }

    Write-Settings $false
    Start-SoundHUD
    $without = Cost 'no groups'
    Quit-SoundHUD
    Write-Settings $true
    Start-SoundHUD
    # The first look may still see the end of the start.
    foreach ($i in 1..4) { $off = Cost 'two groups, A/B off'; if ($off.Ms -lt 0.05) { break } }
    $offBusy = Cost 'the same, while an app changes' -Busy
    Check 'A/B that is off costs nothing and listens to nothing' ($off.Ms -lt 0.05 -and $offBusy.Ms -lt 0.05 -and [Math]::Abs($off.Handles - $without.Handles) -le 2) ''

    $outside = @('music', 'player', 'call', 'game')  # everybody as it was: chat is muted by its user
    $a = @('music', 'player', 'game'); $b = @('chat', 'call', 'late', 'game')
    Expect 'chat was muted by its user' (Only $outside)
    Expect-Owed ''

    $at = Press-Ab; Expect 'the hotkey: B, and chat is heard' (Only $b)
    Say ('note  from the first press, which writes the file, to the last change   {0:0.0} ms' -f ((Get-Events | Where-Object { $_.at -gt $at } | Measure-Object at -Maximum).Maximum - $at))
    Expect-Owed 'call music music player' 'chat'
    # Others may start or stop playing in these 10 s, and each time wakes it for about a millisecond.
    foreach ($i in 1..4) { $on = Cost 'A/B on'; if ($on.Ms -lt 0.05) { break } }
    Check 'A/B that is on and has nothing to do uses no processor' ($on.Ms -lt 0.05) ''
    $onBusy = Cost 'the same, while an app changes' -Busy
    Check '      and hears of the app' ($onBusy.Ms -gt 0.5) ''

    # ---- many switches
    $groupOf = @{}
    foreach ($key in 'music', 'player') { $groupOf[$script:tone[$key].pid] = 0 }
    foreach ($key in 'chat', 'call') { $groupOf[$script:tone[$key].pid] = 1 }
    $presses = @()
    for ($n = 1; $n -le $Switches; ++$n) {
        $presses += Press-Ab
        Expect "switch $n" (Only $(if ($n % 2) { $a } else { $b })) -Quickly
        Start-Sleep -Milliseconds 30
    }
    # In the order in which they came. Not by the time of the next press: now and then Windows is late with telling, and
    # then tells of several switches at once. What is too much is the delay of the telling, and none of it is missing.
    $events = @(Get-Events | Where-Object { $_.at -ge $presses[0] -and $groupOf.ContainsKey($_.pid) })
    Check "$Switches switches, each read back, and nobody changed twice" ($events.Count -eq 5 * $Switches) "$($events.Count) changes"
    $now = @{ 0 = 0; 1 = 2 }  # how many sessions of each group are heard: A has three, two of them of music, and B has two
    $since = $presses[0]; $both = 0.0; $last = @(); $neither = @()
    for ($n = 0; $n -lt $presses.Count; ++$n) {
        $quiet = 0.0
        foreach ($e in $events[(5 * $n)..(5 * $n + 4)]) {
            if ($now[0] -and $now[1]) { $both += $e.at - $since }
            if (-not $now[0] -and -not $now[1]) { $quiet += $e.at - $since }
            $now[$groupOf[$e.pid]] += $(if ($e.muted) { -1 } else { 1 })
            $since = $e.at
        }
        $last += $since - $presses[$n]; $neither += $quiet
    }
    Say ('note  from the press to the last change     median {0:0.0} ms, worst {1:0.0} ms' -f (Middle $last), ($last | Measure-Object -Maximum).Maximum)
    Say ('note  nobody of either group heard          median {0:0.0} ms, worst {1:0.0} ms' -f (Middle $neither), ($neither | Measure-Object -Maximum).Maximum)
    Check 'never was somebody of both groups heard' ($both -eq 0) ('{0:0.00} ms' -f $both)
    for ($n = 0; $n -lt 7; ++$n) { [void](Press-Ab); Start-Sleep -Milliseconds 15 }
    $now = if (($Switches + 7) % 2) { $a } else { $b }
    Expect 'seven presses in a hurry' (Only $now)
    if ($now -contains 'chat') { [void](Press-Ab) }
    Expect 'A is heard' (Only $a)
    Expect-Owed 'call music music player' 'chat'

    # ---- apps that come and go
    Start-Tone late '--hz 600'
    Expect 'late, which is in B, starts' (Only $a)
    $mine = @(Get-Events | Where-Object { $_.pid -eq $script:tone.late.pid })
    $audible = if ($mine[0].muted) { 0.0 } elseif ($mine.Count -gt 1) { $mine[1].at - $mine[0].at } else { -1 }
    Check '      for how long it was heard' ($audible -ge 0 -and $audible -lt 100) ('{0:0.0} ms' -f $audible)
    Stop-Tone call; $script:gone = @('call')
    Expect 'call exits' (Only $a)
    Start-Tone call '--hz 550'; $script:gone = @()
    Expect 'and starts again' (Only $a)
    [void](Press-Ab); Expect 'the hotkey: B' (Only $b)
    Set-Tone music unmute
    Expect 'music is unmuted by hand: it is heard beside B' (Only ($b + 'music'))
    [void](Press-Ab); Expect 'the hotkey: A' (Only $a)
    Use-Sector 3; Expect 'the sector: B, and music is silent again' (Only $b)

    # ---- Solo
    Use-Sector 2; Expect 'Solo for game, which is in no group' (Only @('game'))
    [void](Press-Ab); Expect 'the hotkey: Solo goes over to A' (Only @('music', 'player'))
    Use-Sector 2; Expect 'Solo ends, A/B does not' (Only $a)
    Use-Sector 2; Expect 'Solo for game' (Only @('game'))

    # ---- killed
    Kill-SoundHUD
    Expect 'SoundHUD is killed' (Only @('game'))
    Start-SoundHUD; Expect 'and starts again: everybody as before' (Only ($outside + 'late'))
    Expect-Owed ''
    [void](Press-Ab); Expect 'the hotkey: B' (Only $b)
    Kill-SoundHUD
    Stop-Tone chat; Start-Tone chat '--hz 500'
    Expect 'SoundHUD is killed, chat exits and starts again' (Only $b)
    Start-SoundHUD; Expect 'SoundHUD starts again: chat is silent, as its user wanted it' (Only ($outside + 'late'))
    Expect-Owed ''

    # At any moment of the first switch, which takes some 30 ms: it lists the apps, writes the file and mutes.
    $caught = 0
    for ($n = 0; $n -lt $Kills; ++$n) {
        [void](Press-Ab)
        $clock = [Diagnostics.Stopwatch]::StartNew(); while ($clock.Elapsed.TotalMilliseconds -lt 3 * $n) { }
        Kill-SoundHUD
        $caught += [int]((Get-Owed) -ne 'sound to [], silence to []')
        Start-SoundHUD; Expect "killed $(3 * $n) ms after the press, and started again" (Only ($outside + 'late')) -Quickly
        Expect-Owed '' -Quickly
    }
    Expect "killed $Kills times during the first switch, and everybody is as before" (Only ($outside + 'late'))
    Check '      something had been written down, and nothing yet' ($caught -gt 0 -and $caught -lt $Kills) "$caught of $Kills times"

    # ---- the last app of a group exits
    [void](Press-Ab); Expect 'the hotkey: B' (Only $b)
    foreach ($key in 'chat', 'call', 'late') { Stop-Tone $key }
    $script:gone = @('chat', 'call', 'late')
    Expect 'everybody in B exits: A/B is over, A is heard' (Only $outside)
    Expect-Owed '' 'chat'  # it was silent before, and shall be when it comes back
    [void](Press-Ab); Expect 'the hotkey: A' (Only $outside)
    [void](Press-Ab); Expect 'the hotkey, with nobody in B: nothing changes' (Only $outside)
    Check '      and SoundHUD says why' ((Read-Shared "$Work\data\soundhud.log") -match 'A/B stays as it is, nobody in B uses audio') ''
    Start-Tone chat '--hz 500'; Start-Tone call '--hz 550'; Start-Tone late '--hz 600'; $script:gone = @()
    Expect 'they start again, and A is on' (Only $a)

    # ---- an orderly exit
    Quit-SoundHUD
    Expect 'SoundHUD exits: everybody as before' (Only ($outside + 'late'))
    Expect-Owed ''
    # Once more with nobody who had been muted: then nothing is left to be done when A/B ends.
    Set-Tone chat unmute
    Start-SoundHUD
    [void](Press-Ab); Expect 'the hotkey: B' (Only $b)
    foreach ($key in 'chat', 'call', 'late') { Stop-Tone $key }
    $script:gone = @('chat', 'call', 'late')
    Expect 'and everybody in B exits' (Only $outside)
    Expect-Owed ''
    $again = Cost 'A/B off again, while an app changes' -Busy
    Check 'nothing of it listens any more' ($again.Ms -lt 0.05) ''
    Quit-SoundHUD
} catch {
    $script:wrong++
    Say "WRONG $_ at line $($_.InvocationInfo.ScriptLineNumber)"
}
foreach ($key in @($script:tone.Keys)) { Set-Tone $key unmute }
if ($watcher -and -not $watcher.HasExited) { Stop-Process -Id $watcher.Id -Force }
Say "$script:wrong wrong"
