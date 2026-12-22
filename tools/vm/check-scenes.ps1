# Scenes with real devices: which one plays, how loud each is at every moment on the way, what comes back, and what becomes of
# it when SoundHUD is killed, a device goes or the user signs out. For a virtual machine with two outputs or more (see
# desk.ps1), and with admin.ps1 running there. What plays where and how loud is read from Core Audio by desk.cs and
# sessions.exe, which have none of SoundHUD's code in that. The volumes of programs alone are checked by
# tools\check-scenes.ps1, on any computer.
#
#   check-scenes.ps1 -Bin <programs> -Out <folder>                    five minutes; results in <folder>\result.txt
#   check-scenes.ps1 -Bin <programs> -Out <folder> -Step signoff      turns a scene on, and signs out of Windows; with
#                                                                     -Restart it restarts the machine
#   check-scenes.ps1 -Bin <programs> -Out <folder> -Step signed-on    in the next session: it is still on, and can be undone
#
# The microphone takes part only where the virtual one of Steam is the only recording device (see add-device.ps1): another
# one can be somebody's real microphone, by way of the host. Without it those steps are left out, and a note says so. With
# two virtual ones, the scenes choose another recording device as well.
#
# Windows gives some virtual devices another id at a restart. So the second step finds the devices of the first by what
# Windows calls them, which the first leaves in <folder>\devices.json, and a note says which have another id now.
#
# SoundHUD runs as a user starts it, without arguments: with any, it would know no microphone (src\core\reach.h). The pictures
# (look) are for somebody who looks at them: above all the glyphs of the scenes, which Windows 10 has in another font.
# ASCII only: Windows PowerShell reads a file without a byte order mark in the code page of the machine.
param(
    [Parameter(Mandatory)][string]$Bin,
    [Parameter(Mandatory)][string]$Out,
    [ValidateSet('all', 'signoff', 'signed-on')][string]$Step = 'all',
    [switch]$Restart
)
. "$PSScriptRoot\desk.ps1" -Bin $Bin -Out $Out
$any = 0; $night = 1; $party = 2; $solo = 3; $mute = 4  # the sectors, clockwise from the top
$screen = 80, 40, 420, 320  # the panel
$bottom = 560, 860, 800, 200  # where the notice is

$virtual = @([Sound]::Inputs() | Where-Object { $_ -match '\|.*\((\d+- )?Steam Streaming Microphone\)$' })
$microphone = if ($virtual -and @([Sound]::Inputs()).Count -eq $virtual.Count) { ($virtual[0] -split '\|')[0] }
$second = if ($microphone -and $virtual.Count -gt 1) { ($virtual[1] -split '\|')[0] }

