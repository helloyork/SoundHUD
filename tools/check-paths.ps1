# Checks the panel Audio paths on the real sound stack, beside somebody who is listening to this computer.
#
#   tools\check-paths.ps1 -Work D:\tmp\soundhud-paths [-First <part of an output's name or id>] [-Second ...] [-Language en|zh-CN]
#
# Two copies of tone.exe play at -60 dBFS on two output devices, neither of them the default one, and record.exe records
# "Steam Streaming Microphone", the virtual one that Steam installs, which is the only microphone this SoundHUD knows. SoundHUD
# runs on a hidden desktop with its own data folder and sees no programs but these. The panel is clicked: one of the two gets an
# output device of its own, and follows the default again at the end. Nothing else is changed.
#
# Without -First and -Second: that virtual microphone's output, and the digital one, or else "Steam Streaming Speakers", which
# nobody hears either. Look first whether somebody plays on them (sessions.exe). Takes a minute and a half. Prints a line for each step and ends with the number of those that went
# wrong. What the panel looks like is in <Work>\*.png, with the step that each has to show. A Bluetooth headset is not a
# part of this: what one is mixed in is in SoundHUD's log ("bluetooth:") whenever the panel is open with one connected. ASCII
# only, see check-microphone.ps1.
param(
    [Parameter(Mandatory)][string]$Work,
    [string]$Bin = '',  # build\x64\bin\Release of this checkout
    [string]$First = '', [string]$Second = '', [string]$Microphone = '',
    [ValidateSet('en', 'zh-CN')][string]$Language = 'en',
    [switch]$Inner
)
$ErrorActionPreference = 'Stop'
if (-not $Bin) { $Bin = Join-Path $PSScriptRoot '..\build\x64\bin\Release' }
$Bin = (Resolve-Path -LiteralPath $Bin).Path
. "$PSScriptRoot\sound-watch.ps1"
$heard = Get-Sound
$programs = "$Work\programs"; $data = "$Work\data"

# In the order the panel lists them in: "name | short: .. | form | default for: .. | id".
function Get-Outputs { @(& "$Bin\probe.exe" outputs | Where-Object { $_ -match '\{0\.0\.0' }) }

