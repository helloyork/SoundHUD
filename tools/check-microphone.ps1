# Checks everything Mixbar does with a microphone on the real sound stack, without anybody's microphone: with a virtual pair,
# an output of which every sound comes in again at a recording device.
#
#   tools\check-microphone.ps1 -Work D:\tmp\mixbar-microphone [-Listen 60]
#
# The pair is "Steam Streaming Microphone", which Steam installs. tone.exe plays into its output, at most -50 dBFS, and
# record.exe and probe.exe record, mute and turn up the other end. "Steam Streaming Speakers" is the output where nobody listens,
# for what has to come out somewhere. All are named by their ids. No other recording device is opened or changed: the
# programs know no other, and this script reads the level, the mute and the defaults of all of them before, meanwhile and
# at the end, with code that is not Mixbar's. The default devices stay what they are.
#
# The computer may be streaming to somebody through the same devices. Then this stops at once and has changed nothing.
#
# Takes four minutes, or six, and as many seconds more as -Listen is above 60. Opens no window. Prints each step and ends with the
# number of those that went wrong. ASCII only: Windows PowerShell reads a file without a byte order mark in the code
# page of the machine.
param(
    [Parameter(Mandatory)][string]$Work,
    [string]$Bin = '',  # build\x64\bin\Release of this checkout
    [int]$Listen = 60
)
$ErrorActionPreference = 'Stop'
if (-not $Bin) { $Bin = Join-Path $PSScriptRoot '..\build\x64\bin\Release' }
$Bin = (Resolve-Path -LiteralPath $Bin).Path
$null = New-Item -ItemType Directory -Force $Work
$Work = (Resolve-Path -LiteralPath $Work).Path
[Console]::OutputEncoding = [Text.Encoding]::UTF8
Add-Type -ReferencedAssemblies System.Drawing -TypeDefinition ([IO.File]::ReadAllText("$PSScriptRoot\vm\desk.cs"))
# How loud each tenth of a second of a recording is, its highest sample in dBFS.
Add-Type -TypeDefinition @'
using System;
public static class Tenths {
    public const int Header = 80;  // kWavHeaderBytes in src\audio\wav.h
    // A copy without the beginning, the first `seconds`.
    public static void Cut(string path, double seconds, string to) {
        byte[] b = System.IO.File.ReadAllBytes(path);
        int away = (int)(seconds * 48000) * 6, left = b.Length - Header - away;
        var c = new byte[Header + left];
        Array.Copy(b, c, Header);
        Array.Copy(b, Header + away, c, Header, left);
        Array.Copy(BitConverter.GetBytes(c.Length - 8), 0, c, 4, 4);
        Array.Copy(BitConverter.GetBytes(left), 0, c, Header - 4, 4);
        System.IO.File.WriteAllBytes(to, c);
    }
    public static double[] Of(string path) {
        byte[] b = System.IO.File.ReadAllBytes(path);
        var all = new double[(b.Length - Header) / 6 / 4800];
        for (int i = 0; i < all.Length; i++) {
            int most = 0;
            for (int k = 0; k < 4800; k++) {
                int at = Header + (i * 4800 + k) * 6;
                most = Math.Max(most, Math.Abs((b[at] << 8 | b[at + 1] << 16 | b[at + 2] << 24) >> 8));
            }
            all[i] = most > 0 ? 20 * Math.Log10(most / 8388608.0) : -200;
        }
        return all;
    }
}
'@

$script:wrong = 0
function Check([string]$what, [bool]$good, [string]$detail = '') {
    if (-not $good) { $script:wrong++ }
    "{0,-5} {1}{2}" -f $(if ($good) { 'ok' } else { 'WRONG' }), $what, $(if ($detail) { ": $detail" })
}
function Show($lines) { @($lines) | Where-Object { $_ } | ForEach-Object { "        $_" } }

function Find-Device([string[]]$all, [string]$name) { @($all | Where-Object { $_ -like "*|*($name)" } | ForEach-Object { ($_ -split '\|')[0] })[0] }
$microphone = Find-Device ([Sound]::Inputs()) 'Steam Streaming Microphone'
$into = Find-Device ([Sound]::Outputs()) 'Steam Streaming Microphone'
$silent = Find-Device ([Sound]::Outputs()) 'Steam Streaming Speakers'
if (-not $microphone -or -not $into -or -not $silent) { throw 'the virtual devices of Steam are not there' }
if (([Sound]::InputDefaults() + [Sound]::Defaults()) | Where-Object { $_ -in $microphone, $into, $silent }) { throw 'one of the virtual devices is a default device: somebody uses it' }
if ([Sound]::Muted($microphone)) { throw 'the virtual microphone is muted: somebody uses it' }
$used = @(& "$Bin\probe.exe" inputs) -join "`n"
if ($used.Substring($used.IndexOf($microphone)) -match 'recorded by') { throw "somebody records the virtual microphone`n$used" }