function Start-Scened { Start-SoundHUD }
# What SoundHUD calls the devices, by their ids: a scene goes by that where an id is another.
function Get-Names {
    $names = @{}
    foreach ($line in @(& "$Bin\probe.exe" outputs) + @(& "$Bin\probe.exe" inputs)) {
        $parts = @($line -split ' \| ')
        if ($parts.Count -gt 2) { $names[$parts[-1].Trim()] = $parts[1] -replace '^short: ', '' }
    }
    $names
}
$roles = 'here', 'there', 'microphone', 'second'
function Save-Devices {
    $all = @{}
    foreach ($d in @([Sound]::Outputs()) + @([Sound]::Inputs())) { $id, $name = $d -split '\|', 2; foreach ($r in $roles) { if ((Get-Variable $r -ValueOnly) -eq $id) { $all[$r] = @{ id = $id; name = $name } } } }
    [IO.File]::WriteAllText("$Out\devices.json", ($all | ConvertTo-Json))
}
function Find-Devices {
    if (-not (Test-Path "$Out\devices.json")) { return Note 'there is no devices.json of the step before; the devices are taken as they come' }
    $all = [IO.File]::ReadAllText("$Out\devices.json") | ConvertFrom-Json
    foreach ($r in $roles) {
        if (-not $all.$r) { continue }
        $list = if ($r -in 'here', 'there') { [Sound]::Outputs() } else { [Sound]::Inputs() }
        $now = @($list | Where-Object { ($_ -split '\|', 2)[1] -eq $all.$r.name } | ForEach-Object { ($_ -split '\|', 2)[0] })
        if ($now.Count -ne 1) { Check "$($all.$r.name) is there after signing in" $false "$($now.Count) of that name"; continue }
        Set-Variable $r $now[0] -Scope Script
        Note "$r, $($all.$r.name): $(if ($now[0] -eq $all.$r.id) { "the same id, $($now[0])" } else { "ANOTHER ID: was $($all.$r.id), is $($now[0])" })"
    }
}
# Night: on the other device, at 20 percent and with the microphone muted. Party: on this one, loud and with it open. With
# a second microphone, Night records with that one, and Party has it for calls only.
function Set-Up([hashtable]$rules = @{}) {
    $null = Stop-SoundHUD
    Set-Panels @('scenes') @{ scenes = 100, 60, 344, 274 }
    $app = { param($name, $volume, $muted) @{ name = $name; path = "$Tones\$name.exe"; volume = $volume; muted = $muted } }
    $names = Get-Names
    $device = { param($id) @{ device = $id; name = "$($names[$id])" } }
    $one = @{ id = 'night'; icon = 'night'; output = & $device $there; volume = (& $device $there) + @{ percent = 20 }; apps = @((& $app music 30 $false), (& $app chat 40 $true)) }
    $two = @{ id = 'party'; icon = 'music'; name = 'Party'; output = & $device $here; volume = (& $device $here) + @{ percent = 80 }; apps = @(, (& $app music 100 $false)) }
    if ($microphone) { $one.microphone = 'muted'; $two.microphone = 'open' }
    if ($second) { $one.input = & $device $second; $two.input = (& $device $microphone) + @{ calls = $second } }
    $settings = @{ language = 'en'; wheel = @{ sectors = 'scene', 'scene.night', 'scene.party', 'solo', 'mute.timed', 'output', 'overlay', 'none' }; scenes = @($one, $two); rules = $rules }
    [IO.File]::WriteAllText("$SoundHUDData\settings.json", ($settings | ConvertTo-Json -Depth 8))
    $script:logRead = 0
    Remove-Item "$SoundHUDData\soundhud.log" -ErrorAction SilentlyContinue
}

# ---- the programs: they go along when another device becomes the default one

$script:tone = @{}
function Start-Tones { foreach ($name in 'music', 'chat') { $script:tone[$name] = Start-Tone $name '--seconds 1500 --db -60 --follow' }; Start-Sleep -Milliseconds 1200 }
function Set-App([string]$name, [string]$to) { $null = & "$Bin\sessions.exe" --under $Tones --set $script:tone[$name].Id $to }
# Its session on this device: "0.30", "0.40 MUTED" or "gone".
function Get-App([string]$name, [string]$device) {
    $short = $device.Substring($device.LastIndexOf('{') + 1, 8)
    $row = @(& "$Bin\sessions.exe" | Where-Object { $_ -match "pid $($script:tone[$name].Id) " -and $_ -match $short })[0]
    if (-not $row) { return 'gone' }
    ([double][regex]::Match($row, 'volume (\S+)').Groups[1].Value).ToString('0.00') + $(if ($row -cmatch ' MUTED ') { ' MUTED' })
}
# Everything at this moment, in one line.
function Get-All {
    $now = [Sound]::Defaults()[0]
    $level = { param($id) ('{0:0.00}' -f [Sound]::Volume($id)) + $(if ([Sound]::Muted($id)) { ' MUTED' }) }
    "$(if ($now -eq $here) { 'here' } elseif ($now -eq $there) { 'there' } else { $now }), here $(& $level $here), there $(& $level $there), music $(Get-App music $now), chat $(Get-App chat $now)" +
        $(if ($microphone) { ", microphone $(if ([Sound]::Muted($microphone)) { 'muted' } else { 'open' })" }) + $(if ($second) { ", input $(Get-Roles)" })
}
# Which microphone is the default one, for the console, for multimedia and for calls: "112" when calls use the second.
function Get-Roles { -join ([Sound]::InputDefaults() | ForEach-Object { if ($_ -eq $microphone) { '1' } elseif ($_ -eq $second) { '2' } else { '?' } }) }
$with = { param($open, $roles = '111') if ($microphone) { ", microphone $(if ($open) { 'open' } else { 'muted' })$(if ($second) { ", input $roles" })" } }
function Wait-All([string]$wanted, [string]$what, [int]$ms = 5000) {
    $null = Wait-For { (Get-All) -eq $wanted } $ms
    $now = Get-All
    Check $what ($now -eq $wanted) $now
    if ($now -eq $wanted) { return }
    Note "wanted: $wanted"
    foreach ($row in & "$Bin\sessions.exe" --under $Tones) { Note "session: $($row.Trim())" }  # on every device
}
function Reset-All {
    [Sound]::SetDefault($here)
    Start-Sleep -Milliseconds 700
    foreach ($p in @($here, 0.5), @($there, 0.7)) { [Sound]::SetVolume($p[0], $p[1]); [Sound]::SetMuted($p[0], $false) }
    if ($microphone) { [Sound]::SetDefault($microphone); foreach ($v in $virtual) { [Sound]::SetMuted(($v -split '\|')[0], $false) } }
    Set-App music 0.9; Set-App music unmute; Set-App chat 0.6; Set-App chat unmute
    Start-Sleep -Milliseconds 500
}
$before = 'here, here 0.50, there 0.70, music 0.90, chat 0.60' + (& $with $true)
$atNight = 'there, here 0.50, there 0.20, music 0.30, chat 0.40 MUTED' + (& $with $false '222')
$atParty = 'here, here 0.80, there 0.70, music 1.00, chat 0.60' + (& $with $true '112')
function Scenes-State { $s = Read-Shared "$SoundHUDData\state.json"; if ($s) { ($s | ConvertFrom-Json).scenes } }
function Check-Nothing { Start-Sleep -Milliseconds 700; $s = Scenes-State; Check 'state.json owes nothing' (-not ($s.on -or $s.turning -or $s.output -or $s.volumes -or $s.apps)) (($s | ConvertTo-Json -Compress -Depth 6)) }

