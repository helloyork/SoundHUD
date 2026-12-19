# Timed mute and the sleep timer, with real devices: what is muted and how loud it is at each moment, and that all of
# it is given back at every end there is. For a virtual machine with two outputs or more (see desk.ps1), and with admin.ps1
# running there. Mute and volume are read from Core Audio by desk.cs, which has none of SoundHUD's code.
#
#   check-timers.ps1 -Bin <programs> -Out <folder>                    six minutes; results in <folder>\result.txt
#   check-timers.ps1 -Bin <programs> -Out <folder> -Step sleep        starts both timers; then let the machine sleep for
#                                                                     three minutes or more, and wake it
#   check-timers.ps1 -Bin <programs> -Out <folder> -Step woken        both must be over, with nothing left muted
#   check-timers.ps1 -Bin <programs> -Out <folder> -Step signoff      mutes, takes the volume down, and signs out; with
#                                                                     -Restart it restarts the machine
#   check-timers.ps1 -Bin <programs> -Out <folder> -Step signed-on    in the next session: Windows gave it all back
#
# SoundHUD runs with --short-minutes, so a minute of a timer takes a second; the volume falls for half a minute as ever. And
# with --change-sound, or it would refuse to touch a device (src\core\reach.h).
# ASCII only: Windows PowerShell reads a file without a byte order mark in the code page of the machine.
param(
    [Parameter(Mandatory)][string]$Bin,
    [Parameter(Mandatory)][string]$Out,
    [ValidateSet('all', 'sleep', 'woken', 'signoff', 'signed-on')][string]$Step = 'all',
    [switch]$Restart
)
. "$PSScriptRoot\desk.ps1" -Bin $Bin -Out $Out
$mute = 0; $sleep = 1  # the sectors: at the top, and to the right of it

function Start-Timed { Start-SoundHUD '--change-sound --short-minutes' }
# Minutes as they are last chosen, and the panel and the countdown where they can be seen.
function Set-Up([int]$muteMinutes, [int]$sleepMinutes) {
    $null = New-Item -ItemType Directory -Force $SoundHUDData
    [IO.File]::WriteAllText("$SoundHUDData\settings.json", '{ "wheel": { "sectors": ["mute.timed", "sleep.timer", "output", "overlay"] } }')
    [IO.File]::WriteAllText("$SoundHUDData\state.json", ('{ "overlay": { "open": ["timers"], "places": [ { "width": 1920, "height": 1080, "dpi": 96, "panels": [ { "id": "timers", "x": 100, "y": 60, "w": 360, "h": 268, "collapsed": false } ] } ] },' +
        " `"timers`": { `"mute`": { `"minutes`": $muteMinutes }, `"sleep`": { `"minutes`": $sleepMinutes } }," +
        ' "widgets": { "hidden": false, "all": [ { "id": 1, "type": "countdown", "settings": {} } ], "arrangements": [ { "monitors": [ { "x": 0, "y": 0, "width": 1920, "height": 1080, "dpi": 96 } ],' +
        ' "places": [ { "id": 1, "monitor": 0, "x": 1300, "y": 80, "w": 432, "h": 144 } ] } ] } }'))
    $script:logRead = 0
    Remove-Item "$SoundHUDData\soundhud.log" -ErrorAction SilentlyContinue
}
# "0.60" or "0.60 MUTED".
function Get-Level([string]$id) { ('{0:0.00}' -f [Sound]::Volume($id)) + $(if ([Sound]::Muted($id)) { ' MUTED' }) }
function Get-Levels { "$(Get-Level $here); $(Get-Level $there)" }
function Wait-Levels([string]$wanted, [string]$what, [int]$ms = 3000) { $null = Wait-For { (Get-Levels) -eq $wanted } $ms; $now = Get-Levels; Check $what ($now -eq $wanted) $now }
function Get-Owed { Start-Sleep -Milliseconds 700; $t = (Read-Shared "$SoundHUDData\state.json" | ConvertFrom-Json).timers; if ($t.owed) { ConvertTo-Json @($t.owed) -Compress -Depth 5 } else { '' } }
function Check-Nothing { $owed = Get-Owed; Check 'state.json owes no device anything' (-not $owed) $owed }
function Reset-Levels {
    [Sound]::SetDefault($here)
    foreach ($p in @($here, 0.6), @($there, 0.5)) { [Sound]::SetVolume($p[0], $p[1]); [Sound]::SetMuted($p[0], $false) }
    Start-Sleep -Milliseconds 400
}
$quiet = '0.60; 0.50'
$screen = @(60, 40, 1800, 400)  # the panel and the countdown

