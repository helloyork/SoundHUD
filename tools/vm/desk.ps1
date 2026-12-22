# For checks in a virtual machine: real keys and the real mouse, pictures of the composed screen, and the state
# of devices and volumes read from Core Audio without any of SoundHUD's code. Dot-source it:
#
#   . "$PSScriptRoot\desk.ps1" -Bin <folder with the programs> -Out <folder for pictures and results>
#
# It needs rail.ps1 from the folder above this one: in the same place, or next to it where only this folder was copied.
#
# It presses keys, moves the mouse, switches devices and changes volumes of the machine it runs on. NEVER on a computer
# that somebody is using: it refuses to load anywhere but in a virtual machine.
#
# Everything here belongs to the desktop in use, so run the checks as the signed-in user, in their session.
#
# SoundHUD elevated, as the installed one runs: run the check elevated (a task with the highest run level, the user an
# administrator). The SoundHUD it starts is elevated with it, and its keys and clicks reach windows of every level. The
# programs it puts in front are started as the user's own are, not elevated (Start-Program). Not elevated, the check
# drives a SoundHUD that is not elevated either, and cannot reach an elevated window.
# ASCII only: Windows PowerShell reads a file without a byte order mark in the code page of the machine.
param(
    [Parameter(Mandatory)][string]$Bin,
    [Parameter(Mandatory)][string]$Out
)
$model = (Get-CimInstance Win32_ComputerSystem).Model
if ($model -notmatch 'Virtual|VMware|KVM|QEMU') { throw "this is $model, not a virtual machine" }

Add-Type -ReferencedAssemblies System.Drawing -TypeDefinition ([IO.File]::ReadAllText("$PSScriptRoot\desk.cs"))
[Desk]::Aware()
. $(if (Test-Path -LiteralPath "$PSScriptRoot\rail.ps1") { "$PSScriptRoot\rail.ps1" } else { "$PSScriptRoot\..\rail.ps1" })
$VK = @{ Win = 0x5B; Shift = 0xA0; Ctrl = 0xA2; Esc = 0x1B; Enter = 0x0D; I = 0x49; J = 0x4A; K = 0x4B; L = 0x4C; X = 0x58; Z = 0x5A }
$Elevated = [Desk]::Elevation($PID) -match '^elevated'

# ---- what was seen

$null = New-Item -ItemType Directory -Force $Out
$script:resultFile = "$Out\result.txt"
$script:wrong = 0
function Say([string]$line) { [IO.File]::AppendAllText($script:resultFile, "$line`r`n") }
function Check([string]$what, $ok, [string]$saw = '') {
    if (-not $ok) { $script:wrong++ }
    Say ("{0} {1,-5} {2}{3}" -f (Get-Date -Format HH:mm:ss.fff), $(if ($ok) { 'ok' } else { 'WRONG' }), $what, $(if ($saw) { "   [$saw]" }))
}
function Refuse([string]$why) { Check "this cannot run here: $why" $false; Say "$script:wrong wrong"; throw $why }
function Note([string]$what) { Say ("{0} note  {1}" -f (Get-Date -Format HH:mm:ss.fff), $what) }
# A picture for somebody to look at, and what it has to show. $part is x, y, width, height; all of it without.
function Look([string]$name, [string]$shows, [int[]]$part = @(0, 0, 0, 0)) {
    [Desk]::Shot("$Out\$name.png", $part[0], $part[1], $part[2], $part[3])
    Say ("{0} look  {1}.png: {2}" -f (Get-Date -Format HH:mm:ss.fff), $name, $shows)
}
# The same when a notice with this text is on the screen: the log says when it came.
function Look-WhenSaid([string]$name, [string]$said, [string]$shows, [int[]]$part = @(0, 0, 0, 0)) {
    $there = Wait-For {
        $last = @((Read-Shared "$SoundHUDData\soundhud.log") -split "`r?`n" | Where-Object { $_ -match '  notice: ' })[-1]
        $last -match $said -and ((Get-Date) - [datetime]$last.Substring(0, 23)).TotalSeconds -lt 3
    } 5000
    if (-not $there) { Note "there was no notice with '$said'" }
    Start-Sleep -Milliseconds 350
    Look $name $shows $part
}
function Wait-For([scriptblock]$what, [int]$ms = 4000) {
    $clock = [Diagnostics.Stopwatch]::StartNew()
    while ($clock.ElapsedMilliseconds -lt $ms) { if (& $what) { return $true }; Start-Sleep -Milliseconds 40 }
    [bool](& $what)
}

# ---- SoundHUD, started as a user starts it: its data in the profile