# Chooses a sector and writes down how loud the two devices are and which one is the default, each time that is another, for
# two seconds: every millisecond or two.
function Use-Watched([int]$sector) {
    Hold-Wheel; Steer $sector; Release-Wheel
    $seen = New-Object Collections.Generic.List[object]
    $last = ''
    $clock = [Diagnostics.Stopwatch]::StartNew()
    while ($clock.ElapsedMilliseconds -lt 2000) {
        $at = $clock.Elapsed.TotalMilliseconds
        $row = [pscustomobject]@{ at = $at; there = ([Sound]::Defaults()[0] -eq $there); a = [Sound]::Volume($here); b = [Sound]::Volume($there) }
        $key = "$($row.there) $($row.a) $($row.b)"
        if ($key -ne $last) { $seen.Add($row); $last = $key }
    }
    $seen
}
function Say-Way($rows) { ($rows | ForEach-Object { '{0:0} ms: {1}, {2:0.00}/{3:0.00}' -f $_.at, $(if ($_.there) { 'there' } else { 'here' }), $_.a, $_.b }) -join '; ' }

function Test-Turning {
    Say '-- on, another one, and off'
    Set-Up; Reset-All
    Start-Scened
    Check 'the programs are as they are to be' ((Get-All) -eq $before) (Get-All)
    $way = Use-Watched $night
    Look-WhenSaid 'scenes-on' 'Night: Scene on' 'a notice: Night, Scene on' $bottom
    Wait-All $atNight 'Night: the other device, quieter, and all that plays on it'
    $loud = @($way | Where-Object { $_.there -and $_.b -gt 0.205 })
    Check 'the new device was never above the 20 percent of the scene while it played' (-not $loud) (Say-Way $way)
    $null = Show-Overlay
    Look 'scenes-panel' 'the panel: Night is outlined in the accent color; the glyphs of a moon or a sun at night and of a note' $screen
    $null = Hide-Overlay
    Hold-Wheel; Steer $any; Look 'scenes-wheel' 'the sector at the top is lit and has Night below Scene; so is the one beside it'; [Desk]::Tap($VK.Esc); Release-Wheel

    $way = Use-Watched $party
    Wait-All $atParty 'Party: back on this device, and louder'
    $early = @($way | Where-Object { -not $_.there -and $_.a -gt 0.805 })
    Check 'nor was this one above its 80 percent' (-not $early) (Say-Way $way)
    if ($microphone) { Look-WhenSaid 'scenes-microphone' 'Party: Scene on' 'a notice: Party, Scene on, microphone unmuted' $bottom }
    $way = Use-Watched $any
    Wait-All $before 'off: everything is as it was before the first one'
    Check 'and was not louder than before or after' (-not @($way | Where-Object { $_.a -gt 0.805 -or $_.b -gt 0.705 })) (Say-Way $way)
    Check-Nothing
}