if (-not $Inner) {
    $null = New-Item -ItemType Directory -Force $programs, $data
    $Work = (Resolve-Path -LiteralPath $Work).Path; $programs = "$Work\programs"; $data = "$Work\data"
    $outputs = Get-Outputs
    if (-not $First) { $First = (@($outputs | Where-Object { $_ -match '\(Steam Streaming Microphone\)' })[0] -split ' \| ')[-1] }
    if (-not $Second) { $Second = (@(@($outputs | Where-Object { $_ -match '\| digital \|' }) + @($outputs | Where-Object { $_ -match '\(Steam Streaming Speakers\)' }))[0] -split ' \| ')[-1] }
    if (-not $Microphone) { $Microphone = (@(& "$Bin\probe.exe" inputs | Where-Object { $_ -match '\(Steam Streaming Microphone\)' })[0] -split ' \| ')[-1] }
    # By name, too; from here on by id.
    $First, $Second = foreach ($part in $First, $Second) { (@($outputs | Where-Object { $part -and $_.Contains($part) })[0] -split ' \| ')[-1] }
    if (-not $First -or -not $Second -or -not $Microphone) { throw 'a device is missing: name two outputs with -First and -Second' }
    foreach ($d in $outputs) { if ($d -match 'default for: \w' -and ($d -like "*$First*" -or $d -like "*$Second*")) { throw "one of them is a default device: $d" } }
    foreach ($old in 'result.txt', 'data\state.json', 'data\soundhud.log') { if (Test-Path "$Work\$old") { Remove-Item "$Work\$old" } }
    foreach ($name in 'music', 'game') { Copy-Item "$Bin\tone.exe" "$programs\$name.exe" -Force }
    Copy-Item "$Bin\record.exe" "$programs\record.exe" -Force
    & "$PSScriptRoot\run-hidden.ps1" -Exe powershell.exe -Seconds 240 -WorkingDirectory $Work `
        -Arguments "-NoProfile -ExecutionPolicy Bypass -File `"$PSCommandPath`" -Work `"$Work`" -Bin `"$Bin`" -First `"$First`" -Second `"$Second`" -Microphone `"$Microphone`" -Language $Language -Inner"
    if (Test-Path "$Work\result.txt") { Get-Content -LiteralPath "$Work\result.txt" -Encoding utf8 } else { 'WRONG the part on the hidden desktop has not begun' }
    Show-Sound $heard
    return
}

# ---------------------------------------------------------------- on the hidden desktop

Add-Type -ReferencedAssemblies System.Drawing -TypeDefinition ([IO.File]::ReadAllText("$PSScriptRoot\vm\desk.cs"))
Add-Type -ReferencedAssemblies System.Drawing -TypeDefinition @'
using System;
using System.Drawing;
using System.Runtime.InteropServices;
public static class Picture {
    [DllImport("user32")] static extern bool PrintWindow(IntPtr h, IntPtr dc, uint flags);
    [DllImport("kernel32")] static extern bool QueryProcessCycleTime(IntPtr process, out ulong cycles);
    public static double Cycles(IntPtr process) { ulong n; QueryProcessCycleTime(process, out n); return n; }
    public static void Save(IntPtr h, int w, int high, int x, int y, int cw, int ch, string path) {
        using (var all = new Bitmap(w, high, System.Drawing.Imaging.PixelFormat.Format32bppRgb)) {
            using (var g = Graphics.FromImage(all)) { IntPtr dc = g.GetHdc(); PrintWindow(h, dc, 2); g.ReleaseHdc(dc); }
            using (var part = all.Clone(new Rectangle(x, y, cw, ch), all.PixelFormat)) part.Save(path);
        }
    }
}
'@
[Desk]::Aware()
$script:wrong = 0
$script:mine = @()
function Say([string]$line) { Add-Content -LiteralPath "$Work\result.txt" -Value $line -Encoding utf8 }
function Check([string]$what, $ok, [string]$saw = '') {
    Assert-Sound $heard
    if (-not $ok) { $script:wrong++ }
    Say ("{0,-5} {1}{2}" -f $(if ($ok) { 'ok' } else { 'WRONG' }), $what, $(if ($saw) { "   [$saw]" }))
}
function Wait-For([scriptblock]$what, [int]$ms = 5000) {
    $clock = [Diagnostics.Stopwatch]::StartNew()
    while (-not (& $what)) { if ($clock.ElapsedMilliseconds -gt $ms) { return $false }; Start-Sleep -Milliseconds 50 }
    $true
}
function Start-Mine([string]$name, [string]$arguments) {
    $p = Start-Process "$programs\$name.exe" $arguments -PassThru -WindowStyle Hidden -RedirectStandardOutput "$Work\$name.txt"
    $null = $p.Handle
    $script:mine += $p
    $p
}
function End-Mine([Diagnostics.Process]$p) { if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue; $null = $p.WaitForExit(3000) } }
function Overlay { @([Desk]::Windows($script:soundhud.Id, 'SoundHUD.Ui') | Where-Object { [Desk]::Height($_) -ge 1080 })[0] }
function Seen { $h = Overlay; $h -and [Desk]::IsWindowVisible($h) }
function Toggle { $null = [Desk]::PostMessageW($script:main, 0x8000 + 10, [IntPtr]5, [IntPtr]::Zero); Start-Sleep -Milliseconds 800 }
function Click([int]$x, [int]$y) {
    $h = Overlay; $at = [IntPtr](($y -shl 16) -bor $x)
    foreach ($m in @(0x200, 0), @(0x201, 1), @(0x202, 0)) { $null = [Desk]::PostMessageW($h, $m[0], [IntPtr]$m[1], $at) }
    Start-Sleep -Milliseconds 500
}
# The panel stands here.
$px = 100; $py = 40; $pw = 460; $ph = 360
function Shot([string]$name, [string]$shows) {
    Start-Sleep -Milliseconds 500
    [Picture]::Save((Overlay), 1920, 1080, $px, $py, $pw, $ph, "$Work\$name.png")
    Say "look  $name.png must show: $shows"
}
$outputs = Get-Outputs
function Place-Of([string]$id) { for ($i = 0; $i -lt $outputs.Count; ++$i) { if ($outputs[$i] -like "*$id*") { return $i } }; -1 }
# The panel shows the two devices and the default one in their usual order, 56 apart, and an app level with the device it plays
# on. The app on this device, and then the entry of its list for `id`, or for the default.
$usual = (0..($outputs.Count - 1) | Where-Object { $outputs[$_] -match 'default for: .*multimedia' })[0]
function Choose([string]$on, [string]$id) {
    $above = @(@($usual, (Place-Of $First), (Place-Of $Second)) | Where-Object { $_ -lt (Place-Of $on) }).Count
    $y = $py + 40 + 24 + 56 * $above - 17
    Click ($px + 90) ($y + 17)
    $entry = if ($id) { 1 + (Place-Of $id) } else { 0 }
    Click ($px + 90) ($y + 34 + 5 + 5 + 34 * $entry + 17)
}
function Route-Of([Diagnostics.Process]$p) { (@(& "$Bin\sessions.exe" --routes) | Where-Object { $_ -match "\b$($p.Id)\b" }) -join ' ' }

$perMs = & { $c = Get-Process -Id $PID; $a = [Picture]::Cycles($c.Handle); $s = [Diagnostics.Stopwatch]::StartNew(); while ($s.ElapsedMilliseconds -lt 200) { }; ([Picture]::Cycles($c.Handle) - $a) / 200 }
function Cost([string]$when) {
    $p = Get-Process -Id $script:soundhud.Id
    $null = $p.Handle
    $cycles = [Picture]::Cycles($p.Handle); $handles = $p.HandleCount
    Start-Sleep -Seconds 10
    $p.Refresh()
    $ms = ([Picture]::Cycles($p.Handle) - $cycles) / $perMs
    Say ("cost  {0}: {1:0.0} ms in 10 s, {2} threads, {3} handles ({4:+0;-0;0})" -f $when, $ms, $p.Threads.Count, $p.HandleCount, ($p.HandleCount - $handles))
    $ms
}

try {
    Set-Content -LiteralPath "$data\settings.json" -Encoding ascii -Value ('{ "language": "' + $Language + '" }')
    Set-Content -LiteralPath "$data\state.json" -Encoding ascii -Value ('{ "overlay": { "open": ["paths"], "places": [ { "width": 1920, "height": 1080, "dpi": 96, "panels": [' +
        " { `"id`": `"paths`", `"x`": $px, `"y`": $py, `"w`": $pw, `"h`": $ph, `"collapsed`": false } ] } ] } }")
    $script:soundhud = Start-Guarded "$Bin\soundhud.exe" "--data `"$data`" --sessions-under `"$programs`" --microphone $Microphone --screen 1920x1080@96" "$data\soundhud.log"
    if (-not (Wait-For { $script:main = @([Desk]::Windows($script:soundhud.Id, 'SoundHUD.Host'))[0]; $script:main } 8000)) { throw 'SoundHUD did not start' }
    Start-Sleep -Milliseconds 800
    $unseen = Cost 'open, and never seen yet'
    Toggle
    Check 'the overlay comes up with the panel' (Seen)
    Shot '1-nothing' 'a short phrase, or the virtual microphone by itself'

    $music = Start-Mine 'music' "--device $Second --seconds 200 --db -60"
    $game = Start-Mine 'game' "--device $First --seconds 200 --db -60 --hz 300"
    Start-Sleep -Milliseconds 1500
    Shot '2-two' "music and game, each with a line in the accent colour to a device of its own; the default device outlined in the accent colour, without a line"
    $seen = Cost 'seen, while both play'
    Check 'nothing polls' ($seen -lt 60) ('{0:0.0} ms' -f $seen)

    $recorder = Start-Mine 'record' "file input:$Microphone 60 `"$Work\recorded.wav`""
    Start-Sleep -Milliseconds 1500
    Check 'record is recording' ((@(& "$Bin\probe.exe" inputs) -join ' ') -match "pid $($recorder.Id)\b")
    Shot '3-recording' 'below a thin line, record with an arrow that comes from the virtual microphone'
    End-Mine $recorder
    Remove-Item "$Work\recorded.wav" -ErrorAction SilentlyContinue
    Shot '4-recorded' 'the same without record'

    Check 'music follows the default' ((Route-Of $music) -match 'default') (Route-Of $music)
    Choose $Second $First
    Check 'a click gives music a device of its own' (Wait-For { (Route-Of $music) -like "*$First*" }) (Route-Of $music)
    Check 'and game none' ((Route-Of $game) -match 'default') (Route-Of $game)
    Shot '5-own' 'the sign of the device at the right end of music'
    Choose $Second ''
    Check 'and the first entry takes it away' (Wait-For { (Route-Of $music) -match 'default' }) (Route-Of $music)

    End-Mine $music
    $music = Start-Mine 'music' "--device $First --seconds 100 --db -60"
    Start-Sleep -Milliseconds 1500
    Shot '6-moved' 'music and game, both on the same device'
    End-Mine $music; End-Mine $game
    Shot '7-gone' 'as 1'
    $null = Cost 'seen, and nobody plays'
    Toggle
    Check 'the overlay is away' (-not (Seen))
    $away = Cost 'put away, the panel still open'
    Check 'nothing runs while it is not seen' ($away -lt 3) ('{0:0.0} ms' -f $away)
    foreach ($i in 1..20) { Toggle; Toggle }
    $null = Cost 'after twenty more times'
} catch {
    Say "WRONG it stopped here: $_ (line $($_.InvocationInfo.ScriptLineNumber))"
    $script:wrong++
} finally {
    if ($script:soundhud -and -not $script:soundhud.HasExited) {
        $null = [Desk]::PostMessageW($script:main, 0x10, [IntPtr]::Zero, [IntPtr]::Zero)
        if (-not $script:soundhud.WaitForExit(8000)) { Stop-Process -Id $script:soundhud.Id -Force -ErrorAction SilentlyContinue }
    }
    # Windows keeps the device by the program, also when it has ended in the middle of this.
    foreach ($p in $script:mine) {
        if (-not $p.HasExited -and $p.ProcessName -eq 'music' -and (Route-Of $p) -notmatch 'default') { $null = & "$Bin\sessions.exe" --under $programs --route $p.Id default }
        End-Mine $p
    }
    Say "`n$script:wrong wrong"
}
