# The rules that change what is the user's, on real devices: the volume limit, the notice of the volume keys, the pause when
# headphones are unplugged and the sounds of notifications. For a virtual machine with two outputs or more (see desk.ps1),
# and with admin.ps1 running there. What is loud, muted and playing is read without any of SoundHUD's code. The rules for the
# volumes of apps are checked by tools\check-rules.ps1, on any computer; what the Settings app makes of the sounds of
# notifications, by check-settings.ps1.
#
#   check-rules.ps1 -Bin <programs> -Out <folder>                 about four minutes; results in <folder>\result.txt
#   check-rules.ps1 -Bin <programs> -Out <folder> -Step limit     one part of it: limit, keys, unplug or sounds
#   check-rules.ps1 -Bin <programs> -Out <folder> -Step flyout    a click on the overlay while a flyout of Windows is open
#   check-rules.ps1 -Bin <programs> -Out <folder> -Step sleep     a player plays on headphones; then let the machine sleep
#   check-rules.ps1 -Bin <programs> -Out <folder> -Step woken     and wake it: it must still play
#
# SoundHUD runs as a user starts it, without arguments. The sound of notifications is a quiet one of this script's while they
# are checked: the machine is heard in the room of its host.
# ASCII only: Windows PowerShell reads a file without a byte order mark in the code page of the machine.
param(
    [Parameter(Mandatory)][string]$Bin,
    [Parameter(Mandatory)][string]$Out,
    [ValidateSet('all', 'limit', 'keys', 'unplug', 'sounds', 'flyout', 'sleep', 'woken')][string]$Step = 'all'
)
. "$PSScriptRoot\desk.ps1" -Bin $Bin -Out $Out
. "$PSScriptRoot\notifications.ps1"
. "$PSScriptRoot\settings.ps1"
$VK.Up = 0xAF; $VK.Down = 0xAE; $VK.Mute = 0xAD
Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class Hang {
    [DllImport("user32")] static extern uint GetWindowThreadProcessId(IntPtr h, out int pid);
    [DllImport("kernel32")] static extern IntPtr OpenThread(int access, bool inherit, uint id);
    [DllImport("kernel32")] static extern int SuspendThread(IntPtr thread);
    [DllImport("kernel32")] static extern int ResumeThread(IntPtr thread);
    [DllImport("kernel32")] static extern bool CloseHandle(IntPtr h);
    // The thread of this window stands still, or goes on.
    public static bool Set(IntPtr window, bool still) {
        int pid;
        IntPtr thread = OpenThread(2, false, GetWindowThreadProcessId(window, out pid));
        if (thread == IntPtr.Zero) return false;
        bool done = (still ? SuspendThread(thread) : ResumeThread(thread)) >= 0;
        CloseHandle(thread);
        return done;
    }
}
'@

