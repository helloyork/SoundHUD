# What Windows' own Settings app and SoundHUD say of each other, with the switches there pressed as a person presses them: the
# sound of one program's notifications, and the access of desktop apps to the microphone. For a virtual machine in English
# (see desk.ps1) that prepare.ps1 has made ready.
#
#   check-settings.ps1 -Bin <programs> -Out <folder> [-Step sounds|access]       results in <folder>\result.txt
#
# The program that sends notifications is Windows PowerShell, with a quiet sound of this script's. While one of the switches is
# pressed, the values that change in the registry below it are written down. ASCII only, see desk.ps1.
param([Parameter(Mandatory)][string]$Bin, [Parameter(Mandatory)][string]$Out, [ValidateSet('all', 'sounds', 'access')][string]$Step = 'all')
. "$PSScriptRoot\desk.ps1" -Bin $Bin -Out $Out
. "$PSScriptRoot\notifications.ps1"
. "$PSScriptRoot\settings.ps1"
# Every value below a key of the user's, by its path.
function Read-Tree([string]$path) {
    $all = @{}
    $look = {
        param($key, $name)
        foreach ($v in $key.GetValueNames()) { $all["$name\$v"] = "$($key.GetValueKind($v)) '$($key.GetValue($v))'" }
        foreach ($sub in $key.GetSubKeyNames()) { $next = $key.OpenSubKey($sub); if ($next) { & $look $next "$name\$sub"; $next.Close() } }
    }
    $root = [Microsoft.Win32.Registry]::CurrentUser.OpenSubKey($path)
    if ($root) { & $look $root ''; $root.Close() }
    $all
}
function Say-Changes([string]$when, [hashtable]$before, [hashtable]$now) {
    foreach ($k in $now.Keys) { if ($before[$k] -ne $now[$k]) { Note "$when : $k is $($now[$k]), was $(if ($before.ContainsKey($k)) { $before[$k] } else { 'not there' })" } }
    foreach ($k in $before.Keys) { if (-not $now.ContainsKey($k)) { Note "$when : $k is gone, was $($before[$k])" } }
}

function Get-Listed { @(& "$Bin\rules.exe" --sounds | Where-Object { $_ -match '^(on|off)\s+.*PowerShell' })[0] }
function Test-Sounds {
    Say '-- the sound of notifications'
    if (-not (Test-Kept)) { Check 'Windows can keep what is set for a sender' $false 'not in this session: sign in again, then -Step sounds'; return }
    Allow-Notifications
    Use-QuietSound
    [Sound]::SetVolume([Sound]::Defaults()[0], 1); [Sound]::SetMuted([Sound]::Defaults()[0], $false)
    $null = Hear-Notification 'The first one'
    $loud = Hear-Notification 'The second one'
    Check 'a notification is heard' ($loud -gt 0.001) $loud.ToString('0.0000')
    $listed = Get-Listed
    Check 'SoundHUD lists the program, with its sound on' ($listed -match '^on') $listed
    $name = $listed -replace '^(on|off)\s+', ''
    Open-Settings 'notifications'
    $entry = Find-Ui $script:settings { param($e) $e.Current.Name -match '^Windows PowerShell' -and $e.Current.ControlType.ProgrammaticName -match 'ListItem|Button|Group' } 15000
    if (-not $entry) { Dump-Ui $script:settings 'notifications'; throw 'the program is not in the list of Settings' }
    try { $entry.GetCurrentPattern([Windows.Automation.ScrollItemPattern]::Pattern).ScrollIntoView(); Start-Sleep -Milliseconds 800 } catch { }
    $r = $entry.Current.BoundingRectangle
    Note "its entry: $($entry.Current.ControlType.ProgrammaticName) '$($entry.Current.Name)' at $r"
    Click-At ([int]($r.X + 90)) ([int]($r.Y + $r.Height / 2))
    $switch = Find-Switch '^Play a sound when a notification arrives'
    if (-not $switch) { Dump-Ui $script:settings 'notifications-app'; throw 'there is no switch for the sound' }
    Check 'Settings shows it on' ((Get-Switch $switch) -eq 'On') (Get-Switch $switch)
    $tree = 'Software\Microsoft\Windows\CurrentVersion\Notifications'
    $before = Read-Tree $tree
    Press-Switch $switch
    $now = Read-Tree $tree
    Say-Changes 'Settings switches it off' $before $now
    $listed = Get-Listed
    Check 'switched off in Settings: SoundHUD has it off' ((Get-Switch $switch) -eq 'Off' -and $listed -match '^off') "$(Get-Switch $switch), $listed"
    Look 'settings-sound-off' 'Settings with the sound of Windows PowerShell off'
    $quiet = Hear-Notification 'Without a sound'
    Check 'and the next notification is silent' ($loud -gt 0.001 -and $quiet -lt 0.0005) $quiet.ToString('0.0000')
    $before = $now
    Press-Switch $switch
    $now = Read-Tree $tree
    Say-Changes 'Settings switches it on' $before $now
    Check 'switched on in Settings: SoundHUD has it on' ((Get-Listed) -match '^on') (Get-Listed)
    $loud = Hear-Notification 'With a sound'
    Check 'and the next one is heard' ($loud -gt 0.001) $loud.ToString('0.0000')
    $before = Read-Tree $tree
    Note (& "$Bin\rules.exe" --sound $name off | Select-Object -First 1)
    Say-Changes 'SoundHUD switches it off' $before (Read-Tree $tree)
    Open-Settings 'notifications'
    $entry = Find-Ui $script:settings { param($e) $e.Current.Name -match '^Windows PowerShell' -and $e.Current.ControlType.ProgrammaticName -match 'ListItem|Button|Group' } 15000
    try { $entry.GetCurrentPattern([Windows.Automation.ScrollItemPattern]::Pattern).ScrollIntoView(); Start-Sleep -Milliseconds 800 } catch { }
    $r = $entry.Current.BoundingRectangle
    Click-At ([int]($r.X + 90)) ([int]($r.Y + $r.Height / 2))
    $switch = Find-Switch '^Play a sound when a notification arrives'
    Check 'switched off in SoundHUD: Settings shows it off' ($switch -and (Get-Switch $switch) -eq 'Off') $(if ($switch) { Get-Switch $switch })
    Look 'settings-sound-by-soundhud' 'Settings with the sound of Windows PowerShell off again'
    $quiet = Hear-Notification 'Without a sound again'
    Check 'and the next notification is silent too' ($loud -gt 0.001 -and $quiet -lt 0.0005) $quiet.ToString('0.0000')
    Note (& "$Bin\rules.exe" --sound $name on | Select-Object -First 1)
    $loud = Hear-Notification 'With a sound again'
    Check 'switched on in SoundHUD: the next one is heard' ($loud -gt 0.001) $loud.ToString('0.0000')
    Use-NoSound
    Close-Settings
}

