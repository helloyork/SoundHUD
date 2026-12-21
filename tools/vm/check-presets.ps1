# The style of a widget, copied and pasted by the real clipboard, where check-widgets.ps1 has a file in its place: from one
# widget to another, with something else on the clipboard, while another program has it, and while the program that put a text
# there doesn't hand it out. For a virtual machine with a screen of 1920x1080 (see desk.ps1). One minute.
#
#   check-presets.ps1 -Bin <programs> -Out <folder>
#
# Whatever is on the clipboard of the machine is lost.
# ASCII only: Windows PowerShell reads a file without a byte order mark in the code page of the machine.
param([Parameter(Mandatory)][string]$Bin, [Parameter(Mandatory)][string]$Out)
. "$PSScriptRoot\desk.ps1" -Bin $Bin -Out $Out
Add-Type -AssemblyName System.Windows.Forms, System.Drawing
Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
using System.Threading;
public static class Board {
    [DllImport("user32")] static extern bool OpenClipboard(IntPtr h);
    [DllImport("user32")] static extern bool EmptyClipboard();
    [DllImport("user32")] static extern bool CloseClipboard();
    [DllImport("user32")] static extern IntPtr SetClipboardData(uint format, IntPtr memory);
    [DllImport("user32", CharSet = CharSet.Unicode)] static extern IntPtr CreateWindowExW(uint ex, string cls, string name, uint style, int x, int y, int w, int h, IntPtr parent, IntPtr menu, IntPtr instance, IntPtr param);
    [DllImport("user32")] static extern bool DestroyWindow(IntPtr h);
    static void Run(ThreadStart what) { var t = new Thread(what); t.IsBackground = true; t.Start(); Thread.Sleep(100); }
    // Has the clipboard open for so long.
    public static void Hold(int ms) { Run(() => { if (OpenClipboard(IntPtr.Zero)) { Thread.Sleep(ms); CloseClipboard(); } }); }
    // Says that it has a text, and for so long does not answer when somebody wants it.
    public static void Promise(int ms) {
        Run(() => {
            IntPtr w = CreateWindowExW(0, "STATIC", "", 0, 0, 0, 0, 0, (IntPtr)(-3), IntPtr.Zero, IntPtr.Zero, IntPtr.Zero);
            if (!OpenClipboard(w)) return;
            EmptyClipboard(); SetClipboardData(13, IntPtr.Zero); CloseClipboard();
            Thread.Sleep(ms);
            DestroyWindow(w);
        });
    }
}
'@

# Two waveforms, each with its settings card at its right: 320x350, its middle as high as that of the widget, 12 away from
# the edges of the screen. Seen from the top left of the card: the words Copy style and Paste style at its foot, and the
# switch Mirror on the page that it opens with, Style.
$one = 780, 100; $two = 780, 700
$on = @{ copy = 45, 326; paste = 120, 326; mirror = 284, 286 }
function Select-Widget($w) { Click-At ($w[0] + 180) ($w[1] + 48); Start-Sleep -Milliseconds 500 }
function Click-Card($w, [string]$what) {
    $top = [Math]::Max(12, [Math]::Min($w[1] + 48 - 175, 1068 - 350))
    Click-At ($w[0] + 372 + $on[$what][0]) ($top + $on[$what][1])
}
# When the changes of the last action are in the file.
function Get-Widget([int]$i) { Start-Sleep -Milliseconds 900; @((Read-Shared "$SoundHUDData\state.json" | ConvertFrom-Json).widgets.all)[$i] }
function Get-Text { [Windows.Forms.Clipboard]::GetText() }
# Not $what: in what Wait-For calls, that is the argument of Wait-For.
function Wait-Log([string]$said) { $script:seen = ''; Wait-For { $script:seen += Get-NewLog; $script:seen -match $said } 5000 }

