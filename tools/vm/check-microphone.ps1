# SoundHUD's microphone functions while recording devices change, go away and come back. For a virtual machine with Steam's two
# virtual devices (see add-device.ps1: SteamStreamingMicrophone.inf and SteamStreamingSpeakers.inf) and with admin.ps1 running
# there. While Windows keeps them from desktop apps: check-settings.ps1.
#
#   check-microphone.ps1 -Bin <programs> -Out <folder> [-Only <parts>]
#
# The machine may have NO OTHER recording device: its own can be somebody's real microphone, by way of the host. Disable it
# first ("off <id>" for admin.ps1). While there is one, this refuses to begin.
#
# What is played into the output of the virtual microphone comes in at its recording end. probe.exe and record.exe use
# the same code as SoundHUD; what Windows says is read here without it. A device goes away by being disabled, as in the
# sound settings. The results are in result.txt; everything is put back at the end. ASCII only, see desk.ps1.
#
# Best with two virtual microphones (run add-device.ps1 twice). With one, the parts that need a second say so.
param([Parameter(Mandatory)][string]$Bin, [Parameter(Mandatory)][string]$Out, [string]$Only = '')
. "$PSScriptRoot\desk.ps1" -Bin $Bin -Out $Out

# Windows calls the second one of a kind "Microphone (2- Steam Streaming Microphone)".
function Find-Devices([string[]]$all, [string]$name) { @($all | Where-Object { $_ -match "\|.*\((\d+- )?$name\)$" }) }
function Get-Inputs { @([Sound]::Inputs() | ForEach-Object { ($_ -split '\|')[0] }) }
function Wait-Input([string]$id, [bool]$there) { $null = Wait-For { ((Get-Inputs) -contains $id) -eq $there } 20000; Start-Sleep -Milliseconds 500 }
$script:mine = @()
function Start-Mine([string]$program, [string]$arguments, [string]$said) {
    $p = Start-Process "$Bin\$program.exe" $arguments -PassThru -WindowStyle Hidden -RedirectStandardOutput "$Out\$said.txt"
    $null = $p.Handle
    $script:mine += $p
    $p
}
function Stop-Mine { foreach ($p in $script:mine) { if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue } }; $script:mine = @(); Start-Sleep -Milliseconds 300 }
# Into the virtual microphone, in the format of its recording end: it hands on bytes, not sound.
function Start-Voice([int]$seconds, [string]$more = '--hz 1000 --db -55') {
    $null = Start-Mine 'tone' "--device $into --exclusive 44100x1 --seconds $seconds $more" 'tone'
    Start-Sleep -Milliseconds 1500
}
function Say-Said([string]$said) { foreach ($l in (Read-Shared "$Out\$said.txt") -split "`r?`n") { if ($l) { Say "             $said  $l" } } }
# For each tenth of a second of a recording: # with the tone in it, . for silence, ? for anything else.
Add-Type -TypeDefinition @'
using System;
public static class Tenths {
    public static string Of(string path) {
        byte[] b = System.IO.File.ReadAllBytes(path);
        const int header = 80;  // kWavHeaderBytes in src\audio\wav.h
        var all = new char[(b.Length - header) / 6 / 4800];
        for (int i = 0; i < all.Length; i++) {
            int most = 0;
            for (int k = 0; k < 4800; k++) {
                int at = header + (i * 4800 + k) * 6;
                most = Math.Max(most, Math.Abs((b[at] << 8 | b[at + 1] << 16 | b[at + 2] << 24) >> 8));
            }
            double db = most > 0 ? 20 * Math.Log10(most / 8388608.0) : -200;
            all[i] = db < -120 ? '.' : Math.Abs(db + 55) < 1 ? '#' : '?';
        }
        return new string(all);
    }
}
'@
function Do-Part([string]$name, [scriptblock]$what) {
    if ($Only -and $Only -notmatch $name) { return }
    Say "---- $name, $(@(Get-Inputs).Count) recording devices, default $(([Sound]::InputDefaults()[0] -split '\.')[-1])"
    try { . $what } catch { Check "$name came to its end: $_ at line $($_.InvocationInfo.ScriptLineNumber)" $false '' }
    Stop-Mine
}

