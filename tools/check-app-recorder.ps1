# Checks App recorder on the real sound stack, beside somebody who is listening to this computer.
#
#   tools\check-app-recorder.ps1 -Work D:\tmp\soundhud-recorder [-First <part of an output's name or id>] [-Second ...] [-Language en|zh-CN]
#                                [-Minutes 0]
#
# Two copies of tone.exe play at -60 dBFS, one at 1000 Hz and one at 3000 Hz, on two output devices, neither of them the default
# one. SoundHUD runs on a hidden desktop with its own data folder, sees no programs but these, and only they are recorded, never
# what else plays; the files are in <Work>\files. The only microphone it knows is "Steam Streaming Microphone", the virtual one that
# Steam installs: it carries silence, for a memo beside the recording of the app. Nothing of anybody else's is changed.
#
# Without -First and -Second: the output that belongs to that microphone, and the digital one, or else "Steam Streaming
# Speakers", which nobody hears either. Look first whether somebody plays on them (sessions.exe). Takes four minutes, and as many more as -Minutes says: those are one recording, to see whether
# the memory grows; 300 of them are more than one file can hold (4.3 GB). Prints a line for each step and ends with the number of those that went
# wrong; the pictures in <Work> are named with what they have to show. ASCII only, see check-microphone.ps1.
param(
    [Parameter(Mandatory)][string]$Work,
    [string]$Bin = '',  # build\x64\bin\Release of this checkout
    [string]$First = '', [string]$Second = '', [string]$Microphone = '',
    [ValidateSet('en', 'zh-CN')][string]$Language = 'en',
    [int]$Minutes = 0,
    [switch]$Inner
)
$ErrorActionPreference = 'Stop'
if (-not $Bin) { $Bin = Join-Path $PSScriptRoot '..\build\x64\bin\Release' }
$Bin = (Resolve-Path -LiteralPath $Bin).Path
. "$PSScriptRoot\sound-watch.ps1"
$heard = Get-Sound
$programs = "$Work\programs"; $data = "$Work\data"; $files = "$Work\files"

