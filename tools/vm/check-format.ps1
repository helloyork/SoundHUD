# The format of the current output device, and whether a program may take it for itself, changed at the bottom of the panel
# Output devices with the real mouse. For a virtual machine (see desk.ps1): the sound of the machine stops for a moment
# each time. What the device has afterwards is read by desk.cs, without Mixbar's code.
#
#   check-format.ps1 -Bin <programs> -Out <folder>       results in <folder>\result.txt
param([Parameter(Mandatory)][string]$Bin, [Parameter(Mandatory)][string]$Out)
. "$PSScriptRoot\desk.ps1" -Bin $Bin -Out $Out
try {
    $null = Stop-Mixbar
    $id = [Sound]::Defaults()[0]
    if (-not $id) { throw 'there is no output device' }
    $first = [Sound]::RateAndBits($id)
    Note "$([Environment]::OSVersion.Version), $env:USERNAME; $id, $([Sound]::Format($id)), $first, exclusive mode: $([Sound]::ExclusiveBoxes($id)), taking it: $([Sound]::TakeAlone($id))"
    $lines = @(& "$Bin\probe.exe" outputs format $id)
    foreach ($line in $lines) { Note $line }
    # "44100/16 44100/24in32 ...": what the list offers, in its order.
    function Get-Offered { @((@(& "$Bin\probe.exe" outputs format $id | Where-Object { $_ -match '^\s+takes' }) -replace '^.*ms:\s*', '') -split ' ' | Where-Object { $_ -match '^\d+/\d+' } | ForEach-Object { $_ -replace 'in\d+$', '' }) }
    $offered = Get-Offered
    Check 'the device says which formats it takes' ($offered.Count -gt 0) "$offered"

    Set-Panels @('output') @{ output = 100, 60, 344, 290 }
    Remove-Item "$MixbarData\mixbar.log" -ErrorAction SilentlyContinue
    Start-Mixbar
    $tone = Start-Tone 'music' '--seconds 900 --hz 500 --follow'
    $part = @(100, 60, 500, 700)
    $null = Show-Overlay
    Look 'format-line' "the line at the bottom of the panel says $first, and Exclusive mode with its switch on" $part

    # ---- the format: the drop-down at the left of the line. Its list opens below it, and shows eight entries at once
    $y = 60 + 290 - 12 - 16
    function Open-Formats { Click-At 150 $y; Start-Sleep -Milliseconds 500 }
    function Choose-Format([string]$wanted) {
        $now = [Sound]::RateAndBits($id)
        $list = @(@($offered) + $now | Sort-Object -Unique { [int](($_ -split '/')[0]) * 100 + [int](($_ -split '/')[1]) })
        $hidden = [Math]::Max(0, [array]::IndexOf($list, $now) - 7)  # the one that holds is in view
        Open-Formats
        Look "format-list-$($now.Replace('/', '-'))" "the list with $($list -join ', '), and $now taken" $part
        Click-At 170 ($y + 14 + 27 + 34 * ([array]::IndexOf($list, $wanted) - $hidden))
        $null = Wait-For { [Sound]::RateAndBits($id) -eq $wanted } 5000
        Start-Sleep -Milliseconds 800
        Check "$wanted chosen: the device has it" ([Sound]::RateAndBits($id) -eq $wanted) "$([Sound]::RateAndBits($id)), $([Sound]::Format($id))"
        Look "format-$($wanted.Replace('/', '-'))" "the line says $wanted, and there is no notice"
    }
    # The one next to that of the beginning, and that again.
    $near = @($offered | Where-Object { $_ -ne $first })
    if ($near) {
        $before = @($offered | Where-Object { $_ -ne $first -and [array]::IndexOf($offered, $_) -lt [array]::IndexOf($offered, $first) })
        $next = if ($before) { $before[-1] } else { $near[0] }
        Choose-Format $next
        Note "the tone that played: $(if ($tone.HasExited) { "ended, $(Get-Content "$Out\music.err" -Raw)" } else { Get-Session $tone.Id })"
        Choose-Format $first
    } else { Note 'the device takes one format only: nothing to change' }

    # ---- changed somewhere else, the panel follows
    if ($near) {
        $r, $b = $near[0] -split '/'
        Note "set by desk.cs: $([Sound]::SetFormat($id, [int]$r, [int]$b))"
        Start-Sleep -Milliseconds 1200
        Look 'format-followed' "the line says $([Sound]::RateAndBits($id))" $part
        $r, $b = $first -split '/'
        Note "and back: $([Sound]::SetFormat($id, [int]$r, [int]$b))"
        Start-Sleep -Milliseconds 1200
    }

    # ---- exclusive mode: the switch at the right end. A program that takes the device silences the others
    Stop-Tones
    $could = [Sound]::TakeAlone($id)
    function Click-Switch { Click-At (100 + 344 - 14 - 20) $y; Start-Sleep -Milliseconds 800 }
    Click-Switch
    Check 'switched off: both boxes of Windows are empty' ([Sound]::ExclusiveBoxes($id) -eq '0 0') ([Sound]::ExclusiveBoxes($id))
    Check 'and no program can take the device (0x8889000E)' ([Sound]::TakeAlone($id) -eq '0x8889000E') ([Sound]::TakeAlone($id))
    [Desk]::MoveTo(900, 900); Start-Sleep -Milliseconds 400
    Look 'format-not-exclusive' 'the switch is off, and there is no notice'
    $now = Get-Offered
    Check 'the device still says which formats it takes' ("$now" -eq "$offered") "$now"
    Click-Switch
    Check 'switched on: both boxes are ticked' ([Sound]::ExclusiveBoxes($id) -eq '1 1') ([Sound]::ExclusiveBoxes($id))
    Check 'and taking the device comes to what it did before' ([Sound]::TakeAlone($id) -eq $could) "$([Sound]::TakeAlone($id)), before $could"

    $null = Hide-Overlay
    $log = Get-NewLog
    Check 'nothing in the log is a failure' ($log -notmatch 'fail|could not|cannot|0x8') (($log -split "`n" | Where-Object { $_ -match 'fail|could not|cannot|0x8' }) -join ' / ')
    Check 'Mixbar is still the same process' ((Get-Process mixbar).Id -eq $mixbar.Id) ''
} catch {
    Check "the script came to its end: $_ at line $($_.InvocationInfo.ScriptLineNumber)" $false ''
} finally {
    Stop-Tones
    [IO.File]::WriteAllText("$Out\log.txt", (Read-Shared "$MixbarData\mixbar.log"))
    Say "$script:wrong wrong"
}