# The level, the mute and the roles of every device but the virtual microphone, which is allowed to change.
function Get-Others {
    $levels = foreach ($d in [Sound]::Inputs() + [Sound]::Outputs()) {
        $id, $name = $d -split '\|'
        if ($id -ne $microphone) { '{0} {1:0.0000}{2}' -f $name, [Sound]::Volume($id), $(if ([Sound]::Muted($id)) { ' muted' }) }
    }
    "$($levels -join '; ') | $([Sound]::InputDefaults() -join ' ') | $([Sound]::Defaults() -join ' ')"
}
$others = Get-Others
function Assert-Others {
    $now = Get-Others
    if ($now -cne $others) { throw "a device that is none of ours has changed, so this stops here. It was`n$others`nand is`n$now" }
}
$level = [Sound]::Volume($microphone)

$script:mine = @()
function Start-Mine([string]$program, [string]$arguments, [string]$said) {
    $p = Start-Process "$Bin\$program.exe" $arguments -PassThru -WindowStyle Hidden -RedirectStandardOutput "$Work\$said.txt"
    $null = $p.Handle
    $script:mine += $p
    $p
}
# Into the virtual microphone: in its own format, for what comes out is bit for bit what goes in.
function Start-Voice([int]$seconds, [string]$more) {
    $p = Start-Mine 'tone' "--device $into --exclusive 44100x1 --seconds $seconds $more" 'tone'
    Start-Sleep -Milliseconds 1500  # the pair crackles at first
    $p
}
function Stop-Mine { foreach ($p in $script:mine) { if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue } }; $script:mine = @(); Start-Sleep -Milliseconds 300 }
# What is in a file after its first seconds: until then this pair crackles, also for a program that has nothing to do with
# Mixbar. record.exe measures the rest, without Mixbar's code.
function Measure-File([string]$what, [string]$path, [string[]]$how) {
    [Tenths]::Cut($path, 2.5, "$Work\cut.wav")
    $said = @(& "$Bin\record.exe" analyse "$Work\cut.wav" @how)
    Check $what ($LASTEXITCODE -eq 0)
    Show $said
}

