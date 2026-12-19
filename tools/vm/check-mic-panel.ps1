# Push to talk with a real key, the mute from the real wheel, and the microphone panel, its widget and the voice memo on a
# composed screen. For a virtual machine with Steam's two virtual devices, with admin.ps1 running there and somebody outside
# (prepare.ps1 does all of that). Mute and sound are read from Core Audio by desk.cs, which has none of SoundHUD's code.
#
#   check-mic-panel.ps1 -Bin <programs> -Out <folder>                 seven minutes; results in <folder>\result.txt
#   check-mic-panel.ps1 -Bin <programs> -Out <folder> -Step talk      one part of it: wheel, talk, secure, gone, killed, first, key
#                                                                     or privacy
#   check-mic-panel.ps1 -Bin <programs> -Out <folder> -Step signoff   with push to talk on, signs out of Windows; with
#                                                                     -Restart it restarts the machine
#   check-mic-panel.ps1 -Bin <programs> -Out <folder> -Step signed-on in the next session: the microphone is open
#
# The machine may have NO OTHER recording device: its own can be somebody's real microphone, by way of the host. Disable it
# first ("off <id>" for admin.ps1). While there is one, this refuses to begin. SoundHUD runs as a user starts it, without
# arguments: with any, it would know no microphone at all.
#
# The pictures (look) are for somebody who looks at them: above all the glyphs of the microphone, which Windows 10 has in
# another font. ASCII only, see desk.ps1.
param(
    [Parameter(Mandatory)][string]$Bin,
    [Parameter(Mandatory)][string]$Out,
    [ValidateSet('all', 'wheel', 'talk', 'secure', 'gone', 'killed', 'first', 'key', 'privacy', 'signoff', 'signed-on')][string]$Step = 'all',
    [switch]$Restart
)
. "$PSScriptRoot\desk.ps1" -Bin $Bin -Out $Out
. "$PSScriptRoot\settings.ps1"
$virtual = @([Sound]::Inputs() | Where-Object { $_ -match '\|.*\((\d+- )?Steam Streaming Microphone\)$' })
$real = @([Sound]::Inputs() | Where-Object { $_ -notin $virtual })
if ($real) { Refuse "disable these recording devices first, they may be somebody's microphone: $($real -join ', ')" }
if (-not $virtual) { Refuse 'the virtual microphone is not there: see add-device.ps1' }
$microphone, $name = $virtual[0] -split '\|'
$into = @([Sound]::Outputs() | Where-Object { $_.EndsWith($name.Substring($name.IndexOf('('))) } | ForEach-Object { ($_ -split '\|')[0] })[0]
$all = @($virtual | ForEach-Object { ($_ -split '\|')[0] })
# Nobody is to hear what is listened to here. And the virtual pair hands on bytes, not sound: with another format than its own
# the microphone gives noise at full scale.
$silent = @([Sound]::Outputs() | Where-Object { $_ -match '\|.*\((\d+- )?Steam Streaming Speakers\)$' } | ForEach-Object { ($_ -split '\|')[0] })[0]
if (-not $silent) { Refuse 'there is no virtual output: see add-device.ps1' }
[Sound]::SetDefault($silent)
if ([Sound]::Format($microphone) -ne '44100 Hz, 32 bit, 1 channels') { Refuse "the virtual microphone has another format: $([Sound]::Format($microphone))" }
$F13 = 0x7C
$keyAt = 280, 136  # the button for the key on the panel Settings, from its corner
$panel = 100, 60, 340, 232
$screen = 60, 40, 1800, 420  # the panel and the widget