function Test-Access {
    Say '-- the access of desktop apps to the microphone'
    $virtual = @([Sound]::Inputs() | Where-Object { $_ -match '\|.*\((\d+- )?Steam Streaming Microphone\)$' })
    if (-not $virtual -or @([Sound]::Inputs()).Count -ne $virtual.Count) { throw 'there is another recording device than the virtual ones: see prepare.ps1' }
    $microphone = ($virtual[0] -split '\|')[0]
    $switch = Open-Access
    Note "the switch: $($switch.Current.Name) | $($switch.Current.AutomationId), $(Get-Switch $switch)"
    if ((Get-Switch $switch) -eq 'Off') { Press-Switch $switch }
    $tree = 'Software\Microsoft\Windows\CurrentVersion\CapabilityAccessManager\ConsentStore\microphone'
    function Record([string]$name, [int]$seconds) { Start-Process "$Bin\record.exe" "file input:$microphone $seconds `"$Out\$name.wav`"" -PassThru -WindowStyle Hidden -RedirectStandardOutput "$Out\$name.txt" }
    function Say-It([string]$name) { $last = ''; foreach ($l in (Read-Shared "$Out\$name.txt") -split "`r?`n") { if ($l -and $l -notmatch ' s in ') { Say "             $name  $l" } } }
    # While something records: what becomes of it when the access goes, and when it is back.
    $p = Record 'access-while' 24
    Start-Sleep -Seconds 4
    $before = Read-Tree $tree
    Press-Switch $switch
    Say-Changes 'the switch is off' $before (Read-Tree $tree)
    Note "off after $(((Get-Date) - $p.StartTime).TotalSeconds.ToString('0.0')) s"
    Look 'access-off' 'Settings: desktop apps have no access'
    Start-Sleep -Seconds 6
    Press-Switch $switch
    Note "on after $(((Get-Date) - $p.StartTime).TotalSeconds.ToString('0.0')) s"
    $null = $p.WaitForExit(40000)
    Say-It 'access-while'
    Check 'taken away while it records: it says so, and goes on when there is access again' ((Read-Shared "$Out\access-while.txt") -match '(?s)recording.*no permission.*recording')
    # And one that begins without access, in a process that is there all the time.
    Press-Switch $switch
    $p = Record 'access-from' 30
    Start-Sleep -Seconds 6
    Check 'without access it says so' ((Read-Shared "$Out\access-from.txt") -match 'no permission')
    Press-Switch $switch
    Note "on after $(((Get-Date) - $p.StartTime).TotalSeconds.ToString('0.0')) s"
    $null = $p.WaitForExit(40000)
    Say-It 'access-from'
    Check 'with access again, the same process records' ((Read-Shared "$Out\access-from.txt") -match '(?s)no permission.*recording')
    Close-Settings
}

try {
    Note "$([Environment]::OSVersion.Version), $env:USERNAME, $([Desk]::Elevation($PID)), step $Step"
    $null = Stop-SoundHUD
    if ($Step -in 'all', 'sounds') { Test-Sounds }
    if ($Step -in 'all', 'access') { Test-Access }
} catch {
    Check "the script came to its end: $_ at line $($_.InvocationInfo.ScriptLineNumber)" $false ''
} finally {
    Close-Settings
    Say "$script:wrong wrong"
}