$virtual = @(Find-Devices ([Sound]::Inputs()) 'Steam Streaming Microphone')
$real = @([Sound]::Inputs() | Where-Object { $_ -notin $virtual })
if ($real) { throw "disable these recording devices first, they may be somebody's microphone: $($real -join ', ')" }
if (-not $virtual) { throw 'the virtual microphone is not there: see add-device.ps1' }
$microphone, $name = $virtual[0] -split '\|'
$into = @([Sound]::Outputs() | Where-Object { $_.EndsWith($name.Substring($name.IndexOf('('))) } | ForEach-Object { ($_ -split '\|')[0] })[0]
$silent = @(Find-Devices ([Sound]::Outputs()) 'Steam Streaming Speakers' | ForEach-Object { ($_ -split '\|')[0] })[0]
if (-not $into -or -not $silent) { throw 'the virtual outputs are not there: see add-device.ps1' }
$inputs = Get-Inputs
$others = @($inputs | Where-Object { $_ -ne $microphone })
$level = [Sound]::Volume($microphone)
$own = '44100 Hz, 32 bit, 1 channels'  # what the driver of the virtual microphone comes with
$wasDefault = [Sound]::InputDefaults()
$all = ($inputs | ForEach-Object { "--microphone $_" }) -join ' '
try {
    foreach ($id in $inputs) { if ([Sound]::Muted($id)) { [Sound]::SetMuted($id, $false) } }
    # With another format than its own, what goes into the virtual pair comes out as noise at full scale.
    if ([Sound]::Format($microphone) -ne $own) { Note "the virtual microphone was $([Sound]::Format($microphone)), now $([Sound]::ResetFormat($microphone))" }
    # An output of its own, so that what is played here never comes in at the microphone.
    $ordinary = @([Sound]::Outputs() | ForEach-Object { ($_ -split '\|')[0] } | Where-Object { $_ -ne $into -and $_ -ne $silent })[0]
    if ($ordinary) { [Sound]::SetDefault($ordinary) }
    foreach ($l in & "$Bin\probe.exe" inputs) { Note $l }

    Do-Part 'default' {
        foreach ($to in @($microphone) + $others + @($microphone)) {
            $said = @(& "$Bin\probe.exe" inputs switch $to)
            $is = [Sound]::InputDefaults()
            Check 'another default, for all three roles' (($is | Select-Object -Unique) -eq $to) "$($said -join '; ') | Windows: $($is -join ' ')"
        }
        if ($others) {
            $said = @(& "$Bin\probe.exe" inputs switch $others[0] communications)
            $is = [Sound]::InputDefaults()
            Check 'another for communications alone' ($is[0] -eq $microphone -and $is[1] -eq $microphone -and $is[2] -eq $others[0]) "$($said -join '; ') | Windows: $($is -join ' ')"
            # Recording follows the default device: from the one that hums to the other, which is silent, and back.
            $null = & "$Bin\probe.exe" inputs switch $microphone
            Start-Voice 20
            $r = Start-Mine 'record' "file input:default 12 `"$Out\follows.wav`"" 'follows'
            Start-Sleep -Milliseconds 4000
            $null = & "$Bin\probe.exe" inputs switch $others[0]
            Start-Sleep -Milliseconds 3000
            $null = & "$Bin\probe.exe" inputs switch $microphone
            $null = $r.WaitForExit(20000)
            $t = [Tenths]::Of("$Out\follows.wav")
            Check 'a recording follows the default device, there and back' ($t -match '#{10,}[^#]{15,}#{10,}' -and $t.Length -ge 118) $t
            Say-Said 'follows'
        } else { Note 'there is no second virtual microphone: following the default one is not checked' }
    }
    Do-Part 'mute' {
        $null = & "$Bin\probe.exe" inputs switch $microphone
        $p = Start-Mine 'probe' "inputs mute 3 $all" 'mute'
        Start-Sleep -Milliseconds 1500
        Check 'every recording device is muted' (-not @($inputs | Where-Object { -not [Sound]::Muted($_) })) (($inputs | ForEach-Object { [Sound]::Muted($_) }) -join ' ')
        $null = $p.WaitForExit(9000)
        Check 'and every one is open again' (-not @($inputs | Where-Object { [Sound]::Muted($_) })) (($inputs | ForEach-Object { [Sound]::Muted($_) }) -join ' ')
        Say-Said 'mute'
        if ($others) {
            [Sound]::SetMuted($others[0], $true)
            $p = Start-Mine 'probe' "inputs mute 2 $all" 'mute2'
            $null = $p.WaitForExit(9000)
            Check 'one the user had muted stays muted' ([Sound]::Muted($others[0]) -and -not [Sound]::Muted($microphone))
            Say-Said 'mute2'
            [Sound]::SetMuted($others[0], $false)
        }
    }
    Do-Part 'arrives' {
        # A device that comes while everything is muted is muted as well. One that is away when the rest is opened is opened when it
        # comes back: nobody is left with a microphone that has been muted by a program they have forgotten.
        if (-not $others) { Note 'there is no second virtual microphone: SoundHUD has nothing to mute while the virtual one is away'; return }
        $null = & "$Bin\probe.exe" inputs switch $others[0]
        $null = Ask-Admin "off $microphone"
        Wait-Input $microphone $false
        $p = Start-Mine 'probe' "inputs mute 8 $all" 'arrives'
        Start-Sleep -Milliseconds 1500
        $null = Ask-Admin "on $microphone"
        Wait-Input $microphone $true
        Check 'a device that arrives meanwhile is muted' (Wait-For { [Sound]::Muted($microphone) } 2000)
        $null = $p.WaitForExit(20000)
        Check 'and opened with the others' (-not [Sound]::Muted($microphone) -and -not [Sound]::Muted($others[0]))
        Say-Said 'arrives'
        $p = Start-Mine 'probe' "inputs mute 4 --after 12 $all" 'returns'
        Start-Sleep -Milliseconds 1500
        $null = Ask-Admin "off $microphone"
        Wait-Input $microphone $false
        Start-Sleep -Milliseconds 5000
        Check 'the rest is open' (-not [Sound]::Muted($others[0]))
        $null = Ask-Admin "on $microphone"
        Wait-Input $microphone $true
        Check 'one that was away is opened when it comes back' (Wait-For { -not [Sound]::Muted($microphone) } 2000)
        $null = $p.WaitForExit(20000)
        Say-Said 'returns'
    }
    Do-Part 'unplugged' {
        Start-Voice 25
        $r = Start-Mine 'record' "file input:$microphone 14 `"$Out\unplugged.wav`"" 'unplugged'
        Start-Sleep -Milliseconds 4000
        $null = Ask-Admin "off $microphone"
        Wait-Input $microphone $false
        Start-Sleep -Milliseconds 2000
        $null = Ask-Admin "on $microphone"
        Wait-Input $microphone $true
        $null = $r.WaitForExit(25000)
        $t = [Tenths]::Of("$Out\unplugged.wav")
        Check 'a recording goes on when the device comes back, with silence for the time between' ($t -match '#{10,}.?\.{15,}.{0,6}#{10,}' -and $t.Length -ge 138) $t
        Say-Said 'unplugged'
    }
    Do-Part 'listening' {
        Start-Voice 60 '--hz 1000 --on 900 --off 100 --db -50'
        $p = Start-Mine 'record' "listen $microphone $silent 50" 'listening'
        Start-Sleep -Milliseconds 8000
        foreach ($id in $microphone, $silent) {
            $null = Ask-Admin "off $id"
            Start-Sleep -Milliseconds 4000
            $null = Ask-Admin "on $id"
            Start-Sleep -Milliseconds 6000
        }
        $peak = [Sound]::Peak($silent, 1500)
        Check 'the microphone is heard again after both devices were away' ($peak -gt 0.0028 -and $peak -lt 0.0036) "$peak, and -50 dBFS is 0.0032"
        $null = $p.WaitForExit(60000)
        $said = Read-Shared "$Out\listening.txt"
        Check 'and it said so each time' ($said -match '(?s)running.*no microphone.*running.*no output.*running')
        Say-Said 'listening'
        # The output is back some seconds before the tool begins to judge: SoundHUD knows the devices from before, and does not
        # have to find out again how punctual they are. The tool says when each break was.
        # The tool calls every pulse wrong that did not come out, also those for which there was no output. What else it calls
        # wrong counts; a break that is there "going in" as well is one of the virtual cable.
        $lines = @($said -split "`r?`n")
        $off = @($lines | Where-Object { $_ -match '^\s*(\d+) ms\s+no output' } | ForEach-Object { [int]($_.Trim() -split ' ')[0] })[0]
        $on = @($lines | Where-Object { $_ -match '^\s*(\d+) ms\s+running' } | ForEach-Object { [int]($_.Trim() -split ' ')[0] } | Where-Object { $_ -gt $off })[0]
        $bad = @($lines | Where-Object { $_ -match 'WRONG' -and -not ($_ -match 'the pulse at (\d+) ms did not come out' -and [int]$Matches[1] -gt $off - 1200 -and [int]$Matches[1] -lt $on + 1200) })
        Check "every pulse came out, but for those between $off and $on ms, always as late and without a click" (-not $bad.Count) ($bad -join ' / ')
    }
    Do-Part 'service' {
        Start-Voice 60
        $r = Start-Mine 'record' "file input:$microphone 25 `"$Out\service.wav`"" 'service'
        $w = Start-Mine 'probe' 'inputs watch 20' 'watching'
        Start-Sleep -Milliseconds 5000
        Note "audiosrv restarted: $(Ask-Admin 'restart-audio')"
        Start-Sleep -Milliseconds 4000
        Start-Voice 30
        $null = $r.WaitForExit(40000)
        $t = [Tenths]::Of("$Out\service.wav")
        Check 'a recording survives a restart of the audio service' ($t -match '#{20,}.*\.{5,}.*#{20,}' -and $t.Length -ge 245) $t
        Say-Said 'service'
        $null = $w.WaitForExit(20000)
        Say-Said 'watching'
    }
    Do-Part 'format' {
        # The virtual pair hands on bytes, so after this its sound is another; what counts is that it goes on.
        $was = [Sound]::Format($microphone)
        Start-Voice 25
        $r = Start-Mine 'record' "file input:$microphone 12 `"$Out\format.wav`"" 'format'
        Start-Sleep -Milliseconds 4000
        Note "format was $was, now $([Sound]::SetFormat($microphone, 48000, 16))"
        $null = $r.WaitForExit(25000)
        $t = [Tenths]::Of("$Out\format.wav")
        Check 'a recording goes on when the format of the device changes' ($t.Length -ge 118 -and $t.Substring($t.Length - 20) -notmatch '\.{10}') $t
        Say-Said 'format'
        $now = [Sound]::ResetFormat($microphone)
        Check 'and the device has its own format again' ($now -eq $own) $now
    }
} catch {
    Check "the script came to its end: $_ at line $($_.InvocationInfo.ScriptLineNumber)" $false ''
} finally {
    Stop-Mine
    foreach ($id in @($microphone, $silent)) { try { $null = Ask-Admin "on $id" } catch { } }
    Wait-Input $microphone $true
    foreach ($id in $inputs) { if ((Get-Inputs) -contains $id -and [Sound]::Muted($id)) { [Sound]::SetMuted($id, $false) } }
    [Sound]::SetVolume($microphone, $level)
    if ($wasDefault[0]) { $null = & "$Bin\probe.exe" inputs switch $wasDefault[0] }
    Say "$script:wrong wrong"
}
