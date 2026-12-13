# Push to talk with a real key, the mute from the real wheel, and the microphone panel, its widget and the voice memo on a
# composed screen. For a virtual machine with Steam's two virtual devices (see add-device.ps1: SteamStreamingMicrophone.inf
# and SteamStreamingSpeakers.inf) and with admin.ps1 running there. Mute is read from Core Audio by desk.cs, which has none
# of Mixbar's code.
#
#   check-mic-panel.ps1 -Bin <programs> -Out <folder>                 five minutes; results in <folder>\result.txt
#   check-mic-panel.ps1 -Bin <programs> -Out <folder> -Step signoff   with push to talk on, signs out of Windows
#   check-mic-panel.ps1 -Bin <programs> -Out <folder> -Step signed-on in the next session: the microphone is open
#
# The machine may have NO OTHER recording device: its own can be somebody's real microphone, by way of the host. Disable it
# first ("off <id>" for admin.ps1). While there is one, this refuses to begin.
#
# The pictures (look) are for somebody who looks at them: above all the glyphs of the microphone, which Windows 10 has in
# another font. ASCII only, see desk.ps1.
param(
    [Parameter(Mandatory)][string]$Bin,
    [Parameter(Mandatory)][string]$Out,
    [ValidateSet('all', 'signoff', 'signed-on')][string]$Step = 'all'
)
. "$PSScriptRoot\desk.ps1" -Bin $Bin -Out $Out
$virtual = @([Sound]::Inputs() | Where-Object { $_ -match '\|.*\((\d+- )?Steam Streaming Microphone\)$' })
$real = @([Sound]::Inputs() | Where-Object { $_ -notin $virtual })
if ($real) { throw "disable these recording devices first, they may be somebody's microphone: $($real -join ', ')" }
if (-not $virtual) { throw 'the virtual microphone is not there: see add-device.ps1' }
$microphone, $name = $virtual[0] -split '\|'
$into = @([Sound]::Outputs() | Where-Object { $_.EndsWith($name.Substring($name.IndexOf('('))) } | ForEach-Object { ($_ -split '\|')[0] })[0]
$F13 = 0x7C
$panel = 100, 60, 340, 232
$screen = 60, 40, 1800, 420  # the panel and the widget