$SoundHUDData = "$env:LOCALAPPDATA\SoundHUD"
$script:logRead = 0
function Read-Shared([string]$path) {
    if (-not (Test-Path -LiteralPath $path)) { return '' }
    $file = [IO.File]::Open($path, 'Open', 'Read', 'ReadWrite, Delete')
    $reader = New-Object IO.StreamReader($file, [Text.Encoding]::UTF8)
    try { $reader.ReadToEnd() } finally { $reader.Close() }
}
# The lines of the log that are new since the last time.
function Get-NewLog {
    $lines = @((Read-Shared "$SoundHUDData\soundhud.log") -split "`r?`n" | Where-Object { $_ })
    $new = @($lines | Select-Object -Skip $script:logRead)
    $script:logRead = $lines.Count
    $new -join "`n"
}
function Find-SoundHUD {
    $script:soundhud = Get-Process soundhud -ErrorAction SilentlyContinue | Select-Object -First 1
    $script:hostWindow = if ($script:soundhud) { @([Desk]::Windows($script:soundhud.Id, 'SoundHUD.Host'))[0] }
    [bool]$script:hostWindow
}
# With arguments only for what has to be seen from inside, such as --check-keys.
function Start-SoundHUD([string]$arguments = '') {
    $more = if ($arguments) { @{ ArgumentList = $arguments } } else { @{} }
    Start-Process "$Bin\soundhud.exe" -WorkingDirectory $env:USERPROFILE @more
    if (-not (Wait-For { Find-SoundHUD } 15000)) { throw 'SoundHUD did not start' }
    Start-Sleep -Milliseconds 1000
    Note "SoundHUD runs, $([Desk]::Elevation($script:soundhud.Id))"
}
function Stop-SoundHUD { & "$Bin\soundhud.exe" --quit | Out-Null; Wait-For { -not (Get-Process soundhud -ErrorAction SilentlyContinue) } 8000 }
# Before SoundHUD starts: the panels that are open, and where each is, as x, y, width, height in pixels of this screen. With
# $waveform, which is the same, there is one waveform too.
function Set-Panels([string[]]$open, [hashtable]$places, [int]$width = 1920, [int]$height = 1080, [int]$dpi = 96, [int[]]$waveform = @()) {
    $null = New-Item -ItemType Directory -Force $SoundHUDData
    $panels = @(foreach ($id in $places.Keys) { $p = $places[$id]; @{ id = $id; x = $p[0]; y = $p[1]; w = $p[2]; h = $p[3]; collapsed = $false } })
    $state = @{ overlay = @{ open = @($open); places = @(@{ width = $width; height = $height; dpi = $dpi; panels = $panels }) } }
    if ($waveform) {
        $w = $waveform
        $state.widgets = @{ hidden = $false; all = @(@{ id = 1; type = 'waveform' }); arrangements = @(@{ monitors = @(@{ x = 0; y = 0; width = $width; height = $height; dpi = $dpi }); places = @(@{ id = 1; monitor = 0; x = $w[0]; y = $w[1]; w = $w[2]; h = $w[3] }) }) }
    }
    [IO.File]::WriteAllText("$SoundHUDData\state.json", ($state | ConvertTo-Json -Depth 8))
}
# The overlay has the class of the notices too, but not their size.
function Get-Overlay {
    if (-not $script:soundhud) { return }
    @([Desk]::Windows($script:soundhud.Id, 'SoundHUD.Ui') | Where-Object { [Desk]::IsWindowVisible($_) -and [Desk]::Height($_) -ge 700 })[0]
}
function Test-Overlay { [bool](Get-Overlay) }
function Test-Wheel { [bool]@([Desk]::Windows($script:soundhud.Id, '') | Where-Object { [Desk]::ClassOf($_) -match 'Wheel' -and [Desk]::IsWindowVisible($_) }) }

# ---- the hotkeys, as fingers press them