function Start-Ruled { Start-SoundHUD }
# The rules that are on, as settings.json has them, and the panel where it can be seen.
function Set-Up([hashtable]$rules) {
    $null = Stop-SoundHUD
    Set-Panels @('rules') @{ rules = 100, 60, 380, 500 }
    [IO.File]::WriteAllText("$SoundHUDData\settings.json", (@{ language = 'en'; rules = $rules } | ConvertTo-Json -Depth 5))
    $script:logRead = 0
    Remove-Item "$SoundHUDData\soundhud.log" -ErrorAction SilentlyContinue
}
$screen = @(80, 40, 460, 540)  # the panel
$bottom = @(560, 860, 800, 200)  # where the notice is
function Level([string]$id = $here) { [int][Math]::Round([Sound]::Volume($id) * 100) }
function Wait-Level([int]$wanted, [string]$what, [int]$ms = 2000) { $null = Wait-For { (Level) -eq $wanted } $ms; Check $what ((Level) -eq $wanted) "$(Level)%" }
function Start-Player([string]$name, [int]$seconds, [string]$more = '') {
    Remove-Item "$Out\$name.log" -ErrorAction SilentlyContinue
    Copy-Item "$Bin\player.exe" "$Out\SoundHUD.Test.$name.exe" -Force
    $p = Start-Process "$Out\SoundHUD.Test.$name.exe" "--id SoundHUD.Test.$name.exe --seconds $seconds --log `"$Out\$name.log`" $more" -PassThru -WindowStyle Hidden
    $null = Wait-For { (Read-Shared "$Out\$name.log") -match 'ready' } 8000
    $p
}
function Commands([string]$name) { @((Read-Shared "$Out\$name.log") -split "`r?`n" | Where-Object { $_ -match '^command' }) -join ', ' }

function Test-Limit {
    Say '-- volume limit'
    Set-Up @{ volumeLimits = @{ $here = 50 } }
    [Sound]::SetDefault($here); [Sound]::SetVolume($here, 0.8); [Sound]::SetVolume($there, 0.8); [Sound]::SetMuted($here, $false)
    Start-Ruled
    Wait-Level 50 'the device was at 80 percent when SoundHUD started, and is at the limit'
    $took = foreach ($i in 1..10) {
        [Sound]::SetVolume($here, 0.9)
        $clock = [Diagnostics.Stopwatch]::StartNew()
        while ([Sound]::Volume($here) -gt 0.505 -and $clock.ElapsedMilliseconds -lt 1000) { }
        $clock.Elapsed.TotalMilliseconds
        Start-Sleep -Milliseconds 700
    }
    $most = ($took | Measure-Object -Maximum).Maximum
    Check 'turned up ten times, it is back within 50 ms each time' ($most -lt 50) (($took | ForEach-Object { $_.ToString('0.0') }) -join ' ')
    [Sound]::SetVolume($here, 0.3); Start-Sleep -Milliseconds 500
    Check 'below the limit nobody touches it' ((Level) -eq 30) "$(Level)%"
    Check 'a device without a limit is left alone' ((Level $there) -eq 80) "$(Level $there)%"
    $null = Show-Overlay
    Look 'rules-limit' 'the panel: a limit of 50 percent beside an icon of the device' $screen
    $null = Hide-Overlay

    # Before somebody insists: after that the limit waits for up to ten seconds of calm.
    foreach ($i in 1..4) {
        Note "restart-audio: $(Ask-Admin 'restart-audio')"
        Start-Sleep -Seconds 3
        [Sound]::SetVolume($here, 0.9)
        Wait-Level 50 'the audio service has been restarted: the limit still holds' 2000
    }
    Note "off: $(Ask-Admin "off $here")"; Start-Sleep -Seconds 1
    Note "on: $(Ask-Admin "on $here")"; Start-Sleep -Seconds 2
    [Sound]::SetVolume($here, 0.9)
    Wait-Level 50 'the device was away and is back: the limit still holds' 2000

    # Somebody who insists: a hundred times a second, for eight seconds.
    $null = Get-NewLog
    $soundhud.Refresh(); $cpu = $soundhud.TotalProcessorTime.TotalMilliseconds
    $clock = [Diagnostics.Stopwatch]::StartNew(); $turns = 0; $was = $false; $said = ''; $asked = 0
    while ($clock.ElapsedMilliseconds -lt 8000) {
        [Sound]::SetVolume($here, 0.9)
        Start-Sleep -Milliseconds 10
        $down = [Sound]::Volume($here) -lt 0.6
        if ($down -ne $was) { $turns++; $was = $down }
        if ($said -notmatch 'Keeps being' -and $clock.ElapsedMilliseconds -gt $asked) {
            $said += Get-NewLog; $asked = $clock.ElapsedMilliseconds + 200
            if ($said -match 'Keeps being') { Look-WhenSaid 'rules-insists' 'Keeps being turned up' 'a notice: Volume limit, Keeps being turned up' $bottom }
        }
    }
    $soundhud.Refresh(); $cpu = $soundhud.TotalProcessorTime.TotalMilliseconds - $cpu
    Check 'against somebody who insists it costs next to nothing' ($cpu -lt 400) "$($cpu.ToString('0')) ms of CPU in 8 s; the volume went up or down $turns times"
    Check 'and it says so' ($said -match 'keeps turning') ''
    Wait-Level 50 'when they stop, the limit holds again' 12000

    Check 'SoundHUD ends' (Stop-SoundHUD)
    Check 'and the volume stays at the limit' ((Level) -eq 50) "$(Level)%"
    [Sound]::SetVolume($here, 0.9); Start-Sleep -Milliseconds 500
    Check 'without SoundHUD there is no limit' ((Level) -eq 90) "$(Level)%"
}

function Test-Keys {
    Say '-- the volume keys'
    Set-Up @{ volumeKeys = $true; volumeLimits = @{ $here = 60 } }
    [Sound]::SetDefault($here); [Sound]::SetVolume($here, 0.4); [Sound]::SetMuted($here, $false)
    Start-Ruled
    [Desk]::Tap($VK.Up)
    Wait-Level 42 'up: two percent'
    Look 'keys-up' 'the notice with the device, a bar, the mark of the limit and 42%; nothing of Windows on the whole screen'
    [Desk]::Down($VK.Shift); [Desk]::Tap($VK.Down); [Desk]::Up($VK.Shift)
    Wait-Level 41 'down with Shift: one percent'
    $clock = [Diagnostics.Stopwatch]::StartNew()
    foreach ($i in 1..40) { [Desk]::Down($VK.Up); Start-Sleep -Milliseconds 33 }
    Look 'keys-held' 'the bar reaches the mark, 60%' $bottom
    [Desk]::Up($VK.Up)
    Check 'held, it stops at the limit and stays there' ((Level) -eq 60) "$(Level)%"
    [Desk]::Tap($VK.Mute); Start-Sleep -Milliseconds 300
    Check 'mute' ([Sound]::Muted($here)) ''
    Look 'keys-muted' 'the bar is grey, the icon a red crossed-out speaker' $bottom
    [Desk]::Tap($VK.Down); Start-Sleep -Milliseconds 200
    Check 'down leaves it muted' ([Sound]::Muted($here) -and (Level) -eq 58) "$(Level)%"
    [Desk]::Tap($VK.Up); Start-Sleep -Milliseconds 200
    Check 'up unmutes it' (-not [Sound]::Muted($here) -and (Level) -eq 60) "$(Level)%"

    # SoundHUD hangs: its window stands still, its keyboard hook does not.
    [Sound]::SetVolume($here, 0.4); Start-Sleep -Milliseconds 300
    $null = [Hang]::Set($hostWindow, $true)
    [Desk]::Tap($VK.Up); Start-Sleep -Milliseconds 900
    foreach ($i in 1..3) { [Desk]::Tap($VK.Up); Start-Sleep -Milliseconds 100 }
    Start-Sleep -Milliseconds 300
    $hung = Level
    Look 'keys-hung' 'what Windows itself shows for the volume keys'
    $null = [Hang]::Set($hostWindow, $false)
    Check 'while it hangs, the keys are those of Windows after the first one' ($hung -ge 44) "$hung%"
    Start-Sleep -Seconds 2
    [Sound]::SetVolume($here, 0.4); Start-Sleep -Milliseconds 300
    [Desk]::Tap($VK.Up)
    Wait-Level 42 'it goes on, and has them again'
    Look 'keys-again' 'the notice of SoundHUD' $bottom

    [Desk]::Down($VK.Up); Start-Sleep -Milliseconds 100
    Stop-Process -Id $soundhud.Id -Force
    Start-Sleep -Milliseconds 500
    [Desk]::Up($VK.Up)
    [Sound]::SetVolume($here, 0.4); Start-Sleep -Milliseconds 300
    foreach ($i in 1..3) { [Desk]::Tap($VK.Up); Start-Sleep -Milliseconds 100 }
    Start-Sleep -Milliseconds 300
    Check 'killed while a key was held: the keys are those of Windows' ((Level) -eq 46) "$(Level)%"
    Check 'no key is held' (-not (Get-KeysDown)) (Get-KeysDown)

    Start-Ruled
    $null = Show-Overlay
    Click-At 446 156  # the second line
    # Once, on Windows 10, this click did nothing, with the pointer on the switch; why is not known. If it happens again, what
    # is said here tells whose click it was, and SoundHUD's log is kept, which the next part deletes.
    $off = Wait-For { (Read-Shared "$SoundHUDData\settings.json") -notmatch 'volumeKeys' } 3000
    $under = [Desk]::At(446, 156)
    Check 'a click on the switch turns it off' $off "in front: $(Get-Front); under the pointer: $([Desk]::ClassOf($under)) of $([Desk]::PidOf($under)), SoundHUD is $($soundhud.Id)"
    if (-not $off) { [IO.File]::WriteAllText("$Out\log-click.txt", (Read-Shared "$SoundHUDData\soundhud.log")) }
    Look 'rules-keys-off' 'the panel: Volume key notice is off' $screen
    $null = Hide-Overlay
    [Sound]::SetVolume($here, 0.4)
    foreach ($i in 1..3) { [Desk]::Tap($VK.Up); Start-Sleep -Milliseconds 100 }
    Start-Sleep -Milliseconds 300
    Look 'keys-off' 'what Windows itself shows for the volume keys'
    Check 'switched off: the keys are those of Windows' ((Level) -eq 46 -and (Read-Shared "$SoundHUDData\settings.json") -notmatch 'volumeKeys') "$(Level)%"
    Check 'SoundHUD ends' (Stop-SoundHUD)
}

# One click on a switch of the overlay while the list of networks is open. That is in front then and stays so when the
# overlay comes, closes itself at the click, and Explorer goes in front. A click has been lost there. What is written down of each
# press tells where: whether it reached the overlay ("captured"), and whether the overlay still had the mouse when the button
# was let go of. One press without a flyout is there to compare with, and one is held for longer.
function Test-Flyout {
    Say '-- a click while a flyout of Windows is open'
    Set-Up @{ volumeKeys = $true }
    Start-Ruled
    $kept = { (Read-Shared "$SoundHUDData\settings.json") -match 'volumeKeys' }
    $round = 0
    foreach ($one in @($false, 50), @($true, 50), @($true, 50), @($true, 250), @($false, 250)) {
        $flyout, $held = $one
        $round++
        $what = "$(if ($flyout) { 'the list of networks is open' } else { 'nothing is open' }), the button is held for $held ms"
        if ($flyout) {
            $was = Get-Front
            Start-Process 'ms-availablenetworks:'
            $open = Wait-For { (Get-Front) -ne $was } 8000
            Start-Sleep -Milliseconds 1200
            Check "$round. a flyout is open" $open (Get-Front)
        }
        $null = Show-Overlay
        $front = Get-Front
        [Desk]::MoveTo(446, 156); Start-Sleep -Milliseconds 120
        $on = & $kept
        $way = [Desk]::Press((Get-Overlay), $held, 400)
        $done = Wait-For { (& $kept) -ne $on } 2500
        Check "$round. $what`: the click counts" $done "in front before: $front; after: $(Get-Front)"
        foreach ($line in $way) { Note "   $line" }
        if (-not $done) { Look "rules-flyout-$round" 'the second switch: is it lit, and is it as it was?' $screen }
        $null = Hide-Overlay
        if ($flyout) { [Desk]::Tap($VK.Esc) }
        Start-Sleep -Milliseconds 600
    }
    Check 'SoundHUD ends' (Stop-SoundHUD)
}

