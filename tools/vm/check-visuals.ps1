# The widgets that show what is playing, the output device and sounds, on the real desktop: a player with and without a cover,
# paused and gone; another default device, its volume and mute; a tone in the spectrum, the oscilloscope and the level meter.
# For a virtual machine with a screen of 1920x1080 and two outputs or more (see desk.ps1). Two minutes.
#
#   check-visuals.ps1 -Bin <programs> -Out <folder> [-Loud -60]
#
# -Loud is how loud the tone is, at most -50. The default device, its volume and its mute are afterwards what they were.
# ASCII only: Windows PowerShell reads a file without a byte order mark in the code page of the machine.
param([Parameter(Mandatory)][string]$Bin, [Parameter(Mandatory)][string]$Out, [ValidateRange(-65, -50)][int]$Loud = -60)
. "$PSScriptRoot\desk.ps1" -Bin $Bin -Out $Out

# Where the widgets are, one below the other: x, y, width, height. Behind them all is black, so that a picture of one depends on
# nothing but the widget.
$at = [ordered]@{ media = 80, 60, 300, 72; output = 80, 160, 240, 56; spectrum = 80, 250, 320, 120; scope = 80, 400, 320, 120; meter = 80, 550, 320, 56 }
$sectors = 'media.play_pause', 'none', 'none', 'none', 'widgets', 'none', 'none', 'none'  # Steer knows a wheel of eight
$titles = @('SoundHUD widget', ('SoundHUD ' + [char]0x6302 + [char]0x4EF6))
function Test-Shown([string]$kind) {
    $there = @([Desk]::Windows($script:soundhud.Id, 'SoundHUD.Ui') | Where-Object { $titles -contains [Desk]::TitleOf($_) -and [Desk]::IsWindowVisible($_) -and ([Desk]::RectOf($_) -join ' ') -eq ($at[$kind] -join ' ') })
    $there.Count -eq 1
}
function Get-Print([string]$kind) { $r = $at[$kind]; [Desk]::Print($r[0], $r[1], $r[2], $r[3]) }
# What it looks like once that has stayed the same for half a second.
function Get-Settled([string]$kind) {
    $last = Get-Print $kind
    for ($i = 0; $i -lt 16; ++$i) { Start-Sleep -Milliseconds 500; $now = Get-Print $kind; if ($now -eq $last) { break }; $last = $now }
    $now
}
function Look-At([string]$name, [string]$kind, [string]$shows) { Look $name $shows $at[$kind] }
# The player and its id have the same name: Windows 11 lists a player by the id it gives itself, Windows 10 by its file.
function Start-Player([string]$name, [string]$arguments) {
    $null = New-Item -ItemType Directory -Force $Tones
    Copy-Item "$Bin\player.exe" "$Tones\SoundHUD.Test.$name.exe" -Force
    Start-Process "$Tones\SoundHUD.Test.$name.exe" "--id SoundHUD.Test.$name.exe --log `"$Out\$name.log`" --seconds 90 $arguments" -PassThru -WindowStyle Hidden
}

$devices = @([Sound]::Outputs() | ForEach-Object { ($_ -split '\|')[0] })
$first = [Sound]::Defaults()[0]
$black = $null; $player = $null; $volume = $null
try {
    Note "$([Environment]::OSVersion.Version)"
    foreach ($o in [Sound]::Outputs()) { Note "output $o" }
    $second = @($devices | Where-Object { $_ -ne $first })[0]
    if (-not $second) { throw 'there is one output, and two are needed' }
    $volume = [Sound]::Volume($first); $muted = [Sound]::Muted($first)
    [Sound]::SetMuted($first, $false); [Sound]::SetVolume($first, 0.5)

    if (-not (Stop-SoundHUD)) { throw 'a SoundHUD is still running' }
    $null = New-Item -ItemType Directory -Force $SoundHUDData
    Remove-Item "$SoundHUDData\soundhud.log" -ErrorAction SilentlyContinue
    [IO.File]::WriteAllText("$SoundHUDData\settings.json", (@{ language = 'en'; wheel = @{ sectors = $sectors } } | ConvertTo-Json -Depth 4))
    $one = @{ colour = 'white'; program = "$Tones\music.exe".ToLower(); programName = 'music' }
    $own = @{ media = @{}; output = @{}; spectrum = $one + @{ bars = 32 }; scope = $one; meter = $one }
    $id = 0; $all = @(); $places = @()
    foreach ($kind in $at.Keys) {
        $id++; $r = $at[$kind]
        $all += @{ id = $id; type = $kind; settings = $own[$kind] }
        $places += @{ id = $id; monitor = 0; x = $r[0]; y = $r[1]; w = $r[2]; h = $r[3] }
    }
    $state = @{ overlay = @{ open = @() }; widgets = @{ hidden = $false; all = $all
        arrangements = @(@{ monitors = @(@{ x = 0; y = 0; width = 1920; height = 1080; dpi = 96 }); places = $places }) } }
    [IO.File]::WriteAllText("$SoundHUDData\state.json", ($state | ConvertTo-Json -Depth 8))

    $form = "Add-Type -AssemblyName System.Windows.Forms, System.Drawing; `$f = New-Object Windows.Forms.Form; `$f.FormBorderStyle = 'None'; `$f.StartPosition = 'Manual'; `$f.ShowInTaskbar = `$false; `$f.BackColor = 'Black'; `$f.Location = '60,40'; `$f.Size = '380,600'; `$null = `$f.ShowDialog()"
    $black = Start-Process powershell.exe "-NoProfile -WindowStyle Hidden -Command `"$form`"" -PassThru -WindowStyle Hidden
    Start-Sleep -Milliseconds 2500
    Start-SoundHUD
    Start-Sleep -Milliseconds 1500

    # ---- what is playing
    $quiet = Wait-For { -not (@('media', 'spectrum', 'scope', 'meter') | Where-Object { Test-Shown $_ }) } 12000
    Check 'without a player and without a sound only the output device is there' ($quiet -and (Test-Shown 'output'))
    $player = Start-Player 'A' '--title "The first piece" --artist "Somebody" --duration 100000 --position 20000'
    Check 'a player begins: the widget comes' (Wait-For { Test-Shown 'media' } 8000) (Get-Media)
    Start-Sleep -Milliseconds 1500  # the cover may be later than the words
    Look-At 'visuals-playing' 'media' 'a cover of slanted stripes on the left, The first piece, Somebody, and a bar that is a fifth full'
    $was = Get-Print 'media'
    Check 'the bar goes on' (Wait-For { (Get-Print 'media') -ne $was } 4000)
    Use-Sector 0
    Check 'paused from the wheel' (Wait-For { (Get-Media) -match '^Paused' } 4000) (Get-Media)
    [Desk]::MoveTo(1500, 800)
    $paused = Get-Settled 'media'
    Start-Sleep -Milliseconds 4000
    Check 'the widget stays, and nothing in it moves' ((Test-Shown 'media') -and (Get-Print 'media') -eq $paused)
    Look-At 'visuals-paused' 'media' 'the same, darker'
    Use-Sector 0
    Check 'it plays on, and so does the bar' ((Wait-For { (Get-Media) -match '^Playing' } 4000) -and (Wait-For { (Get-Print 'media') -ne $paused } 4000)) (Get-Media)
    $player | Stop-Process -Force
    Check 'the player exits: the widget goes' (Wait-For { -not (Test-Shown 'media') } 8000) (Get-Media)
    $player = Start-Player 'B' '--title "No cover" --artist "Nobody" --without cover --paused'
    Check 'another one, paused: the widget comes' (Wait-For { Test-Shown 'media' } 8000) (Get-Media)
    Start-Sleep -Milliseconds 1500
    Look-At 'visuals-no-cover' 'media' 'No cover, Nobody, and the icon of the app or a note where the cover was'
    $player | Stop-Process -Force
    Check 'and goes with it' (Wait-For { -not (Test-Shown 'media') } 8000)

    # ---- the output device
    $name = Get-Settled 'output'
    Look-At 'visuals-output' 'output' "the sign and the name of $first"
    [Sound]::SetVolume($first, 0.3)
    Check 'its volume is changed: the widget shows it' (Wait-For { (Get-Print 'output') -ne $name } 2000)
    Start-Sleep -Milliseconds 400
    Look-At 'visuals-output-volume' 'output' 'the same, and a bar that is 30% full'
    Check 'and only for a moment' (Wait-For { (Get-Print 'output') -eq $name } 6000)
    [Sound]::SetMuted($first, $true)
    Start-Sleep -Milliseconds 4000
    $silent = Get-Settled 'output'
    Check 'muted, it looks different as long as it is' ($silent -ne $name)
    Look-At 'visuals-output-muted' 'output' 'the sign is that of a muted device'
    [Sound]::SetMuted($first, $false)
    Check 'and as before afterwards' (Wait-For { (Get-Print 'output') -eq $name } 8000)
    [Sound]::SetDefault($second)
    Check 'another device becomes the default' (Wait-For { [Sound]::Defaults()[0] -eq $second } 4000) ([Sound]::Defaults()[0])
    Start-Sleep -Milliseconds 4000
    $other = Get-Settled 'output'
    Check 'the widget has another name' ($other -ne $name)
    Look-At 'visuals-output-other' 'output' "the sign and the name of $second"
    [Sound]::SetDefault($first)
    Check 'and the first one again when that is back' (Wait-For { (Get-Print 'output') -eq $name } 8000)

    # ---- a tone
    $null = Start-Tone 'music' "--seconds 60 --db $Loud --hz 1000"
    Check 'a sound begins: all three come' (Wait-For { (Test-Shown 'spectrum') -and (Test-Shown 'scope') -and (Test-Shown 'meter') } 8000)
    Start-Sleep -Milliseconds 2500
    Look 'visuals-tone' 'one bar in the spectrum, a sine in the oscilloscope, and two equal bars in the level meter' @(60, 230, 380, 400)
    # 32 bars of 10 pixels from 32 to 16000 Hz, from -70 to 0 dB.
    $r = $at.spectrum
    $tops = [Desk]::Tops($r[0], $r[1], $r[2], $r[3])
    $highest = [int]($tops | Measure-Object -Minimum).Minimum
    $bar = [Math]::Floor([Array]::IndexOf($tops, $highest) / 10)
    $right = [Math]::Floor([Math]::Log(1000 / 32) / [Math]::Log(500) * 32)
    Check 'the highest bar is the one of 1000 Hz' ($highest -lt $r[3] -and $bar -eq $right) "bar $bar of 32, $($r[3] - $highest) pixels high"
    $others = @(for ($x = 0; $x -lt $tops.Count; ++$x) { if ([Math]::Abs($x / 10 - $bar - 0.5) -gt 2) { $tops[$x] } }) | Measure-Object -Minimum
    Check 'and the only one' ($others.Minimum -gt 110) "the others begin at $($others.Minimum) of $($r[3])"
    $r = $at.meter
    foreach ($channel in @('left', 12), @('right', 30)) {
        $level = ([Desk]::Reach($r[0], $r[1] + $channel[1], $r[2]) - 2) / 316 * 70 - 70
        Check "the level meter shows the $($channel[0]) channel" ([Math]::Abs($level - $Loud) -lt 1.5) ('{0:0.0} dB, and it is {1}' -f $level, $Loud)
    }
    $r = $at.scope
    $changed = [Desk]::Changed($r[0], $r[1], $r[2], $r[3], 500)
    Check 'the oscilloscope stands still' ($changed -lt 1) ('{0:0.00} % of the pixels are others after half a second' -f $changed)
    [Sound]::SetDefault($second)
    Start-Sleep -Milliseconds 3000
    Check 'they go on when another device becomes the default' ((Test-Shown 'spectrum') -and (Test-Shown 'scope') -and (Test-Shown 'meter'))
    [Sound]::SetDefault($first)
    Use-Sector 4
    Check 'hidden from the wheel, all are gone' (Wait-For { -not (@($at.Keys) | Where-Object { Test-Shown $_ }) } 3000)
    Use-Sector 4
    Check 'and there again' (Wait-For { (Test-Shown 'output') -and (Test-Shown 'spectrum') -and (Test-Shown 'scope') -and (Test-Shown 'meter') } 5000)
    Stop-Tones
    Check 'in silence they fade away' (Wait-For { -not (@('spectrum', 'scope', 'meter') | Where-Object { Test-Shown $_ }) } 12000)
    Check 'and the output device stays' (Test-Shown 'output')
    Check 'nothing in the log is a failure' ((Get-NewLog) -notmatch 'could not|failed|0x8') ''
    Check 'SoundHUD ends' (Stop-SoundHUD)
} catch {
    Check "the script came to its end: $_ at line $($_.InvocationInfo.ScriptLineNumber)" $false ''
} finally {
    Stop-Tones
    if ($black) { $black | Stop-Process -Force -ErrorAction SilentlyContinue }
    if ($null -ne $volume) { [Sound]::SetDefault($first); [Sound]::SetVolume($first, $volume); [Sound]::SetMuted($first, $muted) }
    [IO.File]::WriteAllText("$Out\log.txt", (Read-Shared "$SoundHUDData\soundhud.log"))
    Say "$script:wrong wrong"
}