try {
    foreach ($old in 'saves', 'memo.wav', 'muted.wav', 'killed.wav', 'played') { if (Test-Path "$Work\$old") { Remove-Item "$Work\$old" -Recurse } }

    '--- what Mixbar knows'
    Show (& "$Bin\probe.exe" inputs)

    '--- recording'
    $null = Start-Voice 215 '--hz 1000 --on 300 --off 200 --db -55'
    $null = & "$Bin\record.exe" save "input:$microphone" 10 "$Work\saves" --keep 8
    Measure-File 'the last 8 s of the microphone' @(Get-ChildItem "$Work\saves" -Filter *.wav)[0].FullName @('--hz', '1000', '--on', '300', '--off', '200', '--db', '-55')
    # In one minute out of three the driver of the pair leaves out or repeats part of a millisecond, for every program that
    # records it at that moment. Then another minute has to show that it was not Mixbar.
    for ($try = 1; ; ++$try) {
        if (Test-Path "$Work\memo.wav") { Remove-Item "$Work\memo.wav" }
        $ended = @(& "$Bin\record.exe" file "input:$microphone" 61 "$Work\memo.wav")
        $good = $LASTEXITCODE -eq 0
        [Tenths]::Cut("$Work\memo.wav", 2.5, "$Work\cut.wav")
        $said = @(& "$Bin\record.exe" analyse "$Work\cut.wav" --hz 1000 --on 300 --off 200 --db -55)
        if ($LASTEXITCODE -eq 0 -or $try -eq 3) { break }
        "note  not steady in minute $try"
    }
    Check 'a minute straight into a file' $good $ended[-1]
    Check 'nothing is missing in it' ($LASTEXITCODE -eq 0)
    Show $said
    Assert-Others
    Stop-Mine

    '--- who records, muting and the level'
    $null = Start-Voice 40 '--hz 1000 --db -55'
    $recorder = Start-Mine 'record' "file input:$microphone 9 `"$Work\muted.wav`"" 'record'
    Start-Sleep -Milliseconds 2500
    $said = @(& "$Bin\probe.exe" inputs)
    Check 'the program that records is found, with its device' ([bool]($said -match "recorded by record.*pid $($recorder.Id)")) (($said -match 'recorded by' | ForEach-Object { $_.Trim() }) -join '; ')
    $muter = Start-Mine 'probe' "inputs mute 3 --microphone $microphone" 'mute'
    Start-Sleep -Milliseconds 1500
    Check 'muted, says Windows' ([Sound]::Muted($microphone))
    Assert-Others
    $null = $muter.WaitForExit(9000)
    Check 'and open again' ((-not [Sound]::Muted($microphone)) -and $muter.ExitCode -eq 0)
    Show (Get-Content "$Work\mute.txt")
    $null = $recorder.WaitForExit(15000)
    $tenths = @([Tenths]::Of("$Work\muted.wav") | Select-Object -Skip 5)
    $quiet = @($tenths | Where-Object { $_ -le -199 }).Count
    $loud = @($tenths | Where-Object { [Math]::Abs($_ + 55) -lt 0.1 }).Count
    $first = [Array]::IndexOf($tenths, [double]-200)
    $together = $first -ge 0 -and -not @($tenths[$first..($first + $quiet - 1)] | Where-Object { $_ -gt -199 }).Count
    Check 'a recording goes on meanwhile, and what is muted is silence' ($quiet -ge 28 -and $quiet -le 32 -and $together -and $loud -ge $tenths.Count - $quiet - 2) "of $($tenths.Count / 10) s, $($loud / 10) s at -55 dBFS and $($quiet / 10) s without a single sound"

    $said = @(& "$Bin\probe.exe" inputs set $microphone 40)
    Check 'the level is set' ([Math]::Abs([Sound]::Volume($microphone) - 0.4) -lt 0.001) "$said; Windows says $([Sound]::Volume($microphone))"
    $null = & "$Bin\probe.exe" inputs set $microphone mute
    $muted = [Sound]::Muted($microphone)
    $null = & "$Bin\probe.exe" inputs set $microphone 45
    $still = [Sound]::Muted($microphone)
    $null = & "$Bin\probe.exe" inputs set $microphone unmute
    Check 'muted, turned up without being opened, opened' ($muted -and $still -and -not [Sound]::Muted($microphone)) "$muted, $still, $([Sound]::Muted($microphone))"
    [Sound]::SetVolume($microphone, $level)
    Check 'the level is what it was' ([Math]::Abs([Sound]::Volume($microphone) - $level) -lt 0.0001) "$([Sound]::Volume($microphone))"
    $said = @(& "$Bin\probe.exe" inputs mute 3 --open --microphone $microphone)
    Check 'opened and muted again as for push to talk' ($LASTEXITCODE -eq 0 -and -not ($said -match 'WRONG')) ($said -match 'times opened')
    Assert-Others

    '--- ended by force'
    $recorder = Start-Mine 'record' "file input:$microphone 60 `"$Work\killed.wav`"" 'record'
    $clock = [Diagnostics.Stopwatch]::StartNew()
    Start-Sleep -Milliseconds 6300
    Stop-Process -Id $recorder.Id -Force
    $ran = $clock.Elapsed.TotalSeconds
    $recorder.WaitForExit()
    $bytes = [IO.File]::ReadAllBytes("$Work\killed.wav")
    $data = [BitConverter]::ToUInt32($bytes, [Tenths]::Header - 4)
    $says = $data / 6 / 48000
    Check 'the file is whole, up to the last second' ([BitConverter]::ToUInt32($bytes, 4) -eq $data + [Tenths]::Header - 8 -and $bytes.Length -ge $data + [Tenths]::Header -and $ran - $says -lt 1.2) ('{0:0.00} s of {1:0.00}, most of the rest is the start of the program' -f $says, $ran)
    Measure-File 'what is in it' "$Work\killed.wav" @('--hz', '1000', '--db', '-55')
    Stop-Mine

    '--- played once'
    $catcher = Start-Mine 'record' "save output:$silent 9 `"$Work\played`" --keep 8" 'caught'
    Start-Sleep -Milliseconds 1500
    $said = @(& "$Bin\record.exe" play "$Work\killed.wav" $silent)
    Check 'a piece is played, and its end is told' ($LASTEXITCODE -eq 0) $said[-1]
    $null = $catcher.WaitForExit(15000)
    Measure-File 'it came out as it was' @(Get-ChildItem "$Work\played" -Filter *.wav)[0].FullName @('--hz', '1000', '--db', '-55')
    $said = @(& "$Bin\record.exe" play "$Work\killed.wav" $silent --stop 1)
    Check 'stopped in the middle' ($LASTEXITCODE -eq 0 -and $said[-1] -eq 'stopped') ($said -join '; ')
    Assert-Others

    '--- heard live'
    $null = Start-Voice ($Listen + 10) '--hz 1000 --on 900 --off 100 --db -50'
    $said = @(& "$Bin\record.exe" listen $microphone $silent $Listen)
    Check "$Listen s of listening" ($LASTEXITCODE -eq 0)
    Show $said
    Stop-Mine

    '--- starting and stopping'
    $said = @(& "$Bin\record.exe" cycles "input:$microphone" 30)
    Check 'thirty recordings leave nothing behind' ($LASTEXITCODE -eq 0)
    Show $said
} catch {
    Check "$_ (line $($_.InvocationInfo.ScriptLineNumber))" $false
} finally {
    Stop-Mine
    if ([Sound]::Muted($microphone)) { [Sound]::SetMuted($microphone, $false); Check 'the virtual microphone was still muted' $false }
    if ([Math]::Abs([Sound]::Volume($microphone) - $level) -gt 0.0001) { [Sound]::SetVolume($microphone, $level); Check 'the level of the virtual microphone was still another' $false }
    $now = Get-Others
    Check 'every other device is as it was' ($now -ceq $others)
    if ($now -cne $others) { Show @("before  $others", "now     $now") }
    "`n$script:wrong wrong"
}
