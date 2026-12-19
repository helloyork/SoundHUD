# Checks the microphone panel, its sectors, push to talk, the test and the voice memo on the real sound stack, without
# anybody's microphone: SoundHUD knows the virtual one alone.
#
#   tools\check-mic-panel.ps1 -Work D:\tmp\soundhud-mic [-Language en|zh-CN]
#
# The pair is "Steam Streaming Microphone", which Steam installs: what tone.exe plays into its output, at -50 dBFS, comes
# in at its recording end. SoundHUD runs on a hidden desktop with its own data folder and --microphone, and its windows get
# the messages that the mouse and the keyboard hook would send; nothing is pressed or moved on the user's desktop. What the
# microphone is, muted or not, is read with code that is not SoundHUD's. What SoundHUD plays is recorded from its process alone,
# never from the output device, and deleted when measured.
#
# Test and Listen are heard on the user's output device, as quietly as the tone. The virtual microphone is muted and opened. No
# other recording device is opened or changed, and the levels, the mutes and the default devices of all others are compared
# at the end. If somebody uses the virtual pair, this stops at once and has changed nothing.
#
# Takes five to six minutes. Prints a line for each step and ends with the number of those that went wrong. Pictures of the
# overlay and the notices are in <Work>\*.png. ASCII only, see check-microphone.ps1.
param(
    [Parameter(Mandatory)][string]$Work,
    [string]$Bin = '',  # build\x64\bin\Release of this checkout
    [ValidateSet('en', 'zh-CN')][string]$Language = 'en',
    [string]$Microphone = '', [string]$Into = '',
    [switch]$Inner
)
$ErrorActionPreference = 'Stop'
if (-not $Bin) { $Bin = Join-Path $PSScriptRoot '..\build\x64\bin\Release' }
$Bin = (Resolve-Path -LiteralPath $Bin).Path
Add-Type -ReferencedAssemblies System.Drawing -TypeDefinition ([IO.File]::ReadAllText("$PSScriptRoot\vm\desk.cs"))
. "$PSScriptRoot\sound-watch.ps1"
. "$PSScriptRoot\rail.ps1"
# Read with desk.cs: .NET has one wrapper for the list of devices in each process, and it is of the class that asked first.
function Get-Sound {
    $ids = [Sound]::Defaults()
    if (-not $ids[0]) { return 'none' }
    "$($ids -join ' '); master volume: $('{0:0.0}' -f ([Sound]::Volume($ids[0]) * 100))%$(if ([Sound]::Muted($ids[0])) { ' muted' })"
}
$heard = Get-Sound

