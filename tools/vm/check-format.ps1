# The format of the current output device, and whether a program may take it for itself, changed at the bottom of the panel
# Output devices with the real mouse, while something plays and something records what plays. For a virtual machine (see
# desk.ps1) with two outputs or more: the sound of the machine stops for a moment each time. What the device has afterwards is
# read by desk.cs, without SoundHUD's code.
#
#   check-format.ps1 -Bin <programs> -Out <folder> [-Device <part of its name>]       results in <folder>\result.txt
param([Parameter(Mandatory)][string]$Bin, [Parameter(Mandatory)][string]$Out, [string]$Device = '')
. "$PSScriptRoot\desk.ps1" -Bin $Bin -Out $Out
try {
    $null = Stop-SoundHUD
    foreach ($o in [Sound]::Outputs()) { $d, $name = $o -split '\|'; Note "$name $d, $([Sound]::Format($d)), $([Sound]::RateAndBits($d)), exclusive mode: $([Sound]::ExclusiveBoxes($d)), taking it: $([Sound]::TakeAlone($d))" }
    foreach ($line in @(& "$Bin\probe.exe" outputs format)) { Note $line }
    if ($Device) { [Sound]::SetDefault((@([Sound]::Outputs() | Where-Object { $_ -like "*|*$Device*" })[0] -split '\|')[0]) }
    $id = [Sound]::Defaults()[0]
    $elsewhere = @([Sound]::Outputs() | ForEach-Object { ($_ -split '\|')[0] } | Where-Object { $_ -ne $id })[0]
    if (-not $id -or -not $elsewhere) { throw 'two output devices are needed' }
    foreach ($o in [Sound]::Outputs()) { [Sound]::SetVolume(($o -split '\|')[0], 1) }
    $first = [Sound]::RateAndBits($id)
    # "44100/16 44100/24in32 ...": what the list offers, in its order.
    function Get-Offered { @((@(& "$Bin\probe.exe" outputs format $id | Where-Object { $_ -match '^\s+takes' }) -replace '^.*ms:\s*', '') -split ' ' | Where-Object { $_ -match '^\d+/\d+' } | ForEach-Object { $_ -replace 'in\d+$', '' }) }
    $offered = Get-Offered
    Check 'the device says which formats it takes' ($offered.Count -gt 0) "$offered"

    Set-Panels @('output', 'replay') @{ output = 100, 60, 344, 290; replay = 900, 60, 380, 340 }
    Remove-Item "$SoundHUDData\settings.json", "$SoundHUDData\soundhud.log" -ErrorAction SilentlyContinue
    Start-SoundHUD
    $tone = Start-Tone 'music' '--seconds 900 --hz 500 --db -55 --follow'
    $part = @(100, 60, 500, 700)
    $null = Show-Overlay
    Look 'format-line' "the line at the bottom of the panel says $first, and Exclusive mode with its switch on; the replay buffer records"

    # ---- the format: the drop-down at the left of the line. Its list opens below it, and shows eight entries at once
    $y = 60 + 290 - 12 - 16
    function Open-Formats { Click-At 150 $y; Start-Sleep -Milliseconds 500 }
    $music = "$([Environment]::GetFolderPath('MyMusic'))\SoundHUD"
    function Get-Saved { Get-ChildItem "$music\*.wav" -ErrorAction SilentlyContinue | Sort-Object LastWriteTime | Select-Object -Last 1 }
    $script:hz = 1500
    function Check-Sound([string]$when) {
        Start-Sleep -Milliseconds 2500
        if ($tone.HasExited) { Note "$when the program that played has ended: $((Read-Shared "$Out\music.err").Trim())"; $script:tone = Start-Tone 'music' '--seconds 900 --hz 500 --db -55 --follow'; Start-Sleep -Milliseconds 800 }
        else { Note "$when the program that played still does: $(Get-Session $tone.Id)" }
        $script:hz += 100
        $t = Start-Tone "t$script:hz" "--seconds 3 --hz $script:hz --db -55"
        $null = $t.WaitForExit(9000)
        $old = (Get-Saved).FullName
        $null = Hide-Overlay
        Use-Sector 5
        $null = Wait-For { (Get-Saved).FullName -ne $old } 5000
        Start-Sleep -Milliseconds 300
        $file = Get-Saved
        $level = if ($file -and $file.FullName -ne $old) { [Wav]::Level($file.FullName, $script:hz, 8) } else { -200 }
        Check "$when a program that starts is heard, and the replay buffer records it" ($level -gt -62) ('{0} Hz at {1:0.0} dBFS; {2}' -f $script:hz, $level, (Read-Shared "$Out\t$script:hz.err").Trim())
        $null = Show-Overlay
    }
    function Choose-Format([string]$wanted) {
        $now = [Sound]::RateAndBits($id)
        $list = @(@($offered) + $now | Sort-Object -Unique { [int](($_ -split '/')[0]) * 100 + [int](($_ -split '/')[1]) })
        $at = [array]::IndexOf($list, $now); $to = [array]::IndexOf($list, $wanted)
        Open-Formats
        Look "format-list-$($now.Replace('/', '-'))" "the list with $($list -join ', '), and $now taken" $part
        # Eight are in view, the one that holds among them: the first eight, or as far down as it takes.
        $hidden = [Math]::Max(0, $at - 7)
        if ($to -ge $hidden + 8 -or $to -lt $hidden) {
            [Desk]::MoveTo(170, ($y + 14 + 27 + 34 * 3)); Start-Sleep -Milliseconds 150
            $down = $to -ge $hidden + 8
            for ($i = 0; $i -lt 20; $i++) { [Desk]::Wheel($(if ($down) { -1 } else { 1 })); Start-Sleep -Milliseconds 60 }
            Start-Sleep -Milliseconds 400
            $hidden = if ($down) { $list.Count - 8 } else { 0 }
        }
        Click-At 170 ($y + 14 + 27 + 34 * ($to - $hidden))
        $clock = [Diagnostics.Stopwatch]::StartNew()
        $null = Wait-For { [Sound]::RateAndBits($id) -eq $wanted } 5000
        $ms = $clock.ElapsedMilliseconds
        Start-Sleep -Milliseconds 800
        Check "$wanted chosen: the device has it" ([Sound]::RateAndBits($id) -eq $wanted) "$([Sound]::RateAndBits($id)), $([Sound]::Format($id)), after $ms ms"
        Look "format-$($wanted.Replace('/', '-'))" "the line says $wanted, and there is no notice"
        Check-Sound "with ${wanted}:"
    }
    # One of each number of bits the device takes, at another rate where there is one, and then that of the beginning.
    $others = @($offered | Where-Object { $_ -ne $first })
    foreach ($bits in 16, 24, 32) {
        $of = @($others | Where-Object { $_ -match "/$bits$" })
        $rate = ([Sound]::RateAndBits($id) -split '/')[0]
        $next = @(@($of | Where-Object { $_ -notmatch "^$rate/" }) + $of)[0]
        if ($next) { Choose-Format $next } else { Note "the device takes no other format with $bits bits" }
    }
    if ([Sound]::RateAndBits($id) -ne $first) { Choose-Format $first }

    # ---- a format that it does not take
    $strange = @('192000/24', '192000/16', '96000/24', '96000/16', '88200/24', '32000/16') | Where-Object { $offered -notcontains $_ } | Select-Object -First 1
    if ($strange) {
        $r, $b = $strange -split '/'
        $said = @(& "$Bin\probe.exe" outputs format $id set $r $b) -join ' / '
        Check "$strange, which it does not take: it keeps what it has" ([Sound]::RateAndBits($id) -eq $first) "$([Sound]::RateAndBits($id)); $said"
        Check-Sound 'after that:'
    } else { Note 'there is no format that the device does not take' }

    # ---- changed somewhere else, the panel follows
    if ($others) {
        $r, $b = $others[0] -split '/'
        Note "set by desk.cs: $([Sound]::SetFormat($id, [int]$r, [int]$b))"
        Start-Sleep -Milliseconds 1200
        Look 'format-followed' "the line says $([Sound]::RateAndBits($id))" $part
        $r, $b = $first -split '/'
        Note "and back: $([Sound]::SetFormat($id, [int]$r, [int]$b))"
        Start-Sleep -Milliseconds 1200
    }

    # ---- exclusive mode: the switch at the right end. A program that takes the device silences the others
    Stop-Tones
    # record.exe takes no default device for itself, so another one is the default while it tries.
    function Take-It {
        [Sound]::SetDefault($elsewhere); Start-Sleep -Milliseconds 500
        $said = (@(& "$Bin\record.exe" exclusive $id.Substring($id.LastIndexOf('{') + 1, 8) 1 2>&1) -join ' / ')
        [Sound]::SetDefault($id); Start-Sleep -Milliseconds 700
        $said
    }
    # A replay buffer that records the device is in its way as little as any other program.
    $could = [Sound]::TakeAlone($id)
    $took = Take-It
    Note "before: 0x0 is taken: $could; record.exe: $took"
    function Click-Switch { Click-At (100 + 344 - 14 - 20) $y; Start-Sleep -Milliseconds 800 }
    Click-Switch
    Check 'switched off: both boxes of Windows are empty' ([Sound]::ExclusiveBoxes($id) -eq '0 0') ([Sound]::ExclusiveBoxes($id))
    Check 'and no program can take the device (0x8889000E)' ([Sound]::TakeAlone($id) -eq '0x8889000E') ([Sound]::TakeAlone($id))
    $now = Take-It
    Check 'record.exe cannot either' ($now -match '8889000E') $now
    [Desk]::MoveTo(900, 900); Start-Sleep -Milliseconds 400
    Look 'format-not-exclusive' 'the switch is off, and there is no notice'
    $now = Get-Offered
    Check 'the device still says which formats it takes' ("$now" -eq "$offered") "$now"
    Click-Switch
    Check 'switched on: both boxes are ticked' ([Sound]::ExclusiveBoxes($id) -eq '1 1') ([Sound]::ExclusiveBoxes($id))
    Check 'and taking the device comes to what it did before' ([Sound]::TakeAlone($id) -eq $could) "$([Sound]::TakeAlone($id)), before $could"
    $now = Take-It
    Check 'so it does for record.exe' ($now -eq $took) $now
    $tone = Start-Tone 'music' '--seconds 60 --hz 500 --db -55 --follow'
    Check-Sound 'after others had the device for themselves:'

    $null = Hide-Overlay
    # What the replay buffer says is so: 0x8889000A, somebody has the device for himself; 0x88890004, it was gone for a moment,
    # as on Windows 11 whenever its format changes. That it goes on recording has been checked after each change.
    $bad = @((Get-NewLog) -split "`n" | Where-Object { $_ -match 'fail|could not|cannot|0x8' -and $_ -notmatch 'not recording \(0x888900(0A|04)\)' })
    Check 'nothing in the log is a failure' (-not $bad) ($bad -join ' / ')
    Check 'SoundHUD is still the same process' ((Get-Process soundhud).Id -eq $soundhud.Id) ''
} catch {
    Check "the script came to its end: $_ at line $($_.InvocationInfo.ScriptLineNumber)" $false ''
} finally {
    Stop-Tones
    if ($first -match '^\d+/\d+$' -and [Sound]::RateAndBits($id) -ne $first) { $r, $b = $first -split '/'; Note "put back: $([Sound]::SetFormat($id, [int]$r, [int]$b))" }
    [IO.File]::WriteAllText("$Out\log.txt", (Read-Shared "$SoundHUDData\soundhud.log"))
    Say "$script:wrong wrong"
}
