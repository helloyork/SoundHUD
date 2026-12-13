# The hotkeys on a real desktop: who has the keyboard before, during and after, and what happens when a UAC prompt or the
# lock screen comes while the wheel is held. Then Win+Shift+M, which mutes the program in front without the wheel and is
# also Windows' own "restore minimized windows": with mute.hotkey "none" Windows gets it back. For a virtual machine (see
# desk.ps1). Mutes are read by sessions.exe; the sound is the test program's own, 60 dB below full scale.
#
# Then the keys that features listen to, with the Mixbar of --check-keys (src/app/key_check.h): some that are held and still
# type, the volume keys taken from Windows and given back, "press a key", and Mixbar killed while it has the volume keys.
#
#   check-keys.ps1 -Bin <programs> -Out <folder> [-Secure]
#
# -Secure adds the prompt and the lock screen. Both need somebody outside: when <folder>\uac.txt or <folder>\locked.txt
# appears, let go of the keys there (release-keys.ps1 as SYSTEM on winsta0\winlogon), then press Esc or sign in.
param([Parameter(Mandatory)][string]$Bin, [Parameter(Mandatory)][string]$Out, [switch]$Secure)
. "$PSScriptRoot\desk.ps1" -Bin $Bin -Out $Out
$VK.M = 0x4D; $VK.RCtrl = 0xA3; $VK.V = 0x56; $VK.Caps = 0x14; $VK.Up = 0xAF; $VK.Mute = 0xAD; $VK.F8 = 0x77; $VK.F9 = 0x78; $VK.G = 0x47
Add-Type -Namespace Keys -Name Win -MemberDefinition '[DllImport("user32")] public static extern bool IsIconic(IntPtr h);'
try {
    $null = Stop-Mixbar
    Set-Panels @('volume', 'output') @{ volume = 100, 360, 560, 430; output = 520, 60, 344, 290 }
    Remove-Item "$MixbarData\mixbar.log" -ErrorAction SilentlyContinue
    Start-Mixbar
    $editor = Start-Program 'editor' '--at 1100,300 --title Editor'
    $front = { [Desk]::GetForegroundWindow() -eq $editor.MainWindowHandle }
    foreach ($k in 0x41, 0x42) { [Desk]::Tap($k) }
    Check 'what is typed goes to the text box' ((Get-Typed 'editor') -eq 'ab') (Get-Typed 'editor')

    # ---- the wheel, aimed with the mouse
    [Desk]::MoveTo(960, 540)
    Hold-Wheel
    Check 'the wheel opens, and the program keeps the front' ((Test-Wheel) -and (& $front)) (Get-Front)
    foreach ($k in 1..12) { [Desk]::Nudge(0, -12); Start-Sleep -Milliseconds 15 }
    Start-Sleep -Milliseconds 200
    Look 'keys-wheel-mouse' 'the wheel, the sector at the top chosen with the mouse, the pointer on it'
    $was = [Sound]::Defaults()[0]
    Release-Wheel
    $null = Wait-For { [Sound]::Defaults()[0] -ne $was } 3000
    Check 'letting go runs the sector the mouse is on' ([Sound]::Defaults()[0] -ne $was) ''
    Check 'the wheel closes' (Wait-For { -not (Test-Wheel) } 2000) ''
    [Desk]::Tap(0x43)
    Check 'the next key goes to the text box, and no Z did' ((Get-Typed 'editor') -eq 'abc') (Get-Typed 'editor')
    Check 'the Start menu did not open, and no key is held' ((& $front) -and -not (Get-KeysDown)) "$(Get-Front); held: $(Get-KeysDown)"

    # ---- scrolling with nothing chosen is the master volume, a percent for each notch
    $id = [Sound]::Defaults()[0]
    [Sound]::SetVolume($id, 0.5)
    [Desk]::MoveTo(960, 540)
    Hold-Wheel
    foreach ($k in 1..3) { [Desk]::Wheel(1); Start-Sleep -Milliseconds 80 }
    Start-Sleep -Milliseconds 300
    Look 'keys-wheel-volume' 'the wheel with 53 in the middle'
    Check 'three notches are three percent' ([Math]::Abs([Sound]::Volume($id) - 0.53) -lt 0.006) "$([Sound]::Volume($id))"
    [Desk]::Tap($VK.Esc); Release-Wheel; Start-Sleep -Milliseconds 300
    Check 'Esc closed the wheel and did not reach the text box' (-not (Test-Wheel) -and (& $front)) (Get-Front)

    # ---- the overlay over the text box: drag a panel, Esc, type
    Check 'the overlay opens' (Show-Overlay) ''
    Note "in front while it is open: $(Get-Front)"
    [Desk]::Tap(0x44)
    Start-Sleep -Milliseconds 200
    Check 'a key typed into the overlay does not reach the text box' ((Get-Typed 'editor') -eq 'abc') (Get-Typed 'editor')
    [Desk]::MoveTo(640, 80); Start-Sleep -Milliseconds 150  # on its title bar
    [Desk]::Button($true); [Desk]::Glide(640, 80, 920, 500, 400); Start-Sleep -Milliseconds 100; [Desk]::Button($false)
    Start-Sleep -Milliseconds 600
    Look 'keys-dragged' 'the output panel is further down and to the right, over the desktop'
    Check 'Esc puts it away' (Hide-Overlay) ''
    Check 'the text box has the keyboard again' (& $front) (Get-Front)
    foreach ($k in 0x58, 0x59, 0x5A) { [Desk]::Tap($k) }
    Check 'what is typed next arrives there: x, y and z too' ((Get-Typed 'editor') -eq 'abcxyz') (Get-Typed 'editor')
    Start-Sleep -Milliseconds 1500
    $moved = (Read-Shared "$MixbarData\state.json" | ConvertFrom-Json).overlay.places[0].panels | Where-Object { $_.id -eq 'output' }
    Check 'the new place is remembered' ($moved.x -gt 700 -and $moved.y -gt 300) "$($moved.x), $($moved.y)"
    $null = Show-Overlay
    Press-Overlay
    Check 'the hotkey closes it too' (Wait-For { -not (Test-Overlay) } 3000) ''
    Start-Sleep -Milliseconds 400
    [Desk]::Tap(0x31)
    Check 'and the text box has the keyboard again' ((Get-Typed 'editor') -eq 'abcxyz1') (Get-Typed 'editor')
    $null = Show-Overlay
    Click-At 1300 450
    Start-Sleep -Milliseconds 600
    Note "after a click beside the panels, on the editor: overlay $(Test-Overlay), in front $(Get-Front)"
    $null = Hide-Overlay
    Check 'no key is held' (-not (Get-KeysDown)) (Get-KeysDown)

    # ---- Win+Shift+M: the program in front is muted at once, without the wheel
    function Press-Mute { [Desk]::Down($VK.Win); [Desk]::Down($VK.Shift); Start-Sleep -Milliseconds 25; [Desk]::Tap($VK.M); [Desk]::Up($VK.Shift); [Desk]::Up($VK.Win) }
    # The Start menu and search, on Windows 10 and 11.
    function Test-Start { (Get-Front) -match '^(StartMenuExperienceHost|SearchHost|SearchApp|SearchUI|ShellExperienceHost) ' }
    function Wait-Session([string]$wanted) { $null = Wait-For { (Get-Session $loud.Id) -eq $wanted } 4000; Get-Session $loud.Id }
    $loud = Start-Program 'loud' '--hz 700 --at 1100,560 --title Loud'
    $inFront = { [Desk]::GetForegroundWindow() -eq $loud.MainWindowHandle }
    $now = Wait-Session '1.000'
    Check 'a program that plays a quiet sound is in front' (($now -eq '1.000') -and (& $inFront)) "$now; $(Get-Front)"
    $null = Get-NewLog
    Press-Mute
    $now = Wait-Session '1.000 MUTED'
    Check 'Win+Shift+M mutes it' ($now -eq '1.000 MUTED') $now
    Start-Sleep -Milliseconds 300
    Look 'keys-mute' 'a notice at the bottom: Loud, muted'
    Check 'the program keeps the front, the Start menu did not open' ((& $inFront) -and -not (Test-Start)) (Get-Front)
    Check 'no M reached its text box, and no key is held' (((Get-Typed 'loud') -eq '') -and -not (Get-KeysDown)) "typed '$(Get-Typed 'loud')'; held: $(Get-KeysDown)"
    Press-Mute
    $now = Wait-Session '1.000'
    Check 'a second press unmutes it' ($now -eq '1.000') $now
    Start-Sleep -Milliseconds 300
    Look 'keys-unmute' 'a notice at the bottom: Loud, unmuted'
    foreach ($l in (Get-NewLog) -split "`n") { if ($l -match 'mute|notice') { Say "             log  $l" } }
    Use-Sector 3
    $now = Wait-Session '1.000 MUTED'
    Check 'the sector mutes it too' ($now -eq '1.000 MUTED') $now
    Press-Mute
    $now = Wait-Session '1.000'
    Check 'and the hotkey unmutes what the sector muted: one switch' ($now -eq '1.000') $now
    [Desk]::Tap($VK.M)
    [Desk]::Down($VK.Shift); [Desk]::Tap($VK.M); [Desk]::Up($VK.Shift)
    Check 'M and Shift+M still type' ((Get-Typed 'loud') -eq 'mM') "typed '$(Get-Typed 'loud')'"
    Hold-Wheel
    Check 'the wheel still opens' (Test-Wheel) ''
    [Desk]::Tap($VK.Esc); Release-Wheel; Start-Sleep -Milliseconds 300
    Check 'and closes with Esc' (-not (Test-Wheel) -and (& $inFront)) (Get-Front)
    Check 'Win+Shift+X still opens the overlay' (Show-Overlay) ''
    Check 'and Esc puts it away' (Hide-Overlay) ''
    Check 'the session is as it was' ((Get-Session $loud.Id) -eq '1.000') (Get-Session $loud.Id)

    # ---- Win+M minimizes every window; Mixbar's Win+Shift+M must not bring them back
    $windows = @($loud.MainWindowHandle, $editor.MainWindowHandle)
    function Get-Minimized { @($windows | Where-Object { [Keys.Win]::IsIconic($_) }).Count }
    [Desk]::Down($VK.Win); Start-Sleep -Milliseconds 25; [Desk]::Tap($VK.M); [Desk]::Up($VK.Win)
    Check 'Win+M minimizes both windows' (Wait-For { (Get-Minimized) -eq 2 } 3000) "$(Get-Minimized) of 2; in front $(Get-Front)"
    Start-Sleep -Milliseconds 500
    $null = Get-NewLog
    Press-Mute
    Start-Sleep -Milliseconds 1200
    Check 'Win+Shift+M restores none of them' ((Get-Minimized) -eq 2) "$(Get-Minimized) of 2 minimized"
    Check 'releasing Win did not open the Start menu, and no key is held' (-not (Test-Start) -and -not (Get-KeysDown)) "$(Get-Front); held: $(Get-KeysDown)"
    Look 'keys-minimized' 'the desktop with both windows minimized, perhaps a notice about the program in front'
    $said = (Get-NewLog) -split "`n" | Where-Object { $_ -match 'mute|notice' }
    foreach ($l in $said) { Say "             log  $l" }
    # In front was the desktop, which is Explorer's. Should it have had a sound, it is given back.
    if ($said -match 'mute=1') { Press-Mute; Start-Sleep -Milliseconds 800; foreach ($l in (Get-NewLog) -split "`n") { if ($l -match 'mute=') { Note "unmuted again: $l" } } }
    Check 'and the program''s session is as it was' ((Get-Session $loud.Id) -eq '1.000') (Get-Session $loud.Id)

    # ---- mute.hotkey "none": Win+Shift+M is Windows' again
    $null = Stop-Mixbar
    [IO.File]::WriteAllText("$MixbarData\settings.json", '{ "mute": { "hotkey": "none" } }')
    Start-Mixbar
    $started = (Get-NewLog) -split "`n" | Where-Object { $_ -match ' started ' } | Select-Object -Last 1
    Check 'started again with mute.hotkey none' ($started -match 'mute on no hotkey') $started
    Press-Mute
    Check 'with none, Win+Shift+M reaches Windows: the windows come back' (Wait-For { (Get-Minimized) -eq 0 } 4000) "$(Get-Minimized) of 2 still minimized; in front $(Get-Front)"
    Start-Sleep -Milliseconds 500
    Check 'releasing Win did not open the Start menu, no key is held' (-not (Test-Start) -and -not (Get-KeysDown)) "$(Get-Front); held: $(Get-KeysDown)"
    $said = Get-NewLog
    Check 'and nothing was muted' (((Get-Session $loud.Id) -eq '1.000') -and -not ($said -match 'mute hotkey')) "$(Get-Session $loud.Id); $(($said -split "`n") -match 'mute' -join ' / ')"
    Look 'keys-none' 'both windows back where they were: Editor and Loud'
    Set-Front $loud.MainWindowHandle
    Hold-Wheel
    Check 'with none the wheel opens' (Test-Wheel) ''
    [Desk]::Tap($VK.Esc); Release-Wheel; Start-Sleep -Milliseconds 300
    Check 'and closes' (-not (Test-Wheel)) ''
    Check 'with none Win+Shift+X opens the overlay' (Show-Overlay) ''
    Check 'and Esc puts it away' (Hide-Overlay) ''
    $null = Stop-Mixbar
    Remove-Item "$MixbarData\settings.json"
    Start-Mixbar
    $started = (Get-NewLog) -split "`n" | Where-Object { $_ -match ' started ' } | Select-Object -Last 1
    Check 'without the entry it is Win+Shift+M again' ($started -match 'mute on Win\+Shift\+M') $started
    Stop-Process -Id $loud.Id -ErrorAction SilentlyContinue
    Set-Front $editor.MainWindowHandle
    Check 'no key is held at the end' (-not (Get-KeysDown)) (Get-KeysDown)

    # ---- keys for features: what --check-keys hears, in its words
    function Get-Heard([int]$ms = 200) { Start-Sleep -Milliseconds $ms; @((Get-NewLog) -split "`n" | Where-Object { $_ -match ' keys: ' } | ForEach-Object { ($_ -split ' keys: ', 2)[1].Trim() }) -join ', ' }
    function Check-Heard([string]$what, [string]$wanted, [int]$ms = 200) { $heard = Get-Heard $ms; Check $what ($heard -eq $wanted) $heard }
    function Test-Same([float]$a, [float]$b) { [Math]::Abs($a - $b) -lt 0.004 }
    $null = Stop-Mixbar
    Start-Mixbar '--check-keys'
    Check-Heard 'it takes the volume keys' 'take'
    Set-Front $editor.MainWindowHandle
    $typed = Get-Typed 'editor'
    foreach ($i in 1..3) { [Desk]::Down($VK.V); Start-Sleep -Milliseconds 30 }
    Check-Heard 'V goes down once, however often it repeats' 'v down'
    [Desk]::Up($VK.V)
    Check-Heard 'and up' 'v up'
    Check 'the text box got every one of them' ((Get-Typed 'editor') -eq "${typed}vvv") (Get-Typed 'editor')
    [Desk]::Down($VK.RCtrl)
    Check-Heard 'right Ctrl by itself' 'rctrl down' 1000
    Check 'and the system has it too' ([Desk]::Held($VK.RCtrl)) (Get-KeysDown)
    [Desk]::Up($VK.RCtrl)
    Check-Heard 'and up' 'rctrl up'
    [Desk]::Tap($VK.Ctrl)
    Check-Heard 'left Ctrl is another key' ''
    [Desk]::Tap($VK.Caps); [Desk]::Tap($VK.Caps)
    Check-Heard 'Caps Lock, twice' 'capslock down, capslock up, capslock down, capslock up'
    Hold-Wheel
    Check 'the wheel opens while left Shift is held for something else' (Test-Wheel) ''
    Check-Heard 'and left Shift is down for both' 'lshift down'
    [Desk]::Tap($VK.Esc); Release-Wheel
    Check-Heard 'up again' 'lshift up'

    $id = [Sound]::Defaults()[0]
    [Sound]::SetMuted($id, $false); [Sound]::SetVolume($id, 0.5)
    foreach ($i in 1..3) { [Desk]::Down($VK.Up); Start-Sleep -Milliseconds 30 }
    [Desk]::Up($VK.Up); [Desk]::Tap($VK.Mute)
    Check-Heard 'the volume keys are Mixbar''s, with each repeat' 'took volumeup, took volumeup again, took volumeup again, took volumemute'
    Check 'Windows did not change the volume' ((Test-Same ([Sound]::Volume($id)) 0.5) -and -not [Sound]::Muted($id)) "$([Sound]::Volume($id)), muted $([Sound]::Muted($id))"
    Look 'keys-taken' 'no volume display of Windows anywhere'
    [Desk]::Tap($VK.F9)
    Check-Heard 'they are given back' 'gave back'
    [Desk]::Tap($VK.Up)
    Check 'and Windows has them again' (Wait-For { [Sound]::Volume($id) -gt 0.51 } 2000) "$([Sound]::Volume($id))"
    Check-Heard 'without Mixbar hearing of it' ''
    [Sound]::SetVolume($id, 0.5)
    # Taken while one is down: Windows gets the release of what it has seen go down.
    [Desk]::Down($VK.Up); [Desk]::Tap($VK.F9); [Desk]::Up($VK.Up)
    Check-Heard 'taken while one is down, which is not heard' 'take'
    Check 'and that one is up for Windows' (-not [Desk]::Held($VK.Up)) (Get-KeysDown)
    Start-Sleep -Milliseconds 300
    [Sound]::SetVolume($id, 0.5)

    $typed = Get-Typed 'editor'
    [Desk]::Tap($VK.F8); [Desk]::Tap($VK.G)
    Check-Heard 'press a key: G' 'ask, picked g'
    Check 'it was not typed' ((Get-Typed 'editor') -eq $typed) (Get-Typed 'editor')
    [Desk]::Tap($VK.G)
    Check 'the next one is' ((Get-Typed 'editor') -eq "${typed}g") (Get-Typed 'editor')
    [Desk]::Tap($VK.F8); [Desk]::Tap($VK.Win); Start-Sleep -Milliseconds 600
    Check-Heard 'press a key: Win' 'ask, picked lwin'
    Check 'the Start menu did not open' (-not (Test-Start) -and (& $front)) (Get-Front)
    [Desk]::Tap($VK.F8); [Desk]::Tap($VK.RCtrl)
    Check-Heard 'press a key: right Ctrl, which is not held then' 'ask, picked rctrl'
    [Desk]::Tap($VK.F8); [Desk]::Tap($VK.Up)
    Check-Heard 'press a key: volume up, which is not taken then' 'ask, picked volumeup'
    Check 'nor does it change the volume' (Test-Same ([Sound]::Volume($id)) 0.5) "$([Sound]::Volume($id))"
    [Desk]::Tap($VK.F8); [Desk]::Tap($VK.Esc)
    Check-Heard 'Esc is a no' 'ask, picked none'
    [Desk]::Tap($VK.F8); Click-At 1300 450
    Check-Heard 'so is a click' 'ask, picked none'
    [Desk]::Tap($VK.F8); Start-Sleep -Milliseconds 9000
    Check-Heard 'nine seconds are none' 'ask'
    Check-Heard 'ten are' 'picked none' 2000
    Hold-Wheel
    [Desk]::Tap($VK.F8)
    Check-Heard 'while the wheel is open nothing is asked' 'lshift down, ask, picked none'
    Check 'and the wheel stays' (Test-Wheel) ''
    [Desk]::Tap($VK.Esc); Release-Wheel
    Check-Heard 'up again' 'lshift up'

    # Mixbar does not come to its end but is killed, with the volume keys taken and one of them down.
    [Desk]::Down($VK.Up)
    Stop-Process -Id $script:mixbar.Id -Force
    $null = Wait-For { -not (Get-Process mixbar -ErrorAction SilentlyContinue) } 5000
    [Desk]::Up($VK.Up)
    [Sound]::SetVolume($id, 0.5)
    [Desk]::Tap($VK.Up)
    Check 'the volume keys are Windows'' when Mixbar was killed' (Wait-For { [Sound]::Volume($id) -gt 0.51 } 2000) "$([Sound]::Volume($id))"
    [Sound]::SetVolume($id, 0.5)
    Check 'and no key is held' (-not (Get-KeysDown)) (Get-KeysDown)
    Start-Mixbar $(if ($Secure) { '--check-keys' } else { '' })

    if ($Secure) {
        function Check-After([string]$what) {
            Start-Sleep -Milliseconds 1500
            Check "after $what no key is held" (-not (Get-KeysDown)) (Get-KeysDown)
            Set-Front $editor.MainWindowHandle
            $typed = Get-Typed 'editor'
            [Desk]::Tap(0x32)
            Check "after $what a key is that key alone" ((Get-Typed 'editor') -eq "${typed}2") (Get-Typed 'editor')
            Hold-Wheel
            Check "after $what the wheel opens at the first press" (Test-Wheel) ''
            Look "keys-after-$what" 'the wheel, as ever'
            [Desk]::Tap($VK.Esc); Release-Wheel; Start-Sleep -Milliseconds 300
            Check "after $what the overlay opens too" (Show-Overlay) ''
            Check "after $what Esc puts it away" (Hide-Overlay) ''
            foreach ($l in (Get-NewLog) -split "`n") { if ($l -match 'wheel|overlay') { Say "             log  $l" } }
            [Desk]::Tap($VK.RCtrl)
            Check-Heard "after $what right Ctrl goes down and up once" 'rctrl down, rctrl up'
        }
        # Right Ctrl is held for a feature while the wheel is open, and let go of where Mixbar cannot see it.
        function Hold-Both {
            Set-Front $editor.MainWindowHandle
            $null = Get-NewLog
            Hold-Wheel
            Check 'the wheel is open' (Test-Wheel) ''
            [Desk]::Down($VK.RCtrl)
            Check-Heard 'and right Ctrl is held' 'lshift down, rctrl down'
        }
        function Check-LetGo {
            $heard = Get-Heard 500
            Check 'and the held keys are up for the feature' ((@($heard -split ', ' | Sort-Object) -join ', ') -eq 'lshift up, rctrl up') $heard
        }
        Hold-Both
        # From another process: this one would wait for the answer.
        $asks = Start-Process powershell '-NoProfile -WindowStyle Hidden -Command "Start-Process cmd.exe /c -Verb RunAs"' -WindowStyle Hidden -PassThru
        $prompt = Wait-For { Get-Process consent -ErrorAction SilentlyContinue } 15000
        Check 'a UAC prompt comes' $prompt ''
        Check 'the wheel closes by itself' (Wait-For { -not (Test-Wheel) } 3000) ''
        Check-LetGo
        [IO.File]::WriteAllText("$Out\uac.txt", 'let go of the keys, then Esc')
        Check 'the prompt was cancelled' (Wait-For { -not (Get-Process consent -ErrorAction SilentlyContinue) } 120000) ''
        Check-After 'the prompt'

        Hold-Both
        $null = [Desk]::LockWorkStation()
        $locked = Wait-For { Get-Process LogonUI -ErrorAction SilentlyContinue } 15000
        Check 'the machine locks' $locked ''
        Check 'the wheel closes by itself' (Wait-For { -not (Test-Wheel) } 3000) ''
        Check-LetGo
        [IO.File]::WriteAllText("$Out\locked.txt", 'let go of the keys, then sign in')
        Check 'somebody signed in again' (Wait-For { -not (Get-Process LogonUI -ErrorAction SilentlyContinue) } 180000) ''
        Check-After 'the lock screen'
    }
} catch {
    Check "the script came to its end: $_ at line $($_.InvocationInfo.ScriptLineNumber)" $false ''
} finally {
    try { foreach ($k in $VK.Values) { if ([Desk]::Held($k)) { [Desk]::Up($k) } } } catch { }
    Stop-Tones
    [IO.File]::WriteAllText("$Out\log.txt", (Read-Shared "$MixbarData\mixbar.log"))
    Say "$script:wrong wrong"
}