if (-not $Inner) {
    $null = New-Item -ItemType Directory -Force $programs, $data, $files
    $Work = (Resolve-Path -LiteralPath $Work).Path; $programs = "$Work\programs"; $data = "$Work\data"; $files = "$Work\files"
    $outputs = @(& "$Bin\probe.exe" outputs | Where-Object { $_ -match '\{0\.0\.0' })
    if (-not $First) { $First = (@($outputs | Where-Object { $_ -match '\(Steam Streaming Microphone\)' })[0] -split ' \| ')[-1] }
    if (-not $Second) { $Second = (@(@($outputs | Where-Object { $_ -match '\| digital \|' }) + @($outputs | Where-Object { $_ -match '\(Steam Streaming Speakers\)' }))[0] -split ' \| ')[-1] }
    if (-not $Microphone) { $Microphone = (@(& "$Bin\probe.exe" inputs | Where-Object { $_ -match '\(Steam Streaming Microphone\)' })[0] -split ' \| ')[-1] }
    # By name, too; from here on by id.
    $First, $Second = foreach ($part in $First, $Second) { (@($outputs | Where-Object { $part -and $_.Contains($part) })[0] -split ' \| ')[-1] }
    if (-not $First -or -not $Second -or -not $Microphone) { throw 'a device is missing: name two outputs with -First and -Second' }
    foreach ($d in $outputs) { if ($d -match 'default for: \w' -and ($d -like "*$First*" -or $d -like "*$Second*")) { throw "one of them is a default device: $d" } }
    foreach ($old in 'result.txt', 'data\state.json', 'data\soundhud.log') { if (Test-Path "$Work\$old") { Remove-Item "$Work\$old" } }
    Get-ChildItem $files -Filter *.wav | Remove-Item
    foreach ($name in 'music', 'game') { Copy-Item "$Bin\tone.exe" "$programs\$name.exe" -Force }
    & "$PSScriptRoot\run-hidden.ps1" -Exe powershell.exe -Seconds (420 + 60 * $Minutes) -WorkingDirectory $Work `
        -Arguments "-NoProfile -ExecutionPolicy Bypass -File `"$PSCommandPath`" -Work `"$Work`" -Bin `"$Bin`" -First `"$First`" -Second `"$Second`" -Microphone `"$Microphone`" -Language $Language -Minutes $Minutes -Inner"
    if (Test-Path "$Work\result.txt") { Get-Content -LiteralPath "$Work\result.txt" -Encoding utf8 } else { 'WRONG the part on the hidden desktop has not begun' }
    Show-Sound $heard
    return
}

# ---------------------------------------------------------------- on the hidden desktop

Add-Type -ReferencedAssemblies System.Drawing -TypeDefinition ([IO.File]::ReadAllText("$PSScriptRoot\vm\desk.cs"))
Add-Type -ReferencedAssemblies System.Drawing -TypeDefinition @'
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Runtime.InteropServices;
public static class Recorder {
    [DllImport("user32")] static extern bool PrintWindow(IntPtr h, IntPtr dc, uint flags);
    [DllImport("user32")] static extern bool GetWindowRect(IntPtr h, out RECT r);
    [DllImport("user32")] public static extern IntPtr SendMessageW(IntPtr h, uint m, IntPtr w, IntPtr l);
    [DllImport("kernel32")] static extern bool QueryProcessCycleTime(IntPtr process, out ulong cycles);
    delegate bool Each(IntPtr h, IntPtr l);
    [DllImport("user32")] static extern bool EnumWindows(Each each, IntPtr l);
    [DllImport("user32")] static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
    [DllImport("user32", CharSet = CharSet.Unicode)] static extern int GetClassNameW(IntPtr h, System.Text.StringBuilder s, int n);
    struct RECT { public int left, top, right, bottom; }
    public static double Cycles(IntPtr process) { ulong n; QueryProcessCycleTime(process, out n); return n; }
    public static void Save(IntPtr h, int x, int y, int w, int high, string path) {
        RECT r; GetWindowRect(h, out r);
        if (w == 0) { w = r.right - r.left; high = r.bottom - r.top; }
        using (var all = new Bitmap(r.right - r.left, r.bottom - r.top, System.Drawing.Imaging.PixelFormat.Format32bppRgb)) {
            using (var g = Graphics.FromImage(all)) { IntPtr dc = g.GetHdc(); PrintWindow(h, dc, 2); g.ReleaseHdc(dc); }
            using (var part = all.Clone(new Rectangle(x, y, w, high), all.PixelFormat)) part.Save(path);
        }
    }
    // Any window of the process: whoever is asked whose it is does not mind whether it can be seen.
    public static IntPtr WindowOf(int pid) {
        IntPtr found = IntPtr.Zero;
        EnumWindows((h, l) => {
            uint p; GetWindowThreadProcessId(h, out p);
            var name = new System.Text.StringBuilder(256); GetClassNameW(h, name, 256);
            if (p != pid || name.ToString().Contains("IME")) return true;
            found = h;
            return false;
        }, IntPtr.Zero);
        return found;
    }
}
'@
[Desk]::Aware()
$script:wrong = 0
$script:mine = @()
$sectors = 'none', 'record', 'none', 'none', 'memo', 'none', 'none', 'none'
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
    $p = Start-Process "$programs\$name.exe" "$arguments --window --seconds $(400 + 60 * $Minutes) --db -60" -PassThru -WindowStyle Hidden -RedirectStandardOutput "$Work\$name.txt"
    $null = $p.Handle
    $script:mine += $p
    $p
}
function End-Mine([Diagnostics.Process]$p) { if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue; $null = $p.WaitForExit(3000) } }
function Start-SoundHUD {
    $script:soundhud = Start-Guarded "$Bin\soundhud.exe" "--data `"$data`" --sessions-under `"$programs`" --microphone $Microphone --screen 1920x1080@96" "$data\soundhud.log"
    if (-not (Wait-For { $script:main = @([Desk]::Windows($script:soundhud.Id, 'SoundHUD.Host'))[0]; $script:main } 8000)) { throw 'SoundHUD did not start' }
    Start-Sleep -Milliseconds 800
}
function Overlay { @([Desk]::Windows($script:soundhud.Id, 'SoundHUD.Ui') | Where-Object { [Desk]::Height($_) -ge 1080 })[0] }
function Seen { $h = Overlay; $h -and [Desk]::IsWindowVisible($h) }
function Line { @([Desk]::Windows($script:soundhud.Id, 'SoundHUD.Ui') | Where-Object { [Desk]::TitleOf($_) -eq 'SoundHUD recording' -and [Desk]::IsWindowVisible($_) })[0] }
function Hook([int]$event, [IntPtr]$param = [IntPtr]::Zero, [int]$wait = 400) {
    $null = [Recorder]::SendMessageW($script:main, 0x8000 + 10, [IntPtr]$event, $param)
    if ($wait) { Start-Sleep -Milliseconds $wait }
}
function Toggle { Hook 5 ([IntPtr]::Zero) 900 }
# Opens the wheel over this window and lets go on the sector. What that begins or ends has happened a few milliseconds later.
function Choose([string]$id, [IntPtr]$over = [IntPtr]::Zero) {
    Hook 1 $over 300; Hook 2 ([IntPtr][Array]::IndexOf($sectors, $id)) 0; Hook 3 ([IntPtr]::Zero) 0
}
function Click([int]$x, [int]$y) {
    $h = Overlay; $at = [IntPtr](($y -shl 16) -bor $x)
    foreach ($m in @(0x200, 0), @(0x201, 1), @(0x202, 0)) { $null = [Desk]::PostMessageW($h, $m[0], [IntPtr]$m[1], $at) }
}
$px = 100; $py = 40; $pw = 380; $ph = 300
function Press { Click ($px + 190) ($py + $ph - 76) }  # the big button
function Shot([string]$name, [string]$shows) {
    Start-Sleep -Milliseconds 400
    [Recorder]::Save((Overlay), $px, $py, $pw, $ph, "$Work\$name.png")
    Say "look  $name.png must show: $shows"
}
function Recordings { @(Get-ChildItem $files -Filter *.wav | Sort-Object LastWriteTime) }
# Beside the sound, the length by the size of the file, which is what its header has to say as well.
function Analyse([IO.FileInfo]$file, [string[]]$about) {
    $script:seconds = ($file.Length - 80) / 6 / 48000
    $said = @(& "$Bin\record.exe" analyse $file.FullName @about)
    $script:fine = $LASTEXITCODE -eq 0
    $said -join '; '
}
function Log-Has([string]$what) {
    $f = [IO.File]::Open("$data\soundhud.log", 'Open', 'Read', 'ReadWrite, Delete')
    $r = New-Object IO.StreamReader($f, [Text.Encoding]::UTF8)
    try { $r.ReadToEnd() -match $what } finally { $r.Close() }
}
$perMs = & { $c = Get-Process -Id $PID; $a = [Recorder]::Cycles($c.Handle); $s = [Diagnostics.Stopwatch]::StartNew(); while ($s.ElapsedMilliseconds -lt 200) { }; ([Recorder]::Cycles($c.Handle) - $a) / 200 }
function Cost([string]$when, [int]$for = 10) {
    $p = Get-Process -Id $script:soundhud.Id
    $null = $p.Handle
    $cycles = [Recorder]::Cycles($p.Handle); $handles = $p.HandleCount; $memory = $p.PrivateMemorySize64
    Start-Sleep -Seconds $for
    $p.Refresh()
    $ms = ([Recorder]::Cycles($p.Handle) - $cycles) / $perMs * 10 / $for
    Say ("cost  {0}: {1:0.0} ms in 10 s, {2} threads, {3} handles ({4:+0;-0;0}), {5:0.0} MB ({6:+0.0;-0.0;0})" -f
        $when, $ms, $p.Threads.Count, $p.HandleCount, ($p.HandleCount - $handles), ($p.PrivateMemorySize64 / 1MB), (($p.PrivateMemorySize64 - $memory) / 1MB))
    $ms
}