function Hold-Wheel { foreach ($k in 'Win', 'Shift', 'Z') { [Desk]::Down($VK[$k]); Start-Sleep -Milliseconds 25 }; $null = Wait-For { Test-Wheel } 2000; Start-Sleep -Milliseconds 250 }
function Release-Wheel { foreach ($k in 'Z', 'Shift', 'Win') { [Desk]::Up($VK[$k]); Start-Sleep -Milliseconds 25 } }
# Sectors by the keys under the right hand: 0 is up, then clockwise.
$Directions = @('I', 'IL', 'L', 'LK', 'K', 'KJ', 'J', 'JI')
function Steer([int]$sector) {
    $keys = $Directions[$sector].ToCharArray() | ForEach-Object { $VK["$_"] }
    foreach ($k in $keys) { [Desk]::Down($k); Start-Sleep -Milliseconds 25 }
    foreach ($k in $keys) { [Desk]::Up($k); Start-Sleep -Milliseconds 25 }
    Start-Sleep -Milliseconds 120
}
function Use-Sector([int]$sector) { Hold-Wheel; Steer $sector; Release-Wheel; Start-Sleep -Milliseconds 300 }
function Press-Overlay { [Desk]::Down($VK.Win); [Desk]::Down($VK.Shift); Start-Sleep -Milliseconds 25; [Desk]::Tap($VK.X); [Desk]::Up($VK.Shift); [Desk]::Up($VK.Win) }
function Show-Overlay { if (-not (Test-Overlay)) { Press-Overlay }; $seen = Wait-For { Test-Overlay } 3000; Start-Sleep -Milliseconds 600; $seen }
function Hide-Overlay { if (Test-Overlay) { [Desk]::Tap($VK.Esc) }; $gone = Wait-For { -not (Test-Overlay) } 3000; Start-Sleep -Milliseconds 200; $gone }
function Click-At([int]$x, [int]$y) { [Desk]::MoveTo($x, $y); Start-Sleep -Milliseconds 120; [Desk]::Button($true); Start-Sleep -Milliseconds 50; [Desk]::Button($false); Start-Sleep -Milliseconds 150 }
function Get-KeysDown { (@($VK.Keys | Where-Object { [Desk]::Held($VK[$_]) }) | Sort-Object) -join ' ' }

# ---- programs that make a sound: tone.exe under other names, -60 dBFS unless told otherwise

$Tones = "$Out\tones"
function Start-Tone([string]$name, [string]$arguments) {
    $null = New-Item -ItemType Directory -Force $Tones
    if (-not (Test-Path "$Tones\$name.exe")) { Copy-Item "$Bin\tone.exe" "$Tones\$name.exe" }
    Start-Process "$Tones\$name.exe" $arguments -PassThru -WindowStyle Hidden -RedirectStandardOutput "$Out\$name.out" -RedirectStandardError "$Out\$name.err"
}
function Stop-Tones { Get-Process | Where-Object { $_.Path -like "$Tones\*" } | Stop-Process -Force -ErrorAction SilentlyContinue }
# A program with a window, a text box and, with --hz, a sound (program.cs), in front when this returns. Its text is in
# $Out\<name>.txt. Another $source is another program that says there that it is up: page.cs fills the screen.
function Start-Program([string]$name, [string]$arguments = '', [string]$source = 'program.cs') {
    $null = New-Item -ItemType Directory -Force $Tones
    if (-not (Test-Path "$Tones\$name.exe")) {
        Add-Type -TypeDefinition ([IO.File]::ReadAllText("$PSScriptRoot\$source")) -ReferencedAssemblies System.Windows.Forms, System.Drawing -OutputAssembly "$Tones\$name.exe" -OutputType WindowsApplication
    }
    Remove-Item "$Out\$name.txt" -ErrorAction SilentlyContinue
    $line = "--text `"$Out\$name.txt`" $arguments"
    $p = if ($Elevated) { Start-AsUser "$Tones\$name.exe" $line } else { Start-Process "$Tones\$name.exe" $line -PassThru }
    $null = Wait-For { Test-Path "$Out\$name.txt" } 15000
    $p.Refresh()
    Set-Front $p.MainWindowHandle
    $p
}
# From an elevated check, a program as the user starts it, not elevated: through Task Scheduler, with the lowest run
# level. The task stays; the machine is thrown away afterwards.
function Start-AsUser([string]$file, [string]$arguments) {
    $task = 'SoundHUDCheck-' + [guid]::NewGuid().ToString('N').Substring(0, 8)
    $action = New-ScheduledTaskAction -Execute $file -Argument $arguments
    $principal = New-ScheduledTaskPrincipal -UserId "$env:USERDOMAIN\$env:USERNAME" -LogonType Interactive -RunLevel Limited
    Register-ScheduledTask -TaskName $task -Action $action -Principal $principal -Force | Out-Null
    $before = @(Get-Process | Where-Object { $_.Path -eq $file } | ForEach-Object { $_.Id })
    Start-ScheduledTask -TaskName $task
    $new = { @(Get-Process | Where-Object { $_.Path -eq $file -and $before -notcontains $_.Id })[0] }
    $null = Wait-For { & $new } 15000
    $p = & $new
    if (-not $p) { throw "$file did not start as the user" }
    Note "$(Split-Path $file -Leaf) runs as the user, $([Desk]::Elevation($p.Id))"
    $p
}
# Puts a window in front the way a person does, with a click on its title bar. Windows lets no program do it unasked.
function Set-Front([IntPtr]$window) {
    $at = [Desk]::RectOf($window)
    Click-At ($at[0] + 200) ($at[1] + 14)
    $null = Wait-For { [Desk]::GetForegroundWindow() -eq $window } 2000
}
function Get-Typed([string]$name) { Start-Sleep -Milliseconds 200; Read-Shared "$Out\$name.txt" }
function Get-Front { $w = [Desk]::GetForegroundWindow(); "$((Get-Process -Id ([Desk]::PidOf($w)) -ErrorAction SilentlyContinue).Name) / $([Desk]::ClassOf($w)) / $([Desk]::TitleOf($w))" }

# What Windows says is playing: "Playing | title | artist | app" for each player, read without SoundHUD's code.
$script:asTask = $null
function Get-Media {
    if (-not $script:asTask) {
        Add-Type -AssemblyName System.Runtime.WindowsRuntime
        $script:asTask = [WindowsRuntimeSystemExtensions].GetMethods() | Where-Object { $_.Name -eq 'AsTask' -and $_.GetParameters().Count -eq 1 -and $_.GetParameters()[0].ParameterType.Name -eq 'IAsyncOperation`1' } | Select-Object -First 1
        $null = [Windows.Media.Control.GlobalSystemMediaTransportControlsSessionManager, Windows.Media.Control, ContentType = WindowsRuntime]
    }
    function Get-Result($operation, $type) { $t = $script:asTask.MakeGenericMethod($type).Invoke($null, @($operation)); $null = $t.Wait(5000); $t.Result }
    $all = Get-Result ([Windows.Media.Control.GlobalSystemMediaTransportControlsSessionManager]::RequestAsync()) ([Windows.Media.Control.GlobalSystemMediaTransportControlsSessionManager])
    @(foreach ($s in $all.GetSessions()) {
        $p = Get-Result ($s.TryGetMediaPropertiesAsync()) ([Windows.Media.Control.GlobalSystemMediaTransportControlsSessionMediaProperties])
        "$($s.GetPlaybackInfo().PlaybackStatus) | $($p.Title) | $($p.Artist) | $($s.SourceAppUserModelId)"
    }) -join ' ; '
}