try {
    if (-not (Stop-SoundHUD)) { throw 'a SoundHUD is still running' }
    $null = New-Item -ItemType Directory -Force $SoundHUDData
    Remove-Item "$SoundHUDData\settings.json", "$SoundHUDData\soundhud.log" -ErrorAction SilentlyContinue
    $places = @(@{ id = 1; monitor = 0; x = $one[0]; y = $one[1]; w = 360; h = 96 }, @{ id = 2; monitor = 0; x = $two[0]; y = $two[1]; w = 360; h = 96 })
    $state = @{ overlay = @{ open = @() }; widgets = @{ hidden = $false
        all = @(@{ id = 1; type = 'waveform'; look = @{ background = $true; corners = 30 }; settings = @{ style = 'filled'; colour = 'green' } },
            @{ id = 2; type = 'waveform'; settings = @{ program = 'c:\none\two.exe'; programName = 'two' } })
        arrangements = @(@{ monitors = @(@{ x = 0; y = 0; width = 1920; height = 1080; dpi = 96 }); places = $places }) } }
    [IO.File]::WriteAllText("$SoundHUDData\state.json", ($state | ConvertTo-Json -Depth 8))
    [Windows.Forms.Clipboard]::SetText('what the user had copied')
    Start-SoundHUD
    $null = Show-Overlay

    Select-Widget $one
    Look 'presets-card' 'the settings of the upper waveform: four ready-made looks and a plus, the page Style, at the bottom Copy style, Paste style and Remove'
    Click-Card $one 'copy'
    $copied = Wait-For { (Get-Text).StartsWith('soundhud-widget:{"format":1,"type":"waveform"') } 3000
    $text = Get-Text
    Check 'the style is on the clipboard' $copied $text
    Look 'presets-copied' 'the card says Copied where Copy style was'
    Select-Widget $two
    Click-Card $two 'paste'
    $w = Get-Widget 1
    Check 'the other one has it, and its own source' ($w.settings.style -eq 'filled' -and $w.settings.colour -eq 'green' -and $w.look.corners -eq 30 -and $w.settings.programName -eq 'two') ($w | ConvertTo-Json -Compress -Depth 5)
    Check 'the clipboard is as it was' ((Get-Text) -ceq $text)
    Stop-SoundHUD | Out-Null
    Check 'also when SoundHUD has ended' ((Get-Text) -ceq $text)
    Start-SoundHUD
    $null = Show-Overlay
    Select-Widget $two

    # ---- something else on it
    $before = Get-Widget 1 | ConvertTo-Json -Compress -Depth 5
    $null = Get-NewLog
    $junk = [ordered]@{
        'a text' = { [Windows.Forms.Clipboard]::SetText('hello') }
        'a style that was cut off' = { [Windows.Forms.Clipboard]::SetText($text.Substring(0, 60)) }
        'ten million characters' = { [Windows.Forms.Clipboard]::SetText('x' * 10000000) }
        'a picture' = { [Windows.Forms.Clipboard]::SetImage((New-Object Drawing.Bitmap 400, 300)) }
        'files' = { $f = New-Object Collections.Specialized.StringCollection; $null = $f.Add("$env:WINDIR\notepad.exe"); [Windows.Forms.Clipboard]::SetFileDropList($f) }
        'nothing' = { [Windows.Forms.Clipboard]::Clear() }
    }
    foreach ($what in $junk.Keys) {
        & $junk[$what]
        Click-Card $two 'paste'
        $refused = Wait-Log 'is no style for it'
        # At once: the words are there for two and a half seconds.
        if ($what -eq 'a text') { Start-Sleep -Milliseconds 250; Look 'presets-no-style' 'the card says Not a widget style where Paste style was' }
        Check "$what is no style" $refused
    }
    Check 'and none of it has changed the widget' ((Get-Widget 1 | ConvertTo-Json -Compress -Depth 5) -eq $before)

    # ---- others at the clipboard
    $line = $text.Replace('"filled"', '"line"')
    [Windows.Forms.Clipboard]::SetText($line)
    [Board]::Hold(250)
    Click-Card $two 'paste'
    Check 'another program has it for a moment: that is waited for' ((Get-Widget 1).settings.style -eq 'line')
    [Board]::Hold(1500)
    Click-Card $two 'copy'
    Start-Sleep -Milliseconds 500
    Look 'presets-not-copied' "the card says Couldn't copy where Copy style was"
    Start-Sleep -Milliseconds 1500
    Check 'another program keeps it: nothing was copied' ((Get-Text) -ceq $line)
    $null = Get-NewLog
    $mirrored = (Get-Widget 1).settings.mirrored
    [Board]::Promise(5000)
    Click-Card $two 'paste'
    Click-Card $two 'mirror'
    Check 'a program does not hand out its text: the card works on' ((Get-Widget 1).settings.mirrored -ne $mirrored)
    Check 'and in the end that was no style' (Wait-For { (Get-NewLog) -match 'is no style for it' } 8000)
    for ($i = 0; $i -lt 3 -and (Test-Overlay); $i++) { [Desk]::Tap($VK.Esc); Start-Sleep -Milliseconds 700 }
    Check 'SoundHUD ends' (Stop-SoundHUD)
} catch {
    Check "the script came to its end: $_ at line $($_.InvocationInfo.ScriptLineNumber)" $false ''
} finally {
    [IO.File]::WriteAllText("$Out\log.txt", (Read-Shared "$SoundHUDData\soundhud.log"))
    Say "$script:wrong wrong"
}