function Test-Mute {
    Say '-- mute for a while'
    Set-Up 15 5; Reset-Levels
    Start-Timed
    Use-Sector $mute
    Wait-Levels '0.60 MUTED; 0.50' 'the default device is muted'
    $owed = Get-Owed
    Check 'and state.json knows that it has to be heard again' ($owed -match [regex]::Escape((ConvertTo-Json $here).Trim('"')) -and $owed -match '"muted":true') $owed
    Look 'timers-mute' 'the countdown, over what is on the desktop' $screen
    Hold-Wheel; Steer $mute; Look 'timers-wheel' 'Timed mute is lit and says how long is left'; [Desk]::Tap($VK.Esc); Release-Wheel
    Wait-Levels $quiet 'after a quarter of a minute it can be heard again' 17000
    Look 'timers-unmuted' 'a notice says that it is unmuted'
    Check-Nothing

    Use-Sector $mute
    Wait-Levels '0.60 MUTED; 0.50' 'muted once more'
    [Sound]::SetDefault($there)
    Wait-Levels '0.60; 0.50 MUTED' 'another device becomes the default: that one is muted, and the first can be heard'
    Wait-Levels $quiet 'and can be heard when the time is up' 17000

    [Sound]::SetDefault($here)
    Use-Sector $mute
    Wait-Levels '0.60 MUTED; 0.50' 'muted'
    [Sound]::SetMuted($here, $false)
    Start-Sleep -Milliseconds 1500
    Check 'unmuted by somebody else it stays so, and the timer is over' ((Get-Levels) -eq $quiet -and (Get-NewLog) -match 'somebody has unmuted the device') (Get-Levels)
    Check-Nothing

    [Sound]::SetMuted($here, $true)
    Use-Sector $mute
    Start-Sleep -Milliseconds 400
    Look 'timers-already' 'a notice says that the device is muted already'
    Start-Sleep -Seconds 17
    Check 'a device that was muted before is left alone' ((Get-Levels) -eq '0.60 MUTED; 0.50') (Get-Levels)
    Check-Nothing
    [Sound]::SetMuted($here, $false)

    Use-Sector $mute
    Wait-Levels '0.60 MUTED; 0.50' 'muted'
    Use-Sector $mute
    Wait-Levels $quiet 'the sector takes it back'
    Use-Sector $mute
    Wait-Levels '0.60 MUTED; 0.50' 'muted'
    Check 'SoundHUD ends' (Stop-SoundHUD)
    Wait-Levels $quiet 'and leaves nothing muted'
    Check-Nothing

    Start-Timed
    Use-Sector $mute
    Wait-Levels '0.60 MUTED; 0.50' 'muted'
    Stop-Process -Id $soundhud.Id -Force
    Start-Sleep -Milliseconds 800
    Check 'SoundHUD is killed: the device is muted still, and state.json knows' ((Get-Levels) -eq '0.60 MUTED; 0.50' -and (Get-Owed)) (Get-Levels)
    Start-Timed
    Wait-Levels $quiet 'the next start unmutes it'
    Check-Nothing

    Use-Sector $mute
    Wait-Levels '0.60 MUTED; 0.50' 'muted'
    Note "off: $(Ask-Admin "off $here")"
    $null = Wait-For { [Sound]::Muted($there) } 5000
    Check 'the device goes away: the next one is muted' ([Sound]::Muted($there)) (Get-Level $there)
    $null = Wait-For { -not [Sound]::Muted($there) } 17000
    Check 'until the time is up' (-not [Sound]::Muted($there)) (Get-Level $there)
    Note "on: $(Ask-Admin "on $here")"
    Wait-Levels $quiet 'back again, the first can be heard as well' 6000
    Check-Nothing

    Use-Sector $mute
    Wait-Levels '0.60 MUTED; 0.50' 'muted'
    Note "restart-audio: $(Ask-Admin 'restart-audio')"
    Start-Sleep -Milliseconds 1500
    Wait-Levels '0.60 MUTED; 0.50' 'the audio service has been restarted: it is muted as before'
    Wait-Levels $quiet 'and can be heard when the time is up' 17000
    Check-Nothing
    Check 'SoundHUD ends' (Stop-SoundHUD)
}