if (-not $Inner) {
    $null = New-Item -ItemType Directory -Force "$Work\programs", "$Work\data"
    $Work = (Resolve-Path -LiteralPath $Work).Path
    function Find-Device([string[]]$all, [string]$name) { @($all | Where-Object { $_ -like "*|*($name)" } | ForEach-Object { ($_ -split '\|')[0] })[0] }
    $Microphone = Find-Device ([Sound]::Inputs()) 'Steam Streaming Microphone'
    $Into = Find-Device ([Sound]::Outputs()) 'Steam Streaming Microphone'
    if (-not $Microphone -or -not $Into) { throw 'the virtual devices of Steam are not there' }
    if (([Sound]::InputDefaults() + [Sound]::Defaults()) | Where-Object { $_ -in $Microphone, $Into }) { throw 'one of the virtual devices is a default device: somebody uses it' }
    if ([Sound]::Muted($Microphone)) { throw 'the virtual microphone is muted: somebody uses it' }
    $used = @(& "$Bin\probe.exe" inputs) -join "`n"
    if ($used.Substring($used.IndexOf($Microphone)) -match 'recorded by') { throw "somebody records the virtual microphone`n$used" }
    function Get-Others {
        $all = @{ 'default recording' = [Sound]::InputDefaults() -join ' '; 'default output' = [Sound]::Defaults() -join ' ' }
        foreach ($d in [Sound]::Inputs() + [Sound]::Outputs()) {
            $id, $name = $d -split '\|'
            if ($id -ne $Microphone) { $all["$name $id"] = '{0:0.0000}{1}' -f [Sound]::Volume($id), $(if ([Sound]::Muted($id)) { ' muted' }) }
        }
        $all
    }
    $others = Get-Others
    $level = [Sound]::Volume($Microphone)
    foreach ($old in 'result.txt', 'data\state.json', 'data\soundhud.log', 'memos', 'played') { if (Test-Path "$Work\$old") { Remove-Item "$Work\$old" -Recurse } }
    foreach ($name in 'record', 'tone') { Copy-Item "$Bin\$name.exe" "$Work\programs\$name.exe" -Force }
    & "$PSScriptRoot\run-hidden.ps1" -Exe powershell.exe -Seconds 600 -WorkingDirectory $Work `
        -Arguments "-NoProfile -ExecutionPolicy Bypass -File `"$PSCommandPath`" -Work `"$Work`" -Bin `"$Bin`" -Language $Language -Microphone `"$Microphone`" -Into `"$Into`" -Inner"
    # Whatever has happened, the virtual microphone is as it was.
    $left = [Sound]::Muted($Microphone)
    if ($left) { [Sound]::SetMuted($Microphone, $false) }
    if ([Math]::Abs([Sound]::Volume($Microphone) - $level) -gt 0.0001) { [Sound]::SetVolume($Microphone, $level) }
    if (Test-Path "$Work\played") { Remove-Item "$Work\played" -Recurse }
    if (Test-Path "$Work\result.txt") { Get-Content -LiteralPath "$Work\result.txt" -Encoding utf8 } else { 'WRONG the part on the hidden desktop has not begun' }
    $now = Get-Others
    $changed = @($others.Keys | Where-Object { $now.ContainsKey($_) -and $now[$_] -cne $others[$_] } | ForEach-Object { "${_}: was $($others[$_]), is $($now[$_])" })
    if ($left) { 'WRONG the virtual microphone was still muted at the end' } else { 'ok    the virtual microphone is open at the end' }
    if ($changed) { 'WRONG other devices have changed'; $changed } else { "ok    $($others.Count) lines about every other device, identical" }
    Show-Sound $heard
    return
}

# ---------------------------------------------------------------- on the hidden desktop

[Desk]::Aware()
$data = "$Work\data"
$memos = "$Work\memos"
$script:wrong = 0
function Say([string]$line) { Add-Content -LiteralPath "$Work\result.txt" -Value $line -Encoding utf8 }
function Check([string]$what, $ok, [string]$saw = '') {
    Assert-Sound $heard
    if (-not $ok) { $script:wrong++ }
    Say ("{0,-5} {1}{2}" -f $(if ($ok) { 'ok' } else { 'WRONG' }), $what, $(if ($saw) { "   [$saw]" }))
}
function Wait-For([scriptblock]$what, [int]$ms = 3000) {
    $clock = [Diagnostics.Stopwatch]::StartNew()
    while (-not (& $what)) { if ($clock.ElapsedMilliseconds -gt $ms) { return $false }; Start-Sleep -Milliseconds 20 }
    $true
}
function Read-Shared([string]$path) {
    if (-not (Test-Path -LiteralPath $path)) { return '' }
    $reader = New-Object IO.StreamReader ([IO.File]::Open($path, 'Open', 'Read', 'ReadWrite, Delete')), ([Text.Encoding]::UTF8)
    try { $reader.ReadToEnd() } finally { $reader.Close() }
}
$script:read = 0
function LogSince { $text = Read-Shared "$data\soundhud.log"; $new = $text.Substring([Math]::Min($script:read, $text.Length)); $script:read = $text.Length; $new }

