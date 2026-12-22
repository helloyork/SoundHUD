# A/B, the two groups of apps that take turns, with real keys and the real mouse, and Windows logging off while it is on.
# For a virtual machine (see desk.ps1). In two parts, because the first one ends with the session:
#
#   check-ab.ps1 -Bin <programs> -Out <folder>            makes the groups, switches, and logs off with B heard; with
#                                                         -Restart it restarts the machine
#   check-ab.ps1 -Bin <programs> -Out <other> -After      in the next session of the same user
#
# Windows remembers a mute for each program by the path of its file, so both parts use the same copies of tone.exe. The
# second one listens to them before SoundHUD runs again: what is muted then was left so at the log-off. Mutes are read by
# sessions.exe.
# ASCII only: Windows PowerShell reads a file without a byte order mark in the code page of the machine.
param([Parameter(Mandatory)][string]$Bin, [Parameter(Mandatory)][string]$Out, [switch]$After, [switch]$Restart)
. "$PSScriptRoot\desk.ps1" -Bin $Bin -Out $Out
$VK.B = 0x42
$Tones = 'C:\Users\Public\soundhud-ab'
function Get-Both { "music $(Get-Session $music.Id), chat $(Get-Session $chat.Id)" }
function Wait-Both([string]$wanted, [string]$what) { $null = Wait-For { (Get-Both) -eq $wanted } 5000; $now = Get-Both; Check $what ($now -eq $wanted) $now }
function Start-Both {
    $script:music = Start-Tone 'music' '--seconds 900 --hz 500'
    $script:chat = Start-Tone 'chat' '--seconds 900 --hz 900'
}
function Set-Tone($tone, [string]$to) { & "$Bin\sessions.exe" --under $Tones --set $tone.Id $to | Out-Null }
function Press-Ab { [Desk]::Down($VK.Win); [Desk]::Down($VK.Shift); Start-Sleep -Milliseconds 25; [Desk]::Tap($VK.B); [Desk]::Up($VK.Shift); [Desk]::Up($VK.Win) }
# The Start menu and search, on Windows 10 and 11.
function Test-Start { (Get-Front) -match '^(StartMenuExperienceHost|SearchHost|SearchApp|SearchUI|ShellExperienceHost) ' }
$none = 'music 1.000, chat 1.000'; $a = 'music 1.000, chat 1.000 MUTED'; $b = 'music 1.000 MUTED, chat 1.000'
try {
    if (-not $After) {
        $null = Stop-SoundHUD
        Set-Panels @('volume') @{ volume = 100, 60, 575, 430 }
        # The hotkey is not there unless somebody asks for it, nor is the sector: here it is the one to the right.
        [IO.File]::WriteAllText("$SoundHUDData\settings.json", '{ "ab": { "hotkey": "win+shift+b" }, "wheel": { "sectors": ["none", "none", "ab", "none", "none", "none", "none", "none"] } }')
        Remove-Item "$SoundHUDData\soundhud.log" -ErrorAction SilentlyContinue
        Start-Both
        Start-Sleep -Milliseconds 700
        foreach ($tone in $music, $chat) { Set-Tone $tone unmute }
        Start-SoundHUD
        $started = (Get-NewLog) -split "`n" | Where-Object { $_ -match ' started ' } | Select-Object -Last 1
        Check 'the hotkey is there' ($started -match 'A/B on Win\+Shift\+B') $started
        $game = Start-Program 'game' '--hz 700 --at 1100,200 --title Game'
        Wait-Both $none 'both can be heard'
        # Before the panel opens: its strip would push the others aside under the mouse.
        Check 'and the game too' (Wait-For { (Get-Session $game.Id) -eq '1.000' } 15000) (Get-Session $game.Id)

        # ---- the panel at 100,60. The strips, 78 apart, are game, chat and music. The button is below that of Solo, and
        # only there while the pointer is on the strip. The letters are on the title bar.
        function Click-Group([int]$strip) { Click-At (100 + 101 + 78 * ($strip - 1) + 56) (60 + 399); Start-Sleep -Milliseconds 400 }
        $part = @(100, 60, 575, 430)
        $null = Show-Overlay
        [Desk]::MoveTo(900, 900); Start-Sleep -Milliseconds 400
        Look 'ab-nobody' 'three programs, nothing of A/B anywhere' $part
        [Desk]::MoveTo((100 + 101 + 78 + 38), (60 + 92)); Start-Sleep -Milliseconds 400
        Look 'ab-hover' 'the pointer is on chat, and below its S there is A/B, faint' $part
        Click-Group 3
        Look 'ab-one' 'music is in A; the title bar has A and B, both grey' $part
        Click-Group 2; Click-Group 2
        [Desk]::MoveTo(900, 900); Start-Sleep -Milliseconds 400
        Look 'ab-two' 'music is in A, chat in B; the letters on the title bar are white' $part
        Wait-Both $none 'putting them into groups mutes nobody'
        Click-At (100 + 460) (60 + 20)
        Wait-Both $a 'the letter A on the title bar: music is heard, chat is not'
        [Desk]::MoveTo(900, 900); Start-Sleep -Milliseconds 400
        Look 'ab-a' 'A is outlined in the accent color on the title bar and in that color below music; chat is dim' $part
        Click-At (100 + 490) (60 + 20)
        Wait-Both $b 'the letter B: the other way round'
        Click-At (100 + 490) (60 + 20)
        Wait-Both $none 'B once more: both are heard'
        Check 'Esc puts the overlay away' (Hide-Overlay) ''

        # ---- the hotkey
        $inFront = { [Desk]::GetForegroundWindow() -eq $game.MainWindowHandle }
        Check 'the game is in front' (& $inFront) (Get-Front)
        Press-Ab
        Wait-Both $a 'Win+Shift+B: A, because B was heard last'
        Start-Sleep -Milliseconds 300
        Look 'ab-notice' 'a notice at the bottom: A, music'
        Check 'the game keeps the front, and the Start menu did not open' ((& $inFront) -and -not (Test-Start)) (Get-Front)
        Check 'no B reached its text box, and no key is held' (((Get-Typed 'game') -eq '') -and -not (Get-KeysDown)) "typed '$(Get-Typed 'game')'; held: $(Get-KeysDown)"
        Press-Ab; Wait-Both $b 'again: B'
        foreach ($i in 1..5) { Press-Ab; Start-Sleep -Milliseconds 60 }
        Wait-Both $a 'five times in a hurry: A'
        [Desk]::Tap($VK.B)
        Check 'B alone still types' ((Get-Typed 'game') -eq 'b') (Get-Typed 'game')

        # ---- the sector, and turning it off by scrolling on it
        Use-Sector 2
        Wait-Both $b 'the sector: B'
        Hold-Wheel; Steer 2
        Look 'ab-wheel' 'the sector on the right: B in a disc, Switch to A, music'
        [Desk]::Wheel(1); Start-Sleep -Milliseconds 200
        Look 'ab-wheel-off' 'Off in the middle, and the sector says Turn off A/B'
        Release-Wheel
        Wait-Both $none 'scrolled to Off and let go: both are heard'

        # ---- logging off while B is heard, with chat muted by hand before
        Set-Tone $chat mute
        Wait-Both $a 'chat is muted by hand'
        Use-Sector 2
        Wait-Both $a 'the sector: A, which is the same'
        Press-Ab
        Wait-Both $b 'the hotkey: B, and chat is heard'
        Say "$wrong wrong"
        Leave-Session -Restart:$Restart
        return
    }
    Check 'SoundHUD does not run yet' (-not (Get-Process soundhud -ErrorAction SilentlyContinue)) ''
    Start-Both
    Wait-Both $a 'after the log-off music is heard, and chat is muted as it was by hand'
    foreach ($line in @((Get-NewLog) -split "`n" | Select-Object -Last 14)) { Note "log: $line" }
    $state = Read-Shared "$SoundHUDData\state.json" | ConvertFrom-Json
    $owed = @(@($state.solo.muted) + @($state.solo.unmuted) | Where-Object { $_ })
    Check 'state.json owes nobody anything' (-not $owed.Count) ($state.solo | ConvertTo-Json -Compress -Depth 5)
    Start-SoundHUD
    Wait-Both $a 'SoundHUD starts and changes nothing'
    $game = Start-Program 'game' '--hz 700 --at 1100,200 --title Game'
    Press-Ab
    Wait-Both $b 'the groups are still there: B'
    $null = Stop-SoundHUD
    Wait-Both $a 'SoundHUD exits: as before'
} catch {
    Check "the script came to its end: $_ at line $($_.InvocationInfo.ScriptLineNumber)" $false ''
}
foreach ($tone in $music, $chat) { if ($tone) { Set-Tone $tone unmute } }
Stop-Tones
$null = Stop-SoundHUD
Say "$wrong wrong"