function Test-Hands {
    Say '-- what somebody changes while a scene is on'
    Set-Up; Reset-All
    Start-Scened
    Use-Sector $night; Wait-All $atNight 'Night'
    [Sound]::SetVolume($there, 0.35)
    if ($microphone) { [Sound]::SetMuted($microphone, $false); Start-Sleep -Milliseconds 400; [Sound]::SetMuted($microphone, $true) }
    Start-Sleep -Milliseconds 600
    Use-Sector $night
    Wait-All ('here, here 0.50, there 0.35, music 0.90, chat 0.60' + (& $with $false)) 'the volume and the microphone stay as somebody left them, and the rest goes back'
    Check-Nothing

    Reset-All
    Use-Sector $night; Wait-All $atNight 'Night'
    [Sound]::SetDefault($here); Start-Sleep -Milliseconds 1500
    Use-Sector $night
    Wait-All $before 'switched back by hand before, it stays there'
    Reset-All
    Use-Sector $party; Wait-All $atParty 'Party'
    [Sound]::SetDefault($there); Start-Sleep -Milliseconds 4000
    Use-Sector $party
    Start-Sleep -Milliseconds 1500
    Check 'a device chosen by hand stays the default one' ([Sound]::Defaults()[0] -eq $there -and [Math]::Abs([Sound]::Volume($here) - 0.5) -lt 0.005) (Get-All)
    Reset-All
}

function Test-Gone {
    Say '-- a device that goes, and comes back'
    Set-Up; Reset-All
    Start-Scened
    Use-Sector $night; Wait-All $atNight 'Night'
    Note "off: $(Ask-Admin "off $there")"; Start-Sleep -Seconds 2
    Check 'Windows goes on with this device' ([Sound]::Defaults()[0] -eq $here) (Get-All)
    Use-Sector $night; Start-Sleep -Milliseconds 1500
    Check 'off: this device is as it was' ([Sound]::Defaults()[0] -eq $here -and [Math]::Abs([Sound]::Volume($here) - 0.5) -lt 0.005 -and (Get-App music $here) -eq '0.90') "here $([Sound]::Volume($here)), music $(Get-App music $here), chat $(Get-App chat $here)"
    Use-Sector $night; Start-Sleep -Milliseconds 400
    Look 'scenes-gone' 'a notice: Night, Scene on, and the device disconnected' $bottom
    Use-Sector $night; Start-Sleep -Milliseconds 1500
    Note "on: $(Ask-Admin "on $there")"; Start-Sleep -Seconds 3
    Check 'the other one gets its 70 percent when it is back' ([Math]::Abs([Sound]::Volume($there) - 0.7) -lt 0.005) "$([Sound]::Volume($there))"
    Reset-All
    Check-Nothing
}

function Test-Others {
    Say '-- beside Timed mute, Solo and the rules'
    Set-Up; Reset-All
    Start-Scened
    Use-Sector $mute; Start-Sleep -Milliseconds 600
    $way = Use-Watched $night
    Start-Sleep -Milliseconds 800
    Check 'the device stays muted through a scene' ([Sound]::Muted($there) -and -not [Sound]::Muted($here)) (Get-All)
    Check 'and it had no volume until it was' ((-not @($way | Where-Object { $_.there -and $_.b -gt 0.205 }))) (Say-Way $way)
    Use-Sector $mute; Start-Sleep -Milliseconds 600
    Use-Sector $night
    Wait-All $before 'both off'
    Check 'SoundHUD ends' (Stop-SoundHUD)

    Set-Up @{ volumeLimits = @{ $here = 60; $there = 10 }; keepAppVolumes = $true }; Reset-All
    Start-Scened
    Start-Sleep -Seconds 1
    $way = Use-Watched $night
    Check 'a limit of 10 percent is above the 20 of the scene' ([Math]::Abs([Sound]::Volume($there) - 0.1) -lt 0.005 -and -not @($way | Where-Object { $_.there -and $_.b -gt 0.105 })) (Say-Way $way)
    Start-Sleep -Seconds 3
    Use-Sector $party; Start-Sleep -Milliseconds 1500
    Check 'and one of 60 above its 80' ([Math]::Abs([Sound]::Volume($here) - 0.6) -lt 0.005) "$([Sound]::Volume($here))"
    Start-Sleep -Seconds 3
    Use-Sector $party; Start-Sleep -Milliseconds 1500
    Check 'off: back below the limits' ([Math]::Abs([Sound]::Volume($here) - 0.5) -lt 0.005) (Get-All)
    Stop-Process -Id $tone.music.Id -Force; Start-Sleep -Milliseconds 500
    $script:tone.music = Start-Tone 'music' '--seconds 1500 --db -60 --follow'; Start-Sleep -Milliseconds 1500
    Check 'a program that starts after it has the volume that is kept, and not that of a scene' ((Get-App music $here) -eq '0.90') (Get-App music $here)
    Check 'SoundHUD ends' (Stop-SoundHUD)
}