# "1.000", "0.400 MUTED" or "gone", from sessions.exe, which reads them without SoundHUD's code.
function Get-Session([int[]]$ids) {
    $rows = @(& "$Bin\sessions.exe" | Where-Object { $_ -match 'pid (\d+) ' -and $ids -contains [int]$Matches[1] })
    if (-not $rows) { return 'gone' }
    ($rows | ForEach-Object { [regex]::Match($_, 'volume (\S+)').Groups[1].Value + $(if ($_ -match 'MUTED') { ' MUTED' }) } | Sort-Object -Unique) -join ' / '
}

# A UAC prompt. Always from a program that is not elevated: one that is does not have to ask. Whether it came.
function Show-Prompt {
    $line = '-NoProfile -WindowStyle Hidden -Command "Start-Process cmd.exe /c -Verb RunAs"'
    if ($Elevated) { $null = Start-AsUser "$PSHOME\powershell.exe" $line } else { Start-Process powershell.exe $line -WindowStyle Hidden }
    Wait-For { Get-Process consent -ErrorAction SilentlyContinue } 15000
}
# What somebody outside has to do (outside.ps1): uac, an answer to the prompt, or locked, signing in again. Whether it is done.
function Wait-Outside([string]$what, [int]$seconds = 120) {
    $name = @{ uac = 'consent'; locked = 'LogonUI' }[$what]
    [IO.File]::WriteAllText("$Out\$what.txt", 'let go of the keys there first')
    $done = Wait-For { -not (Get-Process $name -ErrorAction SilentlyContinue) } ($seconds * 1000)
    Remove-Item "$Out\$what.txt" -ErrorAction SilentlyContinue
    Start-Sleep -Milliseconds 1500
    $done
}

# The end of the session: signs out, or restarts the machine.
function Leave-Session([switch]$Restart) {
    if ($Restart) { shutdown /r /t 0 } else { shutdown /l }
    Start-Sleep -Seconds 90
    throw 'the session did not end'
}

# ---- what needs an administrator is asked of admin.ps1

$AskFolder = 'C:\Users\Public\soundhud-ask'
function Ask-Admin([string]$what, [int]$seconds = 60) {
    $name = "$AskFolder\" + [guid]::NewGuid().ToString('N')
    [IO.File]::WriteAllText("$name.tmp", $what)
    Move-Item "$name.tmp" "$name.ask"
    if (-not (Wait-For { Test-Path "$name.answer" } ($seconds * 1000))) { throw "nobody answered to: $what" }
    (Get-Content "$name.answer" -Raw).Trim()
}