# Up to the moment in which the volume falls: five seconds, and then some.
function Start-Fade { Use-Sector $sleep; if (-not (Wait-For { [Sound]::Volume($here) -lt 0.5 } 15000)) { throw 'the volume does not fall' } }
function Test-Sleep {
    Say '-- the sleep timer'
    Set-Up 15 5; Reset-Levels
    Start-Timed
    $player = Start-Process "$Bin\player.exe" "--id SoundHUD.Test.Sleep --seconds 240 --log `"$Out\player.log`"" -PassThru -WindowStyle Hidden
    $null = Wait-For { (Read-Shared "$Out\player.log") -match 'ready' } 8000
    Use-Sector $sleep
    $seen = @(); $clock = [Diagnostics.Stopwatch]::StartNew()
    while ($clock.Elapsed.TotalSeconds -lt 34) { $seen += [Math]::Round([Sound]::Volume($here), 3); Start-Sleep -Milliseconds 1000 }
    $falls = $true; for ($i = 1; $i -lt $seen.Count; $i++) { if ($seen[$i] -gt $seen[$i - 1] + 0.001) { $falls = $false } }
    Check 'the volume only falls, and nearly to nothing' ($falls -and [Math]::Abs($seen[0] - 0.6) -lt 0.005 -and $seen[-1] -lt 0.06) ($seen -join ' ')
    Check 'meanwhile state.json knows how loud it was' ((Get-Owed) -match '0\.6') (Get-Owed)
    $null = Wait-For { (Read-Shared "$Out\player.log") -match 'command pause' } 8000
    Check 'the player has been paused' ((Read-Shared "$Out\player.log") -match 'command pause') ''
    Wait-Levels $quiet 'then the volume is what it was' 6000
    Look 'timers-paused' 'a notice says that playback is paused'
    Check-Nothing

    Say '-- with something that cannot be paused'
    $game = Start-Tone 'game' '--seconds 240 --hz 700 --db -50'
    Start-Sleep -Seconds 2
    Use-Sector $sleep
    $null = Wait-For { (Get-Levels) -eq '0.60 MUTED; 0.50' } 50000
    Check 'it still plays at the end, so the device is muted, with its volume back' ((Get-Levels) -eq '0.60 MUTED; 0.50') (Get-Levels)
    $null = Show-Overlay
    Look 'timers-muted' 'the panel says Muted and offers Unmute; the countdown says Muted too' $screen
    $null = Hide-Overlay
    Start-Sleep -Seconds 5
    Check 'it stays so' ((Get-Levels) -eq '0.60 MUTED; 0.50') (Get-Levels)
    [Sound]::SetMuted($here, $false)
    Start-Sleep -Milliseconds 1200
    Check 'until somebody unmutes it' ((Get-Levels) -eq $quiet) (Get-Levels)
    Look 'timers-over' 'no countdown any more' $screen
    Check-Nothing

    Say '-- ends while the volume falls'
    Start-Fade
    [Sound]::SetVolume($here, [Sound]::Volume($here) + 0.1)
    Wait-Levels $quiet 'turned up: the volume is what it was at once'
    Start-Sleep -Seconds 4
    Check 'and stays' ((Get-Levels) -eq $quiet) (Get-Levels)
    Start-Fade; Use-Sector $sleep
    Wait-Levels $quiet 'cancelled'
    Start-Fade
    Check 'SoundHUD ends' (Stop-SoundHUD)
    Wait-Levels $quiet 'and puts the volume back'
    Check-Nothing
    Start-Timed; Start-Fade
    Stop-Process -Id $soundhud.Id -Force
    Start-Sleep -Milliseconds 500
    Check 'SoundHUD is killed: the volume stays low' ([Sound]::Volume($here) -lt 0.55) (Get-Levels)
    Start-Timed
    Wait-Levels $quiet 'the next start puts it back'
    Check-Nothing
    Start-Fade
    [Sound]::SetDefault($there)
    Start-Sleep -Milliseconds 1500
    Check 'another device becomes the default: the first is as loud as it was, the other falls' (([Math]::Abs([Sound]::Volume($here) - 0.6) -lt 0.005) -and [Sound]::Volume($there) -lt 0.5) (Get-Levels)
    [Sound]::SetDefault($here)
    Start-Sleep -Milliseconds 500
    Use-Sector $sleep
    Wait-Levels $quiet 'and back, cancelled: both are as they were'
    Stop-Process -Id $game.Id, $player.Id -Force -ErrorAction SilentlyContinue
    Check 'SoundHUD ends' (Stop-SoundHUD)
    Check-Nothing
}

try {
    $devices = @(& "$Bin\probe.exe" outputs | Select-Object -Skip 1 | ForEach-Object { ($_ -split ' \| ')[-1].Trim() })
    foreach ($o in [Sound]::Outputs()) { Note "output $o" }
    if ($devices.Count -lt 2) { throw "$($devices.Count) outputs, and two are needed" }
    $here = $devices[0]; $there = $devices[1]
    Note "$([Environment]::OSVersion.Version), $env:USERNAME, step $Step"
    switch ($Step) {
        'all' { $null = Stop-SoundHUD; Test-Mute; Test-Sleep }
        'sleep' {
            $null = Stop-SoundHUD
            Set-Up 60 120; Reset-Levels
            Start-Timed
            Use-Sector $mute; Use-Sector $sleep
            Wait-Levels '0.60 MUTED; 0.50' 'muted for a minute, and the sleep timer has two'
        }
        'woken' {
            Check 'SoundHUD is still there' (Find-SoundHUD)
            Wait-Levels $quiet 'the mute ran out while the machine slept: it can be heard' 5000
            Start-Sleep -Seconds 5
            Check 'the sleep timer is over, and takes nothing down' ((Get-Levels) -eq $quiet -and (Get-NewLog) -match 'without a word') (Get-Levels)
            Check-Nothing
            Check 'SoundHUD ends' (Stop-SoundHUD)
        }
        'signoff' {
            $null = Stop-SoundHUD
            Set-Up 120 5; Reset-Levels
            Start-Timed
            Start-Fade; Use-Sector $mute
            $null = Wait-For { [Sound]::Muted($here) } 3000
            Check 'the device is muted, and its volume falls' ([Sound]::Muted($here) -and [Sound]::Volume($here) -lt 0.55) (Get-Levels)
            Say "$script:wrong wrong"
            Leave-Session -Restart:$Restart
        }
        'signed-on' {
            Check 'SoundHUD does not run yet' (-not (Get-Process soundhud -ErrorAction SilentlyContinue)) ''
            Check 'nothing is muted, and the volume is what it was' ((Get-Levels) -eq $quiet) (Get-Levels)
            Check-Nothing
        }
    }
    $log = Read-Shared "$SoundHUDData\soundhud.log"
    Check 'nothing in the log is a failure' ($log -notmatch 'could not|refused|0x8') (($log -split "`n" | Where-Object { $_ -match 'could not|refused|0x8' }) -join ' / ')
} catch {
    Check "the script came to its end: $_ at line $($_.InvocationInfo.ScriptLineNumber)" $false ''
} finally {
    if ($Step -ne 'sleep') { Stop-Tones; Get-Process player -ErrorAction SilentlyContinue | Where-Object { $_.Path -eq "$Bin\player.exe" } | Stop-Process -Force }
    [IO.File]::WriteAllText("$Out\log.txt", (Read-Shared "$SoundHUDData\soundhud.log"))
    Say "$script:wrong wrong"
}