function Test-Killed {
    Say '-- killed on the way'
    $ends = @()
    foreach ($ms in 0, 10, 20, 30, 45, 60, 80, 100, 130, 170, 250, 400) {
        Set-Up; Reset-All
        Start-Scened
        Hold-Wheel; Steer $night; Release-Wheel
        Start-Sleep -Milliseconds $ms
        Stop-Process -Id $soundhud.Id -Force
        Start-Sleep -Milliseconds 600
        $left = Get-All
        Start-Scened
        $null = Wait-For { [Sound]::Volume([Sound]::Defaults()[0]) -gt 0.1 } 3000
        $silent = [Sound]::Volume([Sound]::Defaults()[0]) -lt 0.1
        if ((Scenes-State).on) { Use-Sector $any }
        $null = Wait-For { (Get-All) -eq $before } 5000
        $now = Get-All
        $ends += "$ms ms: $left"
        if ($now -ne $before -or $silent) { Check "killed $ms ms after the sector was chosen" $false "left $left; now $now$(if ($silent) { '; the device that plays was left without a volume' })" }
        $null = Stop-SoundHUD
    }
    Check 'killed twelve times' ($ends.Count -eq 12) ''
    foreach ($e in $ends) { Note $e }
}

try {
    $devices = @(& "$Bin\probe.exe" outputs | Select-Object -Skip 1 | ForEach-Object { ($_ -split ' \| ')[-1].Trim() })
    foreach ($o in [Sound]::Outputs()) { Note "output $o" }
    if ($devices.Count -lt 2) { throw "$($devices.Count) outputs, and two are needed" }
    $here = $devices[0]; $there = $devices[1]
    Note "$([Environment]::OSVersion.Version), $env:USERNAME, step $Step"
    if (-not $microphone) { Note 'the microphone is left out: the virtual one of Steam is not there, or not the only one' }
    switch ($Step) {
        'all' {
            [Sound]::SetDefault($there); Start-Tones; [Sound]::SetDefault($here); Start-Sleep -Milliseconds 1000
            Test-Turning; Test-Hands; Test-Gone; Test-Others; Test-Killed
        }
        'signoff' {
            Start-Tones; Set-Up; Reset-All
            Start-Scened
            Use-Sector $night; Wait-All $atNight 'Night'
            Save-Devices
            Note 'signing out'
            [IO.File]::WriteAllText("$Out\log.txt", (Read-Shared "$SoundHUDData\soundhud.log"))
            Leave-Session -Restart:$Restart
        }
        'signed-on' {
            Find-Devices
            Check 'the scene outlives the session, without SoundHUD' ([Sound]::Defaults()[0] -eq $there -and [Math]::Abs([Sound]::Volume($there) - 0.2) -lt 0.005) "$([Sound]::Defaults()[0]) at $([Sound]::Volume($there))"
            Start-Tones
            Start-Scened
            Check 'and is on when SoundHUD starts' ((Scenes-State).on.id -eq 'night') "$((Scenes-State).on.id)"
            Use-Sector $night
            Wait-All $before 'off: everything is as it was before signing out'
            Check-Nothing
        }
    }
    $log = Read-Shared "$SoundHUDData\soundhud.log"
    Check 'nothing in the log is a failure' ($log -notmatch 'could not|refused|0x8') (($log -split "`n" | Where-Object { $_ -match 'could not|refused|0x8' }) -join ' / ')
} catch {
    Check "the script came to its end: $_ at line $($_.InvocationInfo.ScriptLineNumber)" $false ''
} finally {
    if ($Step -ne 'signoff') {
        Stop-Tones
        $null = Stop-SoundHUD
        if ($microphone) { [Sound]::SetMuted($microphone, $false) }
    }
    [IO.File]::WriteAllText("$Out\log.txt", (Read-Shared "$SoundHUDData\soundhud.log"))
    Say "$script:wrong wrong"
}