function Set-Up([string]$key = '', [string]$open = '"mic"') {
    $null = New-Item -ItemType Directory -Force $MixbarData
    [IO.File]::WriteAllText("$MixbarData\settings.json", '{ "wheel": { "sectors": ["mic.mute", "memo", "mic.test", "input", "overlay"] }, "mic": { "pushToTalk": "' + $key + '" },' +
        ' "replay": { "folder": "' + "$Out\memos".Replace('\', '\\') + '" } }')
    [IO.File]::WriteAllText("$MixbarData\state.json", ('{ "overlay": { "open": [' + $open + '], "places": [ { "width": 1920, "height": 1080, "dpi": 96, "panels": [ { "id": "mic", "x": 100, "y": 60, "w": 340, "h": 232, "collapsed": false } ] } ] },' +
        ' "widgets": { "hidden": false, "all": [ { "id": 1, "type": "microphone", "settings": { "show": "always" } } ], "arrangements": [ { "monitors": [ { "x": 0, "y": 0, "width": 1920, "height": 1080, "dpi": 96 } ],' +
        ' "places": [ { "id": 1, "monitor": 0, "x": 1500, "y": 80, "w": 136, "h": 48 } ] } ] } }'))
    $script:logRead = 0
    Remove-Item "$MixbarData\mixbar.log" -ErrorAction SilentlyContinue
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

[Sound]::SetMuted($microphone, $false)
switch ($Step) {
    'signed-on' {
        Check 'nothing is muted after signing in, without Mixbar' (-not (Is-Muted))
        Say "`n$script:wrong wrong"
        exit $script:wrong
    }
    'signoff' {
        Set-Up 'f13'
        Start-Mixbar '--change-sound'
        Wait-Muted $true 'push to talk mutes the microphone'
        Say "`n$script:wrong wrong"
        Start-Process logoff.exe
        exit $script:wrong
    }
}
$tone = $null
try {
    $tone = Start-Tone 'voice' "--device $into --exclusive 44100x1 --seconds 300 --hz 1000 --db -50"
    Say '-- the mute, from the wheel'
    Set-Up
    Start-Mixbar '--change-sound'
    Look 'mic-widget' 'the widget: a disc in the accent color with a microphone, nothing beside it' @(1440, 60, 260, 100)
    Use-Sector 0
    Wait-Muted $true 'the first sector mutes it'
    Look 'mic-notice' 'a notice: Microphone, Muted; the widget is dark, with a red ring and a red microphone, crossed out' $screen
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
    $null = Stop-Mixbar

    Say '-- push to talk, with F13'
    Set-Up 'f13'
    Start-Mixbar '--change-sound'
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
    # Where the hook sees nothing: on the lock screen. The key is let go of there.
    [Desk]::Down($F13)
    Wait-Muted $false 'held again'
    $null = [Desk]::LockWorkStation()
    Start-Sleep -Milliseconds 1500
    [Desk]::Up($F13)
    Check 'let go of on the lock screen: it is muted all the same' (Wait-For { Is-Muted } 5000)
    Note 'unlock the machine now; this goes on in 30 s'
    Start-Sleep -Seconds 30

    $null = Ask-Admin "off $microphone"
    Start-Sleep -Milliseconds 2500
    [Desk]::Down($F13)
    Start-Sleep -Milliseconds 300
    $null = Ask-Admin "on $microphone"
    Check 'the microphone comes back while the key is held, and is open' (Wait-For { ([Sound]::Inputs() -join ' ').Contains($microphone) -and -not (Is-Muted) } 15000)
    [Desk]::Up($F13)
    Wait-Muted $true 'and muted when it is let go of'

    Stop-Process -Id $script:mixbar.Id -Force
    Start-Sleep -Milliseconds 800
    Check 'killed while it waits: muted still' (Is-Muted)
    Start-Mixbar '--change-sound'
    Wait-Muted $true 'the next start has the key again'
    # Killed while the key is held: open, until the next start.
    [Desk]::Down($F13)
    Wait-Muted $false 'held'
    Stop-Process -Id $script:mixbar.Id -Force
    Start-Sleep -Milliseconds 800
    [Desk]::Up($F13)
    Check 'killed while the key is held: the microphone stays open' (-not (Is-Muted))
    Start-Mixbar '--change-sound'
    Wait-Muted $true 'the next start mutes it again'
    Check 'Mixbar ends' (Stop-Mixbar)
    Wait-Muted $false 'and gives the microphone back'

    # The same with a microphone that was muted before push to talk, which has been switched off when Mixbar starts again.
    [Sound]::SetMuted($microphone, $true)
    Start-Mixbar '--change-sound'
    Start-Sleep -Milliseconds 800
    [Desk]::Down($F13)
    Wait-Muted $false 'muted before push to talk: the key opens it'
    Stop-Process -Id $script:mixbar.Id -Force
    Start-Sleep -Milliseconds 800
    [Desk]::Up($F13)
    $text = [IO.File]::ReadAllText("$MixbarData\settings.json")
    [IO.File]::WriteAllText("$MixbarData\settings.json", $text.Replace('"pushToTalk": "f13"', '"pushToTalk": ""'))
    Start-Mixbar '--change-sound'
    Wait-Muted $true 'the next start, without a key, makes it what it was: muted'
    Look 'mic-after-kill' 'a notice: Microphone, Muted' $screen
    Check 'Mixbar ends again' (Stop-Mixbar)
    Check 'and it stays what it was' (Is-Muted)
    [Sound]::SetMuted($microphone, $false)
} catch {
    Check "it stopped here: $_ at line $($_.InvocationInfo.ScriptLineNumber)" $false
} finally {
    [Desk]::Up($F13)
    $null = Stop-Mixbar
    Stop-Tones
    if (Is-Muted) { [Sound]::SetMuted($microphone, $false); Check 'the microphone was still muted at the end' $false }
    Say "`n$script:wrong wrong"
}