$script:mine = @()
function Start-Mine([string]$program, [string]$arguments, [string]$said = $program) {
    $p = Start-Process $program $arguments -PassThru -WindowStyle Hidden -RedirectStandardOutput "$Work\$said.txt"
    $null = $p.Handle
    $script:mine += $p
    $p
}
function Stop-Mine([string[]]$names) {
    foreach ($p in $script:mine) { if (-not $p.HasExited -and ($names -contains $p.ProcessName -or -not $names)) { Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue } }
    Start-Sleep -Milliseconds 300
}
# The pair moves bytes, so this is in the format of its recording end.
function Start-Voice([int]$seconds, [string]$more = '--hz 1000 --db -50') {
    $p = Start-Mine "$Work\programs\tone.exe" "--device $Into --exclusive 44100x1 --seconds $seconds $more" 'tone'
    Start-Sleep -Milliseconds 1500
    $p
}
# Who records the virtual microphone at this moment, says a reader of Windows that is not SoundHUD.
function Recorded-By { $said = @(& "$Bin\probe.exe" inputs) -join "`n"; $at = $said.IndexOf($Microphone); if ($at -lt 0) { return '' }; $said.Substring($at) }
function By-SoundHUD { (Recorded-By) -match "pid $($script:soundhud.Id)\b" }