function Set-Up([string]$key = '', [string]$open = '"mic"') {
    $null = New-Item -ItemType Directory -Force $SoundHUDData
    [IO.File]::WriteAllText("$SoundHUDData\settings.json", '{ "wheel": { "sectors": ["mic.mute", "memo", "mic.test", "input", "overlay"] }, "mic": { "pushToTalk": "' + $key + '" },' +
        ' "replay": { "folder": "' + "$Out\memos".Replace('\', '\\') + '" } }')
    [IO.File]::WriteAllText("$SoundHUDData\state.json", ('{ "overlay": { "open": [' + $open + '], "places": [ { "width": 1920, "height": 1080, "dpi": 96, "panels": [ { "id": "mic", "x": 100, "y": 60, "w": 340, "h": 232, "collapsed": false } ] } ] },' +
        ' "widgets": { "hidden": false, "all": [ { "id": 1, "type": "microphone", "settings": { "show": "always" } } ], "arrangements": [ { "monitors": [ { "x": 0, "y": 0, "width": 1920, "height": 1080, "dpi": 96 } ],' +
        ' "places": [ { "id": 1, "monitor": 0, "x": 1500, "y": 80, "w": 136, "h": 48 } ] } ] } }'))
    $script:logRead = 0
    Remove-Item "$SoundHUDData\soundhud.log" -ErrorAction SilentlyContinue
}
function Is-Muted { [Sound]::Muted($microphone) }
function Wait-Muted([bool]$muted, [string]$what, [int]$ms = 3000) { Check $what (Wait-For { (Is-Muted) -eq $muted } $ms) }
# From the key to the device, in milliseconds, with nothing in between but Windows.
function Press-Talk([int]$times) {
    $all = foreach ($i in 1..$times) {
        $clock = [Diagnostics.Stopwatch]::StartNew()
        [Desk]::Down($F13)
        while ((Is-Muted) -and $clock.ElapsedMilliseconds -lt 2000) { }
        $clock.Elapsed.TotalMilliseconds
        Start-Sleep -Milliseconds 120
        [Desk]::Up($F13)
        $null = Wait-For { Is-Muted } 2000
    }
    @($all | Sort-Object)
}
function Start-Here { Start-SoundHUD }
function Start-Voice { $null = Start-Tone 'voice' "--device $into --exclusive 44100x1 --seconds 600 --hz 1000 --db -50" }

function Test-Wheel-And-Panel {
    Say '-- the mute, from the wheel'
    Set-Up
    Start-Here
    Look 'mic-widget' 'the widget: a disc in the accent color with a microphone, nothing beside it' @(1440, 60, 260, 100)
    Use-Sector 0
    Wait-Muted $true 'the first sector mutes it'
    Check 'and every other recording device' (-not @($all | Where-Object { -not [Sound]::Muted($_) })) "$($all.Count) of them"
    Look-WhenSaid 'mic-notice' 'Microphone: Muted' 'a notice: Microphone, Muted; the widget is dark, with a red ring and a red microphone, crossed out'
    Hold-Wheel; Steer 0; Look 'mic-wheel' 'the sector is lit and says Unmute mic'; [Desk]::Tap($VK.Esc); Release-Wheel
    Use-Sector 0
    Wait-Muted $false 'and opens it again'
    Check 'the overlay' (Show-Overlay)
    Start-Sleep -Milliseconds 1200
    Look 'mic-panel' 'the panel, with the level on the slider, and Windows'' sign for the microphone by the clock' @(0, 0, 0, 0)
    Click-At ($panel[0] + 170) ($panel[1] + 64)
    Wait-Muted $true 'the button on the panel mutes'
    Look 'mic-panel-muted' 'the button is red all over and says Unmute' $screen
    Click-At ($panel[0] + 170) ($panel[1] + 64)
    Wait-Muted $false 'and opens it'
    Check 'and it goes away' (Hide-Overlay)

    Say '-- the voice memo'
    Use-Sector 1
    Start-Sleep -Milliseconds 2500
    Look 'mic-memo' 'at the bottom: a red dot, Voice memo and the time, above the taskbar' @(560, 900, 800, 180)
    Use-Sector 0
    Start-Sleep -Milliseconds 500
    Look 'mic-memo-notice' 'the notice Muted above it, and the line says Muted' @(560, 860, 800, 220)
    Use-Sector 0
    Use-Sector 1
    Check 'saved' (Wait-For { @(Get-ChildItem "$Out\memos" -Filter *.wav -ErrorAction SilentlyContinue).Count -eq 1 } 4000)
    $null = Stop-SoundHUD
}

function Test-Talk {
    Say '-- push to talk, with F13'
    Set-Up 'f13'
    Start-Here
    Wait-Muted $true 'muted until the key is held'
    Look 'mic-waiting' 'the widget is dark, with a grey ring and a grey microphone, crossed out' @(1440, 60, 260, 100)
    $times = Press-Talk 30
    Check 'a real key opens it in less than 50 ms' ($times[27] -lt 50) ('{0:0.0} ms in the middle, {1:0.0} at most' -f $times[15], $times[29])
    [Desk]::Down($F13)
    Start-Sleep -Milliseconds 400
    Look 'mic-talking' 'the widget: the accent color, with a ring round it' @(1440, 60, 260, 100)
    Use-Sector 0
    Wait-Muted $true 'muted by hand while the key is held: that wins'
    [Desk]::Up($F13)
    Use-Sector 0
    Start-Sleep -Milliseconds 500
    Check 'and it waits for the key again' (Is-Muted)

    # What a program that records gets: from the key to the first sound in it, and from letting go to the last.
    [Sound+Ear]::Open($microphone)
    Start-Sleep -Milliseconds 1500
    $quiet = [Sound+Ear]::Between(([Sound+Ear]::Now() - 1000), [Sound+Ear]::Now(), 0.0005)
    Check 'a program that records hears nothing while it waits' ($quiet -match '^0 ms of sound, [1-9]') "$quiet; $([Sound+Ear]::Said)"
    $recorded = @(); $delivered = @(); $tails = @()
    foreach ($i in 1..20) {
        $down = [Sound+Ear]::Now(); [Desk]::Down($F13)
        Start-Sleep -Milliseconds 600
        $up = [Sound+Ear]::Now(); [Desk]::Up($F13)
        Start-Sleep -Milliseconds 900
        $first = [Sound+Ear]::First($down, 0.001, $true)
        $recorded += $first[0]; $delivered += $first[1]
        $tails += [Sound+Ear]::First($up, 0.0005, $false)[0]
    }
    $a = $recorded | Sort-Object; $b = $delivered | Sort-Object; $c = $tails | Sort-Object
    Check 'what is said 100 ms after the key is heard, each time' ($a[0] -gt -1 -and $a[19] -lt 100) ('from the key to the first sound in the recording {0:0} ms in the middle, {1:0} at least, {2:0} at most; until a program has it {3:0} and {4:0} at most' -f $a[10], $a[0], $a[19], $b[10], $b[19])
    Check 'it is open for a moment after letting go, and silent after half a second at most' ($c[0] -gt 100 -and $c[19] -lt 500) ('{0:0} ms in the middle, {1:0} at least, {2:0} at most' -f $c[10], $c[0], $c[19])
    [Sound+Ear]::Close()
    $null = Stop-SoundHUD

    Say '-- push to talk with a key that types'
    Set-Up 'v'
    Start-Here
    Wait-Muted $true 'muted until V is held'
    $editor = Start-Program 'editor' '--at 900,300 --title Editor'
    Check 'the text box is in front' ((Get-Front) -match '^editor ') (Get-Front)
    foreach ($i in 1..4) { [Desk]::Down(0x56); Start-Sleep -Milliseconds 40 }
    Wait-Muted $false 'V opens it'
    Check 'and the text box gets each V too' ((Get-Typed 'editor') -eq 'vvvv') (Get-Typed 'editor')
    [Desk]::Up(0x56)
    Wait-Muted $true 'let go of, it is muted'
    foreach ($k in 0x41, 0x42) { [Desk]::Tap($k) }
    Check 'other keys type as ever' ((Get-Typed 'editor') -eq 'vvvvab' -and (Is-Muted)) (Get-Typed 'editor')
    Stop-Process -Id $editor.Id -ErrorAction SilentlyContinue
    $null = Stop-SoundHUD
    Wait-Muted $false 'SoundHUD has ended: it is open'
}

# Where the hook sees nothing: on the desktops of the prompt and of the lock screen. The key is let go of there.
function Test-Secure {
    Say '-- a UAC prompt and the lock screen while the key is held'
    Set-Up 'f13'
    Start-Here
    Wait-Muted $true 'muted until the key is held'
    foreach ($what in 'uac', 'locked') {
        [Desk]::Down($F13)
        Wait-Muted $false 'held'
        if ($what -eq 'uac') { Check 'a UAC prompt comes' (Show-Prompt) }
        else { $null = [Desk]::LockWorkStation(); Check 'the machine locks' (Wait-For { Get-Process LogonUI -ErrorAction SilentlyContinue } 15000) }
        Check 'it is muted there, with nobody letting go of the key' (Wait-For { Is-Muted } 5000)
        Check 'and it is over' (Wait-Outside $what)
        Check 'still muted afterwards' (Is-Muted)
        [Desk]::Down($F13); Wait-Muted $false 'the key works again'
        [Desk]::Up($F13); Wait-Muted $true 'and muted when it is let go of'
    }
    $null = Stop-SoundHUD
}

function Test-Gone {
    Say '-- the microphone goes away and comes back'
    Set-Up 'f13'
    Start-Here
    Wait-Muted $true 'muted until the key is held'
    $null = Ask-Admin "off $microphone"
    Start-Sleep -Milliseconds 2500
    [Desk]::Down($F13)
    Start-Sleep -Milliseconds 300
    $null = Ask-Admin "on $microphone"
    Check 'the microphone comes back while the key is held, and is open' (Wait-For { ([Sound]::Inputs() -join ' ').Contains($microphone) -and -not (Is-Muted) } 15000)
    [Desk]::Up($F13)
    Wait-Muted $true 'and muted when it is let go of'
    $null = Ask-Admin 'restart-audio'
    Start-Sleep -Milliseconds 3000
    Check 'the audio service has been restarted: still muted' (Is-Muted)
    [Desk]::Down($F13); Wait-Muted $false 'the key opens it' 5000
    [Desk]::Up($F13); Wait-Muted $true 'and lets it go'
    $null = Stop-SoundHUD
    Wait-Muted $false 'SoundHUD has ended: it is open'
}

function Test-Killed {
    Say '-- SoundHUD is killed'
    Set-Up 'f13'
    Start-Here
    Wait-Muted $true 'muted until the key is held'
    Stop-Process -Id $script:soundhud.Id -Force
    Start-Sleep -Milliseconds 800
    Check 'killed while it waits: muted still' (Is-Muted)
    Start-Here
    Wait-Muted $true 'the next start has the key again'
    # Killed while the key is held: open, until the next start.
    [Desk]::Down($F13)
    Wait-Muted $false 'held'
    Stop-Process -Id $script:soundhud.Id -Force
    Start-Sleep -Milliseconds 800
    [Desk]::Up($F13)
    Check 'killed while the key is held: the microphone stays open' (-not (Is-Muted))
    Start-Here
    Wait-Muted $true 'the next start mutes it again'
    Check 'SoundHUD ends' (Stop-SoundHUD)
    Wait-Muted $false 'and gives the microphone back'

    # The same with a microphone that was muted before push to talk, which has been switched off when SoundHUD starts again.
    [Sound]::SetMuted($microphone, $true)
    Start-Here
    Start-Sleep -Milliseconds 800
    [Desk]::Down($F13)
    Wait-Muted $false 'muted before push to talk: the key opens it'
    Stop-Process -Id $script:soundhud.Id -Force
    Start-Sleep -Milliseconds 800
    [Desk]::Up($F13)
    $text = [IO.File]::ReadAllText("$SoundHUDData\settings.json")
    [IO.File]::WriteAllText("$SoundHUDData\settings.json", $text.Replace('"pushToTalk": "f13"', '"pushToTalk": ""'))
    Start-Here
    Wait-Muted $true 'the next start, without a key, makes it what it was: muted'
    Look-WhenSaid 'mic-after-kill' 'Microphone: Muted' 'a notice: Microphone, Muted'
    Check 'SoundHUD ends again' (Stop-SoundHUD)
    Check 'and it stays what it was' (Is-Muted)
    [Sound]::SetMuted($microphone, $false)
}

# The key is down while SoundHUD starts, and again as a keyboard repeats it; then somebody lets go of it, early or late. Whatever
# SoundHUD has heard of that, the microphone must not stay open, and the next press has to work.
function Test-First {
    Say '-- the key in the first second'
    Set-Up 'f13'
    foreach ($letGo in 60, 200, 500, 1200, 2500) {
        $clock = [Diagnostics.Stopwatch]::StartNew()
        $was = Is-Muted
        $said = @()
        [Desk]::Down($F13)
        Start-Process "$Bin\soundhud.exe" -WorkingDirectory $env:USERPROFILE
        $started = $clock.ElapsedMilliseconds
        $next = 500
        $down = $true
        while ($clock.ElapsedMilliseconds -lt $started + $letGo + 1500) {
            $at = $clock.ElapsedMilliseconds - $started
            if ($down -and $at -ge $letGo) { [Desk]::Up($F13); $down = $false; $said += "let go $at" }
            if ($down -and $at -ge $next) { [Desk]::Down($F13); $next = $at + 33 }
            $now = Is-Muted
            if ($now -ne $was) { $said += "$(if ($now) { 'muted' } else { 'open' }) $at"; $was = $now }
            Start-Sleep -Milliseconds 2
        }
        Check "held from before the start, let go of after $letGo ms: muted" (Is-Muted) "ms after the start: $($said -join ', ')"
        $null = Find-SoundHUD
        [Desk]::Down($F13)
        Wait-Muted $false 'the next press opens it'
        [Desk]::Up($F13)
        Wait-Muted $true 'and letting go mutes it'
        $null = Stop-SoundHUD
        Wait-Muted $false 'SoundHUD has ended: it is open'
    }
}

# The key for push to talk is chosen in the panel Settings, by pressing it.
function Test-Key {
    Say '-- choosing the key'
    Set-Up
    Set-Panels @('settings') @{ settings = 100, 60, 380, 280 }
    Start-Here
    $null = Show-Overlay
    Look 'mic-settings' 'the panel Settings with the line Push to talk and a button that says None' @(80, 40, 460, 340)
    $at = (100 + $keyAt[0]), (60 + $keyAt[1])
    function Choose([int]$key, [string]$name, [switch]$Asking) {
        if (-not $Asking) { Click-At $at[0] $at[1] }
        Start-Sleep -Milliseconds 400
        Look "mic-key-$name-asked" 'the button asks for a key' @(80, 40, 460, 340)
        [Desk]::Tap($key)
        Start-Sleep -Milliseconds 900
        Look "mic-key-$name" "the button says $name" @(80, 40, 460, 340)
    }
    function Get-Key { ((Read-Shared "$SoundHUDData\settings.json") | ConvertFrom-Json).mic.pushToTalk }
    Choose 0xA3 'rctrl'
    Check 'right Ctrl is chosen' ((Get-Key) -eq 'rctrl') (Get-Key)
    Wait-Muted $true 'and the microphone muted at once'
    Check 'right Ctrl is not held' (-not [Desk]::Held(0xA3))
    Choose 0xAF 'volumeup'
    Check 'a volume key cannot be it' ((Get-Key) -eq 'rctrl') (Get-Key)
    Choose 0x1B 'esc' -Asking  # after a key that cannot be it, the button goes on asking
    Check 'Esc leaves it as it was, and the overlay open' ((Get-Key) -eq 'rctrl' -and (Test-Overlay)) (Get-Key)
    Choose 0x14 'capslock'
    Check 'Caps Lock is chosen' ((Get-Key) -eq 'capslock') (Get-Key)
    $null = Hide-Overlay
    [Desk]::Down(0x14); Wait-Muted $false 'held, it opens the microphone'
    [Desk]::Up(0x14); Wait-Muted $true 'and lets it go'
    if ([Console]::CapsLock) { [Desk]::Tap(0x14); Start-Sleep -Milliseconds 400 }
    Check 'SoundHUD ends' (Stop-SoundHUD)
    Wait-Muted $false 'and gives the microphone back'
}

# "Let desktop apps access your microphone" in the privacy settings, which is off.
function Test-Privacy {
    Say '-- no access to the microphone for desktop apps'
    Set-Up
    if (-not (Get-Process voice -ErrorAction SilentlyContinue)) { Start-Voice }
    try {
        Set-Access $false
        Start-Here
        $null = Show-Overlay
        Start-Sleep -Milliseconds 1500
        Look 'privacy-panel' 'the panel says that there is no access to the microphone' $screen
        Click-At ($panel[0] + 250) ($panel[1] + 162); Start-Sleep -Milliseconds 1500
        Look 'privacy-test' 'after a click on Test' $screen
        Click-At ($panel[0] + 90) ($panel[1] + 162); Start-Sleep -Milliseconds 1500
        Look 'privacy-listen' 'after a click on Listen' $screen
        $null = Hide-Overlay
        Use-Sector 1; Start-Sleep -Milliseconds 1500
        Look 'privacy-memo' 'what the voice memo says' @(560, 860, 800, 220)
        Start-Sleep -Milliseconds 1500
        if (@(Get-ChildItem "$Out\memos" -Filter *.wav -ErrorAction SilentlyContinue | Where-Object { $_.LastWriteTime -gt (Get-Date).AddSeconds(-6) })) { Note 'a memo is being recorded'; Use-Sector 1; Start-Sleep -Milliseconds 1200; Look 'privacy-memo-saved' 'what it says when it ends' @(560, 860, 800, 220) }
        Use-Sector 0
        Wait-Muted $true 'the mute works without access'
        Use-Sector 0
        Wait-Muted $false 'and back'
        Set-Access $true
        $null = Show-Overlay
        Start-Sleep -Milliseconds 2500
        Look 'privacy-allowed' 'allowed again: the level moves' $screen
        $null = Hide-Overlay
        Set-Access $false
        $null = Show-Overlay
        Start-Sleep -Milliseconds 1500
        Look 'privacy-again' 'taken away from a SoundHUD that runs: the panel says so' $screen
        $null = Hide-Overlay
        foreach ($l in (Get-NewLog) -split "`n") { if ($l -match 'permission|capture|memo|listen|0x8') { Say "             log  $l" } }
    } finally { Set-Access $true }
    $null = Stop-SoundHUD
}

foreach ($id in $all) { [Sound]::SetMuted($id, $false) }
if ($Step -ne 'signed-on') { [Sound]::SetDefault($microphone) }
try {
    Note "$([Environment]::OSVersion.Version), $env:USERNAME, $([Desk]::Elevation($PID)), step $Step, $($all.Count) recording devices"
    switch ($Step) {
        'signed-on' {
            Check 'SoundHUD does not run yet' (-not (Get-Process soundhud -ErrorAction SilentlyContinue))
            foreach ($id in $all) { Check 'nothing is muted after signing in, without SoundHUD' (-not [Sound]::Muted($id)) $id }
            return
        }
        'signoff' {
            Set-Up 'f13'
            Start-Here
            Wait-Muted $true 'push to talk mutes the microphone'
            Say "$script:wrong wrong"
            Leave-Session -Restart:$Restart
        }
    }
    Start-Voice
    if ($Step -in 'all', 'wheel') { Test-Wheel-And-Panel }
    if ($Step -in 'all', 'talk') { Test-Talk }
    if ($Step -in 'all', 'secure') { Test-Secure }
    if ($Step -in 'all', 'gone') { Test-Gone }
    if ($Step -in 'all', 'killed') { Test-Killed }
    if ($Step -in 'all', 'first') { Test-First }
    if ($Step -in 'all', 'key') { Test-Key }
    if ($Step -in 'all', 'privacy') { Test-Privacy }
    $log = Read-Shared "$SoundHUDData\soundhud.log"
    Check 'nothing in the last log is a failure' ($Step -in 'all', 'privacy' -or $log -notmatch 'could not|refused|0x8') (($log -split "`n" | Where-Object { $_ -match 'could not|refused|0x8' }) -join ' / ')
} catch {
    Check "it stopped here: $_ at line $($_.InvocationInfo.ScriptLineNumber)" $false
} finally {
    if ($Step -notin 'signoff', 'signed-on') {
        [Desk]::Up($F13)
        $null = Stop-SoundHUD
        Stop-Tones
        if (Is-Muted) { [Sound]::SetMuted($microphone, $false); Check 'the microphone was still muted at the end' $false }
    }
    [IO.File]::WriteAllText("$Out\log.txt", (Read-Shared "$SoundHUDData\soundhud.log"))
    Say "$script:wrong wrong"
}