# Says that the first device is headphones. Few virtual machines have any.
function Use-Headphones {
    Note "form: $(Ask-Admin "form $here 3")"
    if ([Sound]::Form($here) -eq 3) { return $true }
    Note 'this device cannot be made headphones; rules.exe --unplug and tools\check-rules.ps1 have the rule with made-up ones'
    $false
}
function Test-Unplug {
    Say '-- pause when headphones are unplugged'
    $was = [Sound]::Form($here)
    if (-not (Use-Headphones)) { return }
    Set-Up @{ pauseOnUnplug = $true }
    [Sound]::SetDefault($here)
    Start-Ruled
    $player = Start-Player 'Unplug' 200
    [Sound]::SetDefault($there); Start-Sleep -Seconds 2
    Check 'another device is chosen: it plays on' ((Commands Unplug) -eq '') (Commands Unplug)
    [Sound]::SetDefault($here); Start-Sleep -Seconds 1
    Note "restart-audio: $(Ask-Admin 'restart-audio')"
    Start-Sleep -Seconds 5
    Check 'the audio service is restarted: it plays on' ((Commands Unplug) -eq '') (Commands Unplug)
    Note "off: $(Ask-Admin "off $here")"
    $null = Wait-For { (Commands Unplug) -eq 'command pause' } 5000
    Start-Sleep -Milliseconds 300
    Look 'unplugged' 'a notice with the name of the headphones: Playback paused' $bottom
    Check 'the headphones are gone: it is paused, once' ((Commands Unplug) -eq 'command pause') (Commands Unplug)
    Note "on: $(Ask-Admin "on $here")"; Start-Sleep -Seconds 3
    Check 'they are back: nothing starts' ((Commands Unplug) -eq 'command pause') (Commands Unplug)
    Stop-Process -Id $player.Id -Force
    Check 'SoundHUD ends' (Stop-SoundHUD)
    Note "form: $(Ask-Admin "form $here $was")"
}