try {
    Set-Content -LiteralPath "$data\settings.json" -Encoding ascii -Value ("{ `"language`": `"$Language`", `"wheel`": { `"sectors`": [`"$($sectors -join '", "')`"] }, `"replay`": { `"folder`": `"$($files.Replace('\', '\\'))`" } }")
    Set-Content -LiteralPath "$data\state.json" -Encoding ascii -Value ('{ "overlay": { "open": ["record"], "places": [ { "width": 1920, "height": 1080, "dpi": 96, "panels": [' +
        " { `"id`": `"record`", `"x`": $px, `"y`": $py, `"w`": $pw, `"h`": $ph, `"collapsed`": false } ] } ] } }")
    Start-SoundHUD
    $before = Cost 'the panel open and not seen, nothing recorded yet'
    Check 'nothing runs while nothing is recorded' ($before -lt 1) ('{0:0.0} ms' -f $before)

    $music = Start-Mine 'music' "--device $Second --hz 1000"
    $game = Start-Mine 'game' "--device $First --hz 3000"
    Start-Sleep -Milliseconds 1500

    Say "`n-- one of two, by the sector"
    Choose 'record' ([Recorder]::WindowOf($music.Id)); $clock = [Diagnostics.Stopwatch]::StartNew()
    Check 'it records, and that is seen' (Wait-For { Line })
    $null = Cost 'recording, not seen' 15
    Choose 'memo'; Start-Sleep -Milliseconds 1500
    if (Line) { [Recorder]::Save((Line), 0, 0, 0, 0, "$Work\1-lines.png"); Say 'look  1-lines.png must show: two lines in one card, the memo and music, each with its time' }
    Choose 'memo'; Start-Sleep -Milliseconds 600
    Check 'the memo ends, and the line of the app stays' (Line)
    $memo = @(Recordings | Where-Object Name -match '^(Memo|\u5907\u5fd8)')
    Check 'and has a file of its own' ($memo.Count -eq 1 -and $memo[0].Length -gt 6 * 48000) ($memo.Name -join ', ')
    $memo | Remove-Item
    while ($clock.ElapsedMilliseconds -lt 29700) { Start-Sleep -Milliseconds 20 }
    Choose 'record'; $took = $clock.Elapsed.TotalSeconds
    Check 'the line goes' (Wait-For { -not (Line) })
    Check 'one file, named after the app' ((Wait-For { Log-Has 'app recorder: \d+\.\d+ s in' }) -and (Recordings).Count -eq 1 -and (Recordings)[0].Name -match 'music') ((Recordings).Name -join ', ')
    $said = Analyse (Recordings)[0] @('--hz', '1000', '--not', '3000')
    Check 'the tone without a break, and nothing of the other' $fine $said
    Check 'as long as it took' ([Math]::Abs($seconds - $took) -lt 0.05) ('{0:0.000} s in the file, {1:0.000} s on the clock' -f $seconds, $took)

    Say "`n-- the app exits and comes back, by the panel"
    End-Mine $game
    Toggle
    Shot '2-ready' 'music chosen, Record, and the file saved last under it'
    $seen = Cost 'seen, nothing recorded'
    Press
    Check 'the button begins it' (Wait-For { Line })
    $null = Cost 'recording, seen'
    Shot '3-records' 'the wave on a line in the accent colour, Stop with the time'
    End-Mine $music; $script:gone = [Diagnostics.Stopwatch]::StartNew()
    Start-Sleep -Milliseconds 4000
    Shot '4-closed' 'that music has closed, over the wave'
    $music = Start-Mine 'music' "--device $Second --hz 1000"
    Start-Sleep -Milliseconds 5000
    Check 'it goes on with the new process' ((Line) -and (Log-Has 'is back'))
    End-Mine $music
    Check 'and ends by itself when that has gone for ten seconds' ((Wait-For { -not (Line) } 13000) -and (Wait-For { (Recordings).Count -eq 2 }))
    Start-Sleep -Milliseconds 500
    Shot '5-saved' 'Record is grey, the wave too, and a file of about 19 s'
    $file = (Recordings)[-1]
    $bytes = [IO.File]::ReadAllBytes($file.FullName)
    $peak = { param($from, $to) $most = 0; for ($i = 80 + 6 * [int](48000 * $from); $i -lt 80 + 6 * [int](48000 * $to); $i += 6 * 7) { $v = [Math]::Abs([int][BitConverter]::ToInt16($bytes, $i + 1)); if ($v -gt $most) { $most = $v } }; $most }
    $length = ($bytes.Length - 80) / 6 / 48000
    Check 'one file: sound, four seconds without, sound up to its end' ((& $peak 2 5) -gt 20 -and (& $peak ($length - 8.5) ($length - 5.5)) -eq 0 -and (& $peak ($length - 2) ($length - 0.05)) -gt 20) ('{0:0.0} s' -f $length)

    Say "`n-- a process that the app has started"
    $music = Start-Mine 'music' "--device $Second --hz 1000 --helper `"$programs\music.exe`""
    Start-Sleep -Milliseconds 1500
    $child = @(Get-Process music | Where-Object { $_.Id -ne $music.Id -and $_.Path -like "$programs*" })[0]
    if ($child) { $script:mine += $child }
    Press
    Start-Sleep -Milliseconds 4000
    End-Mine $music  # the one that was chosen; what it has started plays on
    Start-Sleep -Milliseconds 4000
    Check 'it is recorded on when the one that started it has exited' ([bool](Line))
    Press
    $null = Wait-For { (Recordings).Count -eq 3 -and -not (Line) }; Start-Sleep -Milliseconds 800
    $said = Analyse (Recordings)[-1] @('--hz', '1000')
    Check 'without a break' ($fine -and $seconds -gt 7.5) $said
    if ($child) { End-Mine $child }

    Say "`n-- a second process of the app, which begins to play later"
    $music = Start-Mine 'music' "--device $Second --hz 1000"
    Start-Sleep -Milliseconds 1500
    Choose 'record' ([Recorder]::WindowOf($music.Id)); Start-Sleep -Milliseconds 2000
    $other = Start-Process "$programs\music.exe" "--device $Second --hz 3000 --db -60 --seconds 3" -PassThru -WindowStyle Hidden; $script:mine += $other
    $null = $other.WaitForExit(8000); Start-Sleep -Milliseconds 1000
    Choose 'record'
    $null = Wait-For { (Recordings).Count -eq 4 -and -not (Line) }; Start-Sleep -Milliseconds 1200
    # Where both play it is louder than either: pieces of 10 ms that are.
    $bytes = [IO.File]::ReadAllBytes((Recordings)[-1].FullName); $both = 0
    for ($i = 80; $i + 2880 -le $bytes.Length; $i += 2880) {
        $most = 0
        for ($k = $i; $k -lt $i + 2880; $k += 6) { $v = [BitConverter]::ToInt16($bytes, $k + 1); if ($v -gt $most) { $most = $v } }
        if ($most -gt 40) { ++$both }
    }
    Check 'is in it too, but for its first moment' ($both -gt 270 -and $both -le 305) ('{0:0.00} of 3.00 s' -f ($both / 100))
    End-Mine $music

    Say "`n-- silence"
    $game = Start-Process "$programs\game.exe" "--device $First --window --seconds 400 --db -200" -PassThru -WindowStyle Hidden; $script:mine += $game
    Start-Sleep -Milliseconds 1500
    Choose 'record' ([Recorder]::WindowOf($game.Id)); Start-Sleep -Milliseconds 3000
    Choose 'record'; Start-Sleep -Milliseconds 1200
    Check 'leaves no file' ((Recordings).Count -eq 4)
    Shot '6-nothing' 'Nothing recorded under the button'
    Toggle
    $after = Cost 'put away, after all of this'
    Check 'nothing runs any more' ($after -lt 1) ('{0:0.0} ms' -f $after)
    End-Mine $game

    $music = Start-Mine 'music' "--device $Second --hz 1000"
    Start-Sleep -Milliseconds 1500
    if ($Minutes) {
        Say "`n-- $Minutes minutes"
        $had = (Recordings).Count
        Choose 'record' ([Recorder]::WindowOf($music.Id)); $clock = [Diagnostics.Stopwatch]::StartNew()
        Start-Sleep -Seconds 40  # all that it keeps in memory has been used once by then
        $p = Get-Process -Id $script:soundhud.Id; $memory = $p.PrivateMemorySize64; $handles = $p.HandleCount
        $null = Cost 'recording' ([int](60 * $Minutes - $clock.Elapsed.TotalSeconds))
        $p.Refresh()
        Check 'the memory does not grow' ($p.PrivateMemorySize64 - $memory -lt 1MB) ('{0:+0.00;-0.00} MB, {1:+0;-0;0} handles' -f (($p.PrivateMemorySize64 - $memory) / 1MB), ($p.HandleCount - $handles))
        Choose 'record'; $took = $clock.Elapsed.TotalSeconds
        $null = Wait-For { -not (Line) }; Start-Sleep -Milliseconds 1500
        $all = @(Recordings | Select-Object -Skip $had)
        $length = ($all | ForEach-Object { ($_.Length - 80) / 6 / 48000 } | Measure-Object -Sum).Sum
        Check 'all of it is there' ([Math]::Abs($length - $took) -lt 0.05) ('{0:0.000} s in {1} files, {2:0.000} s on the clock' -f $length, $all.Count, $took)
        foreach ($f in $all) { $said = Analyse $f @('--hz', '1000'); Check $f.Name $fine $said }
        $all | Remove-Item
    }

    Say "`n-- SoundHUD ends"
    Choose 'record' ([Recorder]::WindowOf($music.Id)); Start-Sleep -Milliseconds 5000
    $null = [Desk]::PostMessageW($script:main, 0x10, [IntPtr]::Zero, [IntPtr]::Zero)
    $clock = [Diagnostics.Stopwatch]::StartNew()
    Check 'it exits at once' ($script:soundhud.WaitForExit(8000) -and $clock.ElapsedMilliseconds -lt 1500) "$($clock.ElapsedMilliseconds) ms"
    $said = Analyse (Recordings)[-1] @('--hz', '1000')
    Check 'and the file is whole' ((Recordings).Count -eq 5 -and $fine -and $seconds -gt 4.9) $said
    Check 'which the panel knows at the next start' ((Get-Content "$data\state.json" -Raw -Encoding utf8 | ConvertFrom-Json).recorder.last.path -eq (Recordings)[-1].FullName)
    Start-SoundHUD
    Choose 'record' ([Recorder]::WindowOf($music.Id)); Start-Sleep -Milliseconds 6000
    Stop-Process -Id $script:soundhud.Id -Force; $null = $script:soundhud.WaitForExit(3000)
    $said = Analyse (Recordings)[-1] @('--hz', '1000')
    Check 'ended by force, what there was half a second before is in order' ((Recordings).Count -eq 6 -and $fine -and $seconds -gt 4.9) $said
} catch {
    Say "WRONG it stopped here: $_ (line $($_.InvocationInfo.ScriptLineNumber))"
    $script:wrong++
} finally {
    if ($script:soundhud -and -not $script:soundhud.HasExited) {
        $null = [Desk]::PostMessageW($script:main, 0x10, [IntPtr]::Zero, [IntPtr]::Zero)
        if (-not $script:soundhud.WaitForExit(8000)) { Stop-Process -Id $script:soundhud.Id -Force -ErrorAction SilentlyContinue }
    }
    foreach ($p in $script:mine) { End-Mine $p }
    Say "`n$script:wrong wrong"
}
