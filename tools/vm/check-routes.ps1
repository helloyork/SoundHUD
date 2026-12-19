# An output device of its own for an app, chosen in the panel App volume with the real mouse. For a virtual machine with
# two outputs or more (see desk.ps1), and with admin.ps1 running there. Where the sound of a program comes out is read
# from Core Audio by sessions.exe, which uses none of SoundHUD's code for that, and what Windows remembers from the registry.
#
#   check-routes.ps1 -Bin <programs> -Out <folder>                   results in <folder>\result.txt
#   check-routes.ps1 -Bin <programs> -Out <folder> -Step restart     chooses a device for music, and restarts the machine
#   check-routes.ps1 -Bin <programs> -Out <folder> -Step restarted   afterwards: music has it still, and loses it again
param([Parameter(Mandatory)][string]$Bin, [Parameter(Mandatory)][string]$Out, [ValidateSet('all', 'restart', 'restarted')][string]$Step = 'all')
. "$PSScriptRoot\desk.ps1" -Bin $Bin -Out $Out
$Kept = 'HKCU:\Software\Microsoft\Multimedia\Audio\DefaultEndpoint'
# Windows 11 starts every program on the device it has been given. Windows 10 keeps the device and names it when it is asked, but
# starts a program like tone.exe on the default one, also when its own Settings gave the device.
$StartsThere = [Environment]::OSVersion.Version.Build -ge 22000
try {
    $devices = @(& "$Bin\probe.exe" outputs | Select-Object -Skip 1 | ForEach-Object { ($_ -split ' \| ')[-1].Trim() })
    Note "$([Environment]::OSVersion.Version), $env:USERNAME"
    foreach ($o in [Sound]::Outputs()) { Note "output $o" }
    if ($devices.Count -lt 2) { throw "$($devices.Count) outputs, and two are needed" }
    $null = Stop-SoundHUD
    $default = $devices[0]; $other = $devices[1]
    # The same programs before and after the restart: Windows knows them by their files.
    if ($Step -ne 'all') { $Tones = 'C:\Users\Public\soundhud-routes' }
    [Sound]::SetDefault($default)
    function Start-Of([string]$id) { $id.Substring($id.LastIndexOf('{') + 1, 8) }
    $here = Start-Of $default; $there = Start-Of $other
    # The beginning of the id of the device on which each of these processes plays now.
    function Get-Where([int[]]$ids) {
        (@(& "$Bin\sessions.exe" | Where-Object { $_ -match 'pid (\d+) .*playing' -and $ids -contains [int]$Matches[1] } | ForEach-Object { $_.Substring(0, 8) }) | Sort-Object -Unique) -join ', '
    }
    # What Windows remembers for the programs of this check: "music: 000_000 <device>, 001_000 <device>".
    function Get-Kept {
        (@(foreach ($key in Get-ChildItem $Kept -ErrorAction SilentlyContinue) {
            $path = [string]$key.GetValue('')
            if ($path -notlike "*$($Tones.Substring(2))\*") { continue }
            $values = @($key.GetValueNames() | Where-Object { $_ -match '^\d+_\d+$' } | Sort-Object | ForEach-Object { "$_ $([regex]::Match($key.GetValue($_), '\.\{(\w{8})').Groups[1].Value)" })
            if ($values) { "$([IO.Path]::GetFileNameWithoutExtension($path)): $($values -join ', ')" }
        }) | Sort-Object) -join '; '
    }
    # Windows writes it down some 50 ms after it has been told.
    function Check-Kept([string]$wanted, [string]$what) { $null = Wait-For { "$(Get-Kept)" -eq $wanted } 3000; $now = "$(Get-Kept)"; Check $what ($now -eq $wanted) $now }
    Set-Panels @('volume') @{ volume = 100, 60, 575, 430 }
    Remove-Item "$SoundHUDData\settings.json", "$SoundHUDData\soundhud.log" -ErrorAction SilentlyContinue
    Start-SoundHUD
    $music = Start-Tone 'music' '--seconds 900 --hz 500 --follow'
    $chat = Start-Tone 'chat' '--seconds 900 --hz 900 --follow'
    Start-Sleep -Milliseconds 1000
    # Something else in front, or the strip of one of the two would be the first: whose window this script has is in front now.
    $editor = Start-Program 'editor' '--at 1100,600 --title Editor'
    function Get-Both { "music $(Get-Where $music.Id), chat $(Get-Where $chat.Id)" }
    function Wait-Both([string]$wanted, [string]$what) { $null = Wait-For { (Get-Both) -eq $wanted } 5000; $now = Get-Both; Check $what ($now -eq $wanted) $now }
    if ($Step -eq 'restarted') {
        if ($StartsThere) { Wait-Both "music $there, chat $here" 'after a restart of the machine music still goes to its device' }
        else { Start-Sleep -Seconds 2; Note "after a restart of the machine, on Windows 10: $(Get-Both)" }
        Check-Kept "music: 000_000 $there, 001_000 $there" 'and Windows keeps it'
        $null = Show-Overlay
        Look 'routes-restarted' 'the button of music in the accent color, with the icon of its device' @(100, 60, 760, 800)
    } else {
        Wait-Both "music $here, chat $here" 'both play on the default device'
        Check-Kept '' 'and Windows keeps a device for neither'
    }

    # ---- the panel at 100,60. The strips, 78 apart, are chat and music, by their names; the button is the lowest thing on them, on the left
    function Open-Devices([int]$strip) { Click-At (100 + 101 + 78 * ($strip - 1) + 20) (60 + 399); Start-Sleep -Milliseconds 300 }
    # Default is entry 0, then the devices in SoundHUD's order. The list opens below the button.
    function Click-Entry([int]$strip, [int]$entry) { Click-At (100 + 101 + 78 * ($strip - 1) + 60) (60 + 413 + 27 + 34 * $entry); Start-Sleep -Milliseconds 300 }
    $part = @(100, 60, 760, 800)
 if ($Step -ne 'restarted') {
    $null = Show-Overlay
    Look 'routes-panel' 'two programs, chat and music, each with a faint speaker at the bottom of its strip; none for the system sounds' $part
    Open-Devices 2
    Look 'routes-list' "the list below music: Default taken, then $($devices.Count) devices" $part
    Click-Entry 2 2
    Wait-Both "music $there, chat $here" 'the second device chosen for music: it goes there while it plays, and chat does not'
    Check-Kept "music: 000_000 $there, 001_000 $there" 'Windows keeps it, for the console and for multimedia'
    if ($Step -eq 'restart') { Say "$script:wrong wrong"; Leave-Session -Restart }
    Check 'the device hears it' ([Sound]::Peak($other, 600) -gt 0.0002) "$([Sound]::Peak($other, 300))"
    Check 'the default device is what it was' ("$([Sound]::Defaults())" -eq "$default $default $default") "$([Sound]::Defaults())"
    [Desk]::MoveTo(900, 900); Start-Sleep -Milliseconds 400
    Look 'routes-own' 'the button of music in the accent color, with the icon of its device; that of chat faint' $part
    Start-Process 'ms-settings:apps-volume'
    Start-Sleep -Milliseconds 4000
    $null = Hide-Overlay
    Look 'routes-settings' 'the volume mixer of Windows: music has that device there too'
    Get-Process SystemSettings -ErrorAction SilentlyContinue | Stop-Process -Force

    # ---- it lasts
    $second = Start-Tone 'music' '--seconds 900 --hz 520'
    $null = Wait-For { (Get-Where $second.Id) -eq $there } 5000
    if ($StartsThere) { Check 'a new process of music goes there too' ((Get-Where $second.Id) -eq $there) (Get-Where $second.Id) }
    else { Note "a new process of music, on Windows 10: $(Get-Where $second.Id)" }
    Check 'SoundHUD ends' (Stop-SoundHUD) ''
    Start-Sleep -Milliseconds 500
    Wait-Both "music $there, chat $here" 'and music stays there'
    Start-SoundHUD

    # ---- the device goes away and comes back. Where the sound goes meanwhile is for Windows to say
    Note "off: $(Ask-Admin "off $other")"
    Start-Sleep -Milliseconds 2000
    Note "without its device: $(Get-Both)"
    Check-Kept "music: 000_000 $there, 001_000 $there" 'Windows keeps it all the same'
    $null = Show-Overlay
    Look 'routes-away' 'the button of music grey, with the icon of the device' $part
    Open-Devices 2
    Look 'routes-away-list' 'the device is the last in the list, taken, with the word Disconnected' $part
    [Desk]::Tap($VK.Esc); Start-Sleep -Milliseconds 300
    Note "on: $(Ask-Admin "on $other")"
    Start-Sleep -Milliseconds 2000
    Note "with it again: $(Get-Both)"
    $null = Show-Overlay
    Look 'routes-back' 'the button of music in the accent color again' $part
 }

    # ---- and back
    Open-Devices 2
    Click-Entry 2 0
    Wait-Both "music $here, chat $here" 'Default chosen for music: it is back on the default device'
    Check-Kept '' 'and Windows keeps a device for neither'
    $null = Hide-Overlay
    $log = Get-NewLog
    Check 'nothing in the log is a failure' ($log -notmatch 'fail|could not|cannot|0x8') (($log -split "`n" | Where-Object { $_ -match 'fail|could not|cannot|0x8' }) -join ' / ')
    Check 'SoundHUD is still the same process' ((Get-Process soundhud).Id -eq $soundhud.Id) ''
} catch {
    Check "the script came to its end: $_ at line $($_.InvocationInfo.ScriptLineNumber)" $false ''
} finally {
    if ($editor) { Stop-Process -Id $editor.Id -Force -ErrorAction SilentlyContinue }
    Stop-Tones
    [IO.File]::WriteAllText("$Out\log.txt", (Read-Shared "$SoundHUDData\soundhud.log"))
    Say "$script:wrong wrong"
}