function Test-Sounds {
    Say '-- sounds of notifications'
    Set-Up @{}
    if (-not (Test-Kept)) { Check 'Windows can keep what is set for a sender' $false 'not in this session: sign in again, then -Step sounds'; return }
    Allow-Notifications
    Use-QuietSound
    [Sound]::SetVolume([Sound]::Defaults()[0], 1); [Sound]::SetMuted([Sound]::Defaults()[0], $false)
    $null = Hear-Notification 'The first one'  # from now on Windows knows the sender
    $loud = Hear-Notification 'With a sound'
    Check 'a notification makes a sound' ($loud -gt 0.001) "peak $($loud.ToString('0.0000')); if there is none, see whether notifications or their sounds are off altogether"
    Start-Ruled
    $null = Show-Overlay
    Click-At 290 316  # the last line
    Start-Sleep -Milliseconds 1200
    Look 'sounds-list' 'the panel: the apps that send notifications, with pictures; Windows PowerShell among them' $screen
    $null = Hide-Overlay
    $list = @(& "$Bin\rules.exe" --sounds)
    foreach ($line in $list) { Note $line }
    $name = ($list | Where-Object { $_ -match '^(on|off)\s+(.*PowerShell.*)$' } | Select-Object -First 1) -replace '^(on|off)\s+', ''
    Check 'PowerShell is in the list' ([bool]$name) $name
    Note (& "$Bin\rules.exe" --sound $name off | Select-Object -First 1)
    $quiet = Hear-Notification 'Without a sound'
    Check 'switched off, the next one is silent' ($loud -gt 0.001 -and $quiet -lt 0.0005 -and (Get-SoundFile) -eq "''") "peak $($quiet.ToString('0.0000')), SoundFile $(Get-SoundFile)"
    Start-Process 'ms-settings:notifications'
    Start-Sleep -Seconds 5
    Look 'sounds-settings' 'Settings: open Windows PowerShell in the list. "Play a sound when a notification arrives" has to be off'
    Get-Process SystemSettings -ErrorAction SilentlyContinue | Stop-Process -Force  # or it stays in front and gets the keys of what comes next
    Note (& "$Bin\rules.exe" --sound $name on | Select-Object -First 1)
    $loud = Hear-Notification 'With a sound again'
    Check 'switched on, the next one makes a sound' ($loud -gt 0.001 -and (Get-SoundFile) -eq 'none') "peak $($loud.ToString('0.0000')), SoundFile $(Get-SoundFile)"
    Use-NoSound
    Check 'SoundHUD ends' (Stop-SoundHUD)
}
try {
    $devices = @(& "$Bin\probe.exe" outputs | Select-Object -Skip 1 | ForEach-Object { ($_ -split ' \| ')[-1].Trim() })
    foreach ($o in [Sound]::Outputs()) { Note "output $o" }
    if ($devices.Count -lt 2) { throw "$($devices.Count) outputs, and two are needed" }
    $here = $devices[0]; $there = $devices[1]
    Note "$([Environment]::OSVersion.Version), $env:USERNAME, step $Step"
    switch ($Step) {
        'all' { Test-Limit; Test-Keys; Test-Unplug; Test-Sounds }
        'limit' { Test-Limit }
        'keys' { Test-Keys }
        'unplug' { Test-Unplug }
        'sounds' { Test-Sounds }
        'flyout' { Test-Flyout }
        'sleep' {
            if (Use-Headphones) {
                Set-Up @{ pauseOnUnplug = $true; volumeLimits = @{ $here = 50 } }
                [Sound]::SetDefault($here)
                Start-Ruled
                $null = Start-Player 'Sleep' 3600
                Check 'a player plays on headphones' ((Commands Sleep) -eq '') ''
            }
        }
        'woken' {
            Start-Sleep -Seconds 15
            Check 'SoundHUD is still there' (Find-SoundHUD)
            Check 'the player was not told to pause' ((Commands Sleep) -eq '') (Commands Sleep)
            [Sound]::SetVolume($here, 0.9)
            Wait-Level 50 'the limit holds' 5000
            Check 'SoundHUD ends' (Stop-SoundHUD)
        }
    }
    $log = Read-Shared "$SoundHUDData\soundhud.log"
    Check 'nothing in the log is a failure' ($log -notmatch 'could not|refused|0x8') (($log -split "`n" | Where-Object { $_ -match 'could not|refused|0x8' }) -join ' / ')
} catch {
    Check "the script came to its end: $_ at line $($_.InvocationInfo.ScriptLineNumber)" $false ''
} finally {
    if ($Step -ne 'sleep') { Get-Process | Where-Object { $_.Path -like "$Out\SoundHUD.Test.*" } | Stop-Process -Force -ErrorAction SilentlyContinue }
    if ($hostWindow) { $null = [Hang]::Set($hostWindow, $false) }
    [IO.File]::WriteAllText("$Out\log.txt", (Read-Shared "$SoundHUDData\soundhud.log"))
    Say "$script:wrong wrong"
}