function Start-SoundHUD([string]$settings, [string]$open = '"mic"') {
    Set-Content -LiteralPath "$data\settings.json" -Encoding ascii -Value $settings
    Set-Content -LiteralPath "$data\state.json" -Encoding ascii -Value ('{ "overlay": { "open": [' + $open + '], "places": [ { "width": 1920, "height": 1080, "dpi": 96, "panels": [' +
        ' { "id": "mic", "x": 100, "y": 12, "w": 340, "h": 228, "collapsed": false } ] } ] } }')
    Run-SoundHUD
}
function Run-SoundHUD {
    $script:read = 0
    if (Test-Path "$data\soundhud.log") { Remove-Item "$data\soundhud.log" }
    $script:soundhud = Start-Guarded "$Bin\soundhud.exe" "--data `"$data`" --sessions-under `"$Work\programs`" --microphone $Microphone --screen 1920x1080@96" "$data\soundhud.log"
    if (-not (Wait-For { $script:main = @([Desk]::Windows($script:soundhud.Id, 'SoundHUD.Host'))[0]; $script:main } 8000)) { throw 'SoundHUD did not start' }
    Start-Sleep -Milliseconds 800
}
function Stop-SoundHUD { $null = [Desk]::PostMessageW($script:main, 0x10, [IntPtr]::Zero, [IntPtr]::Zero); $null = $script:soundhud.WaitForExit(8000) }
function Window([scriptblock]$which) { @([Desk]::Windows($script:soundhud.Id, 'SoundHUD.Ui') | Where-Object { & $which $_ })[0] }
function Overlay { Window { param($h) [Desk]::Height($h) -ge 1080 } }
function Seen { $h = Overlay; $h -and [Desk]::IsWindowVisible($h) }
# The line of the memo: it is there as long as it records.
function Lasting { $h = Window { param($h) [Desk]::TitleOf($h) -eq 'SoundHUD recording' }; $h -and [Desk]::IsWindowVisible($h) }
# See Hook in check-overlay.ps1; 7 a key that is watched goes down, 8 up.
function Hook([int]$event, [IntPtr]$param = [IntPtr]::Zero, [int]$wait = 400) {
    Assert-Sound $heard
    $null = [Desk]::PostMessageW($script:main, 0x8000 + 10, [IntPtr]$event, $param)
    if ($wait) { Start-Sleep -Milliseconds $wait }
}
function Key([bool]$down) { Hook $(if ($down) { 7 } else { 8 }) ([IntPtr](-4294967296L -bor 0x7C)) 0 }  # F13
$sectors = 'mic.mute', 'none', 'mic.test', 'none', 'memo', 'none', 'none', 'none'
function Choose([string]$id) { Hook 1; Hook 2 ([IntPtr][Array]::IndexOf($sectors, $id)) 100; Hook 3 }
function Click([int]$x, [int]$y) {
    $h = Overlay; $at = [IntPtr](($y -shl 16) -bor $x)
    $null = [Desk]::PostMessageW($h, 0x200, [IntPtr]::Zero, $at)
    $null = [Desk]::PostMessageW($h, 0x201, [IntPtr]1, $at)
    $null = [Desk]::PostMessageW($h, 0x202, [IntPtr]::Zero, $at)
    Start-Sleep -Milliseconds 400
}
$mute = 270, 76; $listen = 185, 174; $test = 355, 174  # on the panel, as it is above
Add-Type -ReferencedAssemblies System.Drawing -TypeDefinition @'
using System;
using System.Drawing;
using System.Runtime.InteropServices;
public static class Picture {
    [StructLayout(LayoutKind.Sequential)] struct RECT { public int l, t, r, b; }
    [DllImport("user32")] static extern bool GetWindowRect(IntPtr h, out RECT r);
    [DllImport("user32")] static extern bool PrintWindow(IntPtr h, IntPtr dc, uint flags);
    [DllImport("kernel32")] static extern bool QueryProcessCycleTime(IntPtr process, out ulong cycles);
    public static double Cycles(IntPtr process) { ulong n; QueryProcessCycleTime(process, out n); return n; }
    public static Bitmap Of(IntPtr h) {
        RECT r; GetWindowRect(h, out r);
        var bmp = new Bitmap(r.r - r.l, r.b - r.t, System.Drawing.Imaging.PixelFormat.Format32bppRgb);
        using (var g = Graphics.FromImage(bmp)) { IntPtr dc = g.GetHdc(); PrintWindow(h, dc, 2); g.ReleaseHdc(dc); }
        return bmp;
    }
    public static void Save(IntPtr h, string path) { using (var b = Of(h)) b.Save(path); }
    // The silences in the first 0.4 s of sound in a recording of a tone this loud, and how far from nothing the sound is at
    // their edges at most, in parts of the tone: from some tenths on that is a click.
    public static string Holes(string path, double db) {
        byte[] b = System.IO.File.ReadAllBytes(path);
        int frames = (b.Length - 80) / 6, first = 0, holes = 0, most = 0;
        Func<int, int> at = i => Math.Abs((b[80 + i * 6] << 8 | b[81 + i * 6] << 16 | b[82 + i * 6] << 24) >> 8);
        while (first < frames && at(first) == 0) first++;
        for (int i = first; i < Math.Min(frames, first + 96000); ) {
            int end = i;
            while (end < frames && at(end) == 0) end++;
            if (end - i >= 48) {
                holes++;
                most = Math.Max(most, Math.Max(at(i - 1), end < frames ? at(end) : 0));
            }
            i = Math.Max(end, i + 1);
        }
        return string.Format("{0} silences, at most {1:0.000} of the tone at their edges", holes, Math.Max(most, at(first)) / (8388608 * Math.Pow(10, db / 20)));
    }
    // How many of these pixels in a row have the bright accent of a level: more blue than red by so much, and bright.
    public static int Lit(IntPtr h, int x, int y, int w) {
        int n = 0;
        using (var b = Of(h)) for (int i = 0; i < w; ++i) { Color c = b.GetPixel(x + i, y); if (Math.Max(c.R, Math.Max(c.G, c.B)) > 190) ++n; }
        return n;
    }
}
'@
# What SoundHUD plays, from its process alone.
function Start-Catching([int]$seconds) { Start-Mine "$Bin\record.exe" "save pid:$($script:soundhud.Id) $seconds `"$Work\played`" --keep $($seconds - 1)" 'caught' }
function Caught([Diagnostics.Process]$catcher, [string[]]$about) {
    $null = $catcher.WaitForExit(20000)
    $file = @(Get-ChildItem "$Work\played" -Filter *.wav -ErrorAction SilentlyContinue | Sort-Object LastWriteTime)[-1]
    if (-not $file) { return 'nothing' }
    $said = @(& "$Bin\record.exe" analyse $file.FullName @about)
    $level = 'the loudest tenth of a second {0:0.0} dBFS' -f [Wav]::Level($file.FullName, 1000, 60)
    Remove-Item $file.FullName
    ($said + $level) -join '; '
}
# The pitch as record.exe judges it, 0.1 %: the microphone and the output have clocks of their own, so the places of the
# samples are not compared. And as loud as tone.exe plays it.
function Is-Voice([string]$said) { $said -match 'ok\s+frequency' -and $said -match 'second (-[\d.]+) dBFS' -and [Math]::Abs([double]$Matches[1] + 50) -lt 1 }
$perMs = & { $c = Get-Process -Id $PID; $a = [Picture]::Cycles($c.Handle); $s = [Diagnostics.Stopwatch]::StartNew(); while ($s.ElapsedMilliseconds -lt 200) { }; ([Picture]::Cycles($c.Handle) - $a) / 200 }
function Cost([string]$what) {
    $p = $script:soundhud; $p.Refresh()
    $cycles = [Picture]::Cycles($p.Handle); $threads = $p.Threads.Count; $handles = $p.HandleCount
    Start-Sleep -Seconds 10
    $p.Refresh()
    $ms = ([Picture]::Cycles($p.Handle) - $cycles) / $perMs
    Say ("      {0,-46} {1,7:0.0} ms of CPU in 10 s | {2,3} threads | {3,4} handles, {4} more than before" -f $what, $ms, $p.Threads.Count, $p.HandleCount, ($p.HandleCount - $handles))
    [pscustomobject]@{ Ms = $ms; Threads = $p.Threads.Count; Handles = $p.HandleCount; Steady = $p.Threads.Count -eq $threads }
}
# The threads that Windows lends for a moment's work go away again over half a minute, which costs some tenths of a
# millisecond and is the same without any microphone. This is how it is after that.
function Cost-AtRest([string]$what) {
    foreach ($i in 1..5) { $cost = Cost $what; if ($cost.Steady -and $cost.Ms -lt 0.05) { break } }
    $cost
}
$settings = '{ "language": "' + $Language + '", "wheel": { "sectors": ["' + ($sectors -join '", "') + '"] }, "replay": { "folder": "' + $memos.Replace('\', '\\') + '" }, "media": { "player": "SoundHUD.Test.Mic" }'

try {
    $null = Start-Voice 480
    Say '-- the panel'
    Start-SoundHUD "$settings }"
    Check 'the panel is open and cannot be seen: nobody records' (-not (By-SoundHUD)) ((Recorded-By) -replace '\s+', ' ')
    $still = Cost-AtRest 'the panel open, the overlay away'
    Check 'which costs nothing' ($still.Ms -lt 0.05) ('{0:0.00} ms' -f $still.Ms)
    $other = Start-Mine "$Work\programs\record.exe" "file input:$Microphone 14 `"$Work\other.wav`"" 'other'
    Hook 5
    Check 'the overlay is shown' (Wait-For { Seen })
    Check 'now SoundHUD records, for the level' (Wait-For { By-SoundHUD })
    Start-Sleep -Milliseconds 1200
    [Picture]::Save((Overlay), "$Work\1-open.png")
    $lit = [Picture]::Lit((Overlay), 120, 128, 250)
    Check 'and the level of the tone is on the slider' ($lit -gt 5) "$lit pixels"
    $seen = Cost 'the panel seen, with a tone in it'
    Click @mute
    Check 'the button mutes, says Windows' (Wait-For { [Sound]::Muted($Microphone) })
    Check 'and SoundHUD lets go of the microphone' (Wait-For { -not (By-SoundHUD) })
    Start-Sleep -Milliseconds 300; [Picture]::Save((Overlay), "$Work\2-muted.png")
    Click @mute
    Check 'the button opens it again' (Wait-For { -not [Sound]::Muted($Microphone) })
    Check 'and the level comes back' (Wait-For { By-SoundHUD })
    $null = $other.WaitForExit(20000)
    Remove-Item "$Work\other.wav" -ErrorAction SilentlyContinue

    Say '-- Listen'
    $catcher = Start-Catching 8
    Start-Sleep -Milliseconds 1500
    Click @listen
    Start-Sleep -Milliseconds 600; [Picture]::Save((Overlay), "$Work\3-listening.png")
    $said = Caught $catcher '--hz', '1000', '--mixed'
    Check 'what the microphone hears is played, as loud and without a gap' ((Is-Voice $said) -and $said -match 'in 1 pieces') $said
    Hook 5
    Check 'the overlay is away, and it goes on' ((Wait-For { -not (Seen) }) -and (By-SoundHUD))
    $listening = Cost 'listening, the overlay away'
    Hook 5
    Click 420 32  # the cross on the title bar
    Check 'the panel is closed, and nobody records' (Wait-For { -not (By-SoundHUD) })
    $off = Cost 'the panel closed, the overlay shown'
    Hook 5
    $after = Cost-AtRest 'and the overlay away'
    Check 'which costs nothing' ($after.Ms -lt 0.05 -and $after.Threads -le $still.Threads) ('{0:0.00} ms' -f $after.Ms)
    # What draws the overlay is kept from the first time on. What grows with each time would be lost. Opened from the rail:
    # each use of the wheel leaves a thread waiting for the next, up to some number of them.
    $handles = foreach ($i in 1..8) {
        Hook 5; $null = Wait-For { Seen }; $rail = Get-RailButton "$data\soundhud.log" 'mic'; Click @rail
        if (-not (Wait-For { By-SoundHUD })) { throw 'the rail did not open the panel' }
        Click @test; Click @listen; Start-Sleep -Milliseconds 300; Click 420 32
        Hook 5; $null = Wait-For { -not (Seen) -and -not (By-SoundHUD) }
        Start-Sleep -Milliseconds 700
        $script:soundhud.Refresh(); $script:soundhud.HandleCount
    }
    Check 'opened, tested, listened and closed again: no handle more each time' ($handles[7] -le $handles[1] + 4) ($handles -join ', ')

    Say '-- Test, from the wheel'
    Stop-Mine 'tone'
    $null = Start-Voice 60 '--hz 1000 --on 300 --off 200 --db -50'
    # The virtual microphone itself skips 2 to 4 ms somewhere in the first two seconds of one recording in four, also when no
    # SoundHUD runs. That splits a pulse, so there are three attempts. A fault of SoundHUD that comes only now and then would
    # look the same: each attempt is in the result, and more than one in four that is not whole is worth a look.
    foreach ($attempt in 1..3) {
        $null = LogSince
        $catcher = Start-Catching 16
        Start-Sleep -Milliseconds 1000
        Choose 'mic.test'
        Check 'it opens the panel and records' ((Wait-For { Seen }) -and (Wait-For { By-SoundHUD }))
        Start-Sleep -Milliseconds 2000; [Picture]::Save((Overlay), "$Work\4-recording.png")
        Start-Sleep -Milliseconds 5000; [Picture]::Save((Overlay), "$Work\5-playing.png")
        $said = Caught $catcher '--hz', '1000', '--on', '300', '--off', '200', '--mixed'
        if (($whole = (Is-Voice $said) -and $said -match '\b(9|10|11) pulses')) { break }
        Say "note  attempt $attempt is not whole: $said"
        if ($attempt -lt 3) { Hook 5; $null = Wait-For { -not (Seen) } }
    }
    Check 'the tone and its pauses are played back' $whole $said
    Check 'and it says how it was' (Wait-For { (LogSince) -match 'microphone test: voice' } 1000) ([regex]::Match((Read-Shared "$data\soundhud.log"), 'microphone test: .*').Value)
    Start-Sleep -Milliseconds 400; [Picture]::Save((Overlay), "$Work\6-tested.png")
    Hook 5; $null = Wait-For { -not (Seen) }

    Say '-- the voice memo'
    $null = Choose 'memo'
    Check 'it records, and that is seen' ((Wait-For { Lasting }) -and (Wait-For { By-SoundHUD }))
    Start-Sleep -Milliseconds 3000
    Choose 'mic.mute'
    Check 'another notice, and the line stays' ((Wait-For { [Sound]::Muted($Microphone) }) -and (Lasting))
    Start-Sleep -Milliseconds 300
    Choose 'mic.mute'
    $null = Wait-For { -not [Sound]::Muted($Microphone) }
    $h = Window { param($h) [Desk]::TitleOf($h) -eq 'SoundHUD recording' }; if ($h) { [Picture]::Save($h, "$Work\7-memo.png") }
    Start-Sleep -Milliseconds 2000
    Choose 'memo'
    Check 'saved, and the line has gone' (Wait-For { -not (Lasting) })
    Check 'nobody records any more' (Wait-For { -not (By-SoundHUD) })
    $files = @(Get-ChildItem $memos -Filter *.wav)
    Check 'there is one file, and it says what it is' ($files.Count -eq 1 -and ($Language -ne 'en' -or $files[0].Name -like 'Memo *')) (($files | ForEach-Object { $_.Name }) -join ', ')
    $said = @(& "$Bin\record.exe" analyse $files[0].FullName --hz 1000 --on 300 --off 200 --mixed) -join '; '
    $level = 'the loudest tenth of a second {0:0.0} dBFS' -f [Wav]::Level($files[0].FullName, 1000, 60)
    Check 'with the tone, as long as it was' (([Wav]::Seconds($files[0].FullName)) -gt 6 -and (Is-Voice "$said; $level")) ("{0:0.0} s; $said; $level" -f [Wav]::Seconds($files[0].FullName))
    $said = [Picture]::Holes($files[0].FullName, -50)
    Check 'and what is missing while the microphone wakes up does not click' ($said -match 'at most (0\.0\d+) ') $said
    Choose 'mic.mute'; $null = Wait-For { [Sound]::Muted($Microphone) }
    Choose 'memo'
    Start-Sleep -Milliseconds 800
    Check 'while muted, nothing is recorded' (-not (Lasting) -and @(Get-ChildItem $memos -Filter *.wav).Count -eq 1)
    Choose 'mic.mute'; $null = Wait-For { -not [Sound]::Muted($Microphone) }
    Choose 'memo'; $null = Wait-For { Lasting }
    Start-Sleep -Milliseconds 3000
    Stop-SoundHUD
    $files = @(Get-ChildItem $memos -Filter *.wav | Sort-Object LastWriteTime)
    $bytes = [IO.File]::ReadAllBytes($files[-1].FullName)
    $data32 = [BitConverter]::ToUInt32($bytes, 76)
    Check 'SoundHUD exits while it records: what there is is kept' ($files.Count -eq 2 -and $data32 -gt 2 * 48000 * 6 -and $bytes.Length -ge $data32 + 80) ("{0:0.0} s" -f ($data32 / 6 / 48000))

    Say '-- push to talk'
    Stop-Mine 'tone'
    Start-SoundHUD ($settings + ', "mic": { "pushToTalk": "f13" } }') ''
    Check 'the microphone is muted until the key is held' (Wait-For { [Sound]::Muted($Microphone) })
    Check 'and state.json has it' ((Read-Shared "$data\state.json") -match '"pushToTalk": *true')
    # In its first second a SoundHUD is still busy with starting, and a key pressed then takes up to 40 ms.
    Start-Sleep -Milliseconds 1000
    $times = foreach ($i in 1..20) {
        $clock = [Diagnostics.Stopwatch]::StartNew()
        Key $true
        while ([Sound]::Muted($Microphone) -and $clock.ElapsedMilliseconds -lt 2000) { }
        $clock.Elapsed.TotalMilliseconds
        Start-Sleep -Milliseconds 60
        Key $false
        $held = [Diagnostics.Stopwatch]::StartNew()
        while (-not [Sound]::Muted($Microphone) -and $held.ElapsedMilliseconds -lt 2000) { }
        $script:tail = $held.Elapsed.TotalMilliseconds
        Start-Sleep -Milliseconds 60
    }
    $times = @($times | Sort-Object)
    Check 'the key opens it, in less than 20 ms' ($times[19] -lt 20) ('{0:0.0} ms in the middle of 20, at most {1:0.0}; muted {2:0} ms after the key' -f $times[10], $times[19], $script:tail)
    $waiting = Cost-AtRest 'push to talk, no key pressed'
    Check 'which costs nothing' ($waiting.Ms -lt 0.05) ('{0:0.00} ms' -f $waiting.Ms)
    Key $true; $null = Wait-For { -not [Sound]::Muted($Microphone) }
    Stop-Process -Id $script:soundhud.Id -Force; $script:soundhud.WaitForExit()
    Check 'SoundHUD is killed while the key is held: the microphone is open' (-not [Sound]::Muted($Microphone))
    Run-SoundHUD
    Check 'it starts again: muted until the key is held' (Wait-For { [Sound]::Muted($Microphone) })
    Stop-Process -Id $script:soundhud.Id -Force; $script:soundhud.WaitForExit()
    Check 'killed while it waits: muted, as it has to be' ([Sound]::Muted($Microphone))
    Set-Content -LiteralPath "$data\settings.json" -Encoding ascii -Value "$settings }"
    Run-SoundHUD
    Check 'and the next start, without a key, opens it' (Wait-For { -not [Sound]::Muted($Microphone) })
    Stop-SoundHUD
    # The same with a microphone that was muted before: the key opens it, and that it has to be muted again is written first.
    [Sound]::SetMuted($Microphone, $true)
    Start-SoundHUD ($settings + ', "mic": { "pushToTalk": "f13" } }') ''
    $clock = [Diagnostics.Stopwatch]::StartNew()
    Key $true
    while ([Sound]::Muted($Microphone) -and $clock.ElapsedMilliseconds -lt 2000) { }
    $first = $clock.Elapsed.TotalMilliseconds
    Check 'muted before push to talk: the first press writes that down and opens it, in less than 20 ms' ($first -lt 20 -and (Read-Shared "$data\state.json") -match 'muteAgain') ('{0:0.0} ms' -f $first)
    Stop-Process -Id $script:soundhud.Id -Force; $script:soundhud.WaitForExit()
    Check 'killed while the key is held: open' (-not [Sound]::Muted($Microphone))
    Run-SoundHUD
    Check 'the next start mutes it again' (Wait-For { [Sound]::Muted($Microphone) })
    Key $true; $null = Wait-For { -not [Sound]::Muted($Microphone) }
    Stop-Process -Id $script:soundhud.Id -Force; $script:soundhud.WaitForExit()
    Check 'killed once more: open' (-not [Sound]::Muted($Microphone))
    Set-Content -LiteralPath "$data\settings.json" -Encoding ascii -Value "$settings }"
    Run-SoundHUD
    Check 'and a start without a key makes it what it was before push to talk: muted' (Wait-For { [Sound]::Muted($Microphone) })
    Check 'with nothing left to do' (Wait-For { (Read-Shared "$data\state.json") -notmatch 'muteAgain' })
    Stop-SoundHUD
    Check 'also after SoundHUD has gone' ([Sound]::Muted($Microphone))
    [Sound]::SetMuted($Microphone, $false)
    Start-SoundHUD ($settings + ', "mic": { "pushToTalk": "f13" } }') ''
    $null = Wait-For { [Sound]::Muted($Microphone) }
    Stop-SoundHUD
    Check 'SoundHUD exits: the microphone is open' (-not [Sound]::Muted($Microphone))
} catch {
    Say "WRONG it stopped here: $_ (line $($_.InvocationInfo.ScriptLineNumber))"
    $script:wrong++
} finally {
    if ($script:soundhud -and -not $script:soundhud.HasExited) { Stop-Process -Id $script:soundhud.Id -Force -ErrorAction SilentlyContinue }
    Stop-Mine
    Say "`n$script:wrong wrong"
}
