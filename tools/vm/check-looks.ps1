# The three looks of the overlay's panels on the composed screen, which no picture of SoundHUD's own shows: the blur of DWM behind
# Glass, what is seen while the overlay comes and goes and while a panel is dragged onto another, the change from one look to the
# next, the question before a blur, and what is left of it when Windows shows no transparency. For a virtual machine with a screen of
# 1920x1080, Windows in English and no discrete GPU (see desk.ps1). Run it as the user, not elevated.
#
#   check-looks.ps1 -Bin <programs> -Out <folder> [-Part behind,motion,drag,change,ask,effects,saver,rest]
#
# Each part takes about a minute, and all of them are run without -Part. The numbers are read off the screen: contrast is WCAG's,
# "sharp" is by how much a pixel differs from the one beside it (Desk.Sharp). What a film showed, frame by frame, is in <name>.txt.
# ASCII only: Windows PowerShell reads a file without a byte order mark in the code page of the machine.
param([Parameter(Mandatory)][string]$Bin, [Parameter(Mandatory)][string]$Out, [string]$Part = 'behind,motion,drag,change,ask,effects,saver,rest')
. "$PSScriptRoot\desk.ps1" -Bin $Bin -Out $Out
. "$PSScriptRoot\settings.ps1"
Add-Type -Namespace Looks -Name Power -MemberDefinition @'
[StructLayout(LayoutKind.Sequential)] public struct STATUS { public byte line, flag, percent, saver; public int left, full; }
[DllImport("kernel32")] public static extern bool GetSystemPowerStatus(out STATUS s);
[DllImport("user32", CharSet = CharSet.Unicode)] public static extern IntPtr SendMessageTimeoutW(IntPtr w, uint m, IntPtr a, string b, uint how, uint ms, out IntPtr r);
[DllImport("user32")] public static extern bool MoveWindow(IntPtr w, int x, int y, int cx, int cy, bool paint);
'@

# ---- where things are, at 100 %

# The settings are higher than their lines need: below the last of them is nothing but the panel itself.
$settingsAt = 1400, 40, 380, 430
$volumeAt = 100, 12, 574, 430
$outputAt = 960, 40, 344, 290
$mediaAt = 700, 480, 380, 199
$empty = 1420, 372, 330, 88           # that part of the settings, also while a line has a note under it
$beside = 1170, 60, 210, 380          # of the screen beside them, where no panel is
$below = 700, 720, 400, 200           # and further down
$lookLine = 96; $backgroundLine = 136  # the lines of the settings, from the top of the panel
$question = 99                        # how much further down the lines after a question are
$pages = 'text', 'black', 'picture', 'white'

function Click-Settings([double]$x, [double]$y) { Click-At ([int]($settingsAt[0] + $x)) ([int]($settingsAt[1] + $y)) }
function Click-Look([string]$look) { Click-Settings ($settingsAt[2] - 16 - 65 * (@{ tinted = 0; glass = 1; layers = 2 }[$look] + 0.5)) $lookLine }
function Click-Background([string]$which, [int]$lower = 0) { Click-Settings ($settingsAt[2] - 14 - @{ blur = 28; dim = 82 }[$which]) ($backgroundLine + $lower) }
function Answer-Question([string]$about, [string]$answer) { Click-Settings $(if ($answer -eq 'blur') { 150 } else { $settingsAt[2] - 48 }) (@{ look = 187; background = 227 }[$about]) }
function Rest-Pointer { [Desk]::MoveTo(1250, 1000) }
function Get-Settings { ConvertFrom-Json (Read-Shared "$SoundHUDData\settings.json") }
function Get-Lines([string]$log, [string]$of) { (@($log -split "`n" | Where-Object { $_ -match $of }) | ForEach-Object { $_ -replace '^\S+ \S+\s+', '' }) -join ' / ' }
# With the answer "Use blur" where it is asked for.
function Choose-Look([string]$look) {
    $now = "$((Get-Settings).overlay.look)"
    $had = $(if ($now) { $now } else { 'layers' }) -eq $look  # then a click changes nothing, and nothing is logged
    $null = Get-NewLog
    Click-Look $look
    Start-Sleep -Milliseconds 250
    $log = Get-NewLog
    if ($log -match 'there is not a discrete one') { Answer-Question look blur; Start-Sleep -Milliseconds 250; $log += "`n" + (Get-NewLog) }
    if ($had) { Check "$look, which there is already, stays when it is pressed" ($log -notmatch 'the look of the panels is') (Get-Lines $log 'look|background') }
    else { Check "$look is chosen in the settings" ($log -match "the look of the panels is $look") (Get-Lines $log 'look|background') }
    Rest-Pointer
    Start-Sleep -Milliseconds 500
}

# ---- SoundHUD over a page

$script:page = $null
function Show-Page([string]$which) {
    $null = [Desk]::PostMessageW($script:page.MainWindowHandle, 0x8000, [IntPtr][Array]::IndexOf($pages, $which), [IntPtr]::Zero)
    Start-Sleep -Milliseconds 500
}
# Anew, with this in the object "overlay" of its settings.json.
function Start-With([hashtable]$overlay, [string[]]$open, [hashtable]$places, [int]$dpi = 96, [int[]]$waveform = @()) {
    $null = Stop-SoundHUD
    Set-Panels $open $places 1920 1080 $dpi $waveform
    [IO.File]::WriteAllText("$SoundHUDData\settings.json", (@{ language = 'en'; overlay = $overlay } | ConvertTo-Json -Depth 4))
    Start-SoundHUD
    $script:logRead = 0
    if (-not $script:page) { $script:page = Start-Program 'page' '' 'page.cs' }
    Set-PageFront
}
# With a click where nothing lies over it: Windows' settings may.
function Set-PageFront {
    $at = @((850, 1000), (4, 540), (1915, 540), (960, 3), (4, 900)) | Where-Object { [Desk]::PidOf([Desk]::At($_[0], $_[1])) -eq $script:page.Id } | Select-Object -First 1
    if ($at) { Click-At $at[0] $at[1] }
    $front = Wait-For { [Desk]::GetForegroundWindow() -eq $script:page.MainWindowHandle } 2000
    if (-not $front) { Note "the page is not in front: $(Get-Front)" }
}
function Get-Sharp([int[]]$r) { [Desk]::Sharp($r[0], $r[1], $r[2], $r[3]) }
function Get-Ink([int[]]$r, [bool]$coloured = $false) { [Desk]::Ink($r[0], $r[1], $r[2], $r[3], $coloured) }
function Say-Ink([double[]]$ink) { '{0} on {1}: {2:0.0}' -f [Desk]::Name($ink[0]), [Desk]::Name($ink[1]), $ink[2] }

# ---- 2: what is behind the panels, and what can be read on them

# Title, small print and accent on the panels, and how even the panel is where nothing is on it.
function Read-Panels([string]$name, [double]$k, [int[]]$s, [int[]]$v) {
    $p = { param($at, $x, $y, $w, $h) , [int[]]@(($at[0] + $x * $k), ($at[1] + $y * $k), ($w * $k), ($h * $k)) }
    $title = Get-Ink (& $p $s 12 8 70 24)
    $dim = Get-Ink (& $p $s 12 ($lookLine - 12) 80 24)
    $accent = Get-Ink (& $p $v 12 240 68 70) $true  # the fader of the master volume, below its knob, and more of the panel than of it
    $ground = & $p $s 20 305 330 112
    $spot = Get-Ink $ground
    Check "$name : title, small print and accent can be read" ($title[2] -ge 6.5 -and $dim[2] -ge 3.8 -and $accent[2] -ge 3.5) "title $(Say-Ink $title); small print $(Say-Ink $dim); accent $(Say-Ink $accent)"
    Note ("{0} : the panel is {1}, at most {2} (contrast {3:0.00}), sharp {4:0.00}; beside it {5}, sharp {6:0.00}" -f $name, [Desk]::Name($spot[1]), [Desk]::Name($spot[0]), $spot[2], (Get-Sharp $ground), [Desk]::Name((Get-Ink $below)[1]), (Get-Sharp $below))
}
function Test-Behind {
    [Sound]::SetVolume([Sound]::Defaults()[0], 0.5)
    $all = @{ settings = $settingsAt; volume = $volumeAt; output = $outputAt; media = $mediaAt }
    Start-With @{} @($all.Keys) $all
    Note ('the page alone: sharp {0:0.0} where the panel will be, {1:0.0} below' -f (Get-Sharp $empty), (Get-Sharp $below))
    Check 'the overlay comes with its hotkey' (Show-Overlay)
    foreach ($look in 'layers', 'glass', 'tinted') {
        Show-Page 'text'
        Choose-Look $look
        foreach ($which in $pages) {
            Show-Page $which
            Look "behind-$look-$which" "$look over $which"
            Read-Panels "$look over $which" 1 $settingsAt $volumeAt
        }
        if ($look -eq 'glass') { Show-Page 'text'; Check 'nothing sharp is seen through the panel, nor beside it' ((Get-Sharp $empty) -lt 1.5 -and (Get-Sharp $below) -lt 1.5) }
    }
    $null = Hide-Overlay
    Note "scaling $([Desk]::SetScale(0, 150))"
    try {
        Start-Sleep -Milliseconds 3000
        $s = 1320, 20, 570, 645; $v = 150, 20, 861, 645
        Start-With @{ look = 'glass' } @('settings', 'volume', 'media') @{ settings = $s; volume = $v; media = 150, 690, 570, 300 } 144
        Check 'Glass from settings.json at 150 %' ((Show-Overlay) -and (Get-NewLog) -match 'at 144 dpi, blurred')
        foreach ($which in 'text', 'black', 'picture') {
            Show-Page $which
            Look "behind-glass150-$which" "glass at 150 % over $which"
            Read-Panels "glass at 150 % over $which" 1.5 $s $v
        }
        $null = Hide-Overlay
    } finally { Note "scaling $([Desk]::SetScale(0, 100))"; Start-Sleep -Milliseconds 3000 }
}

# ---- 3: coming and going

# Reads a film of the settings over the page of text. How far the overlay has come is told by the veil, how much of the page is seen
# by how sharp it is; both are 0 to 1. Through a solid panel the page is seen by what the panel still lacks of being there and no
# more: anything above that is the page showing through the panel. Returns the worst of that.
function Read-Film([string]$name, [bool]$coming) {
    $n = [Film]::Count
    $in = @(for ($i = 0; $i -lt $n; $i++) { , [Film]::Read($i, $empty, $false) })
    $by = @(for ($i = 0; $i -lt $n; $i++) { , [Film]::Read($i, $beside, $false) })
    $without = if ($coming) { 0 } else { $n - 1 }; $with = $n - 1 - $without
    $light = { param($c) ($c[0] + $c[1] + $c[2]) / 3 }
    $bare = & $light $by[$without]; $full = & $light $by[$with]
    $rows = @(for ($i = 0; $i -lt $n; $i++) {
        $there = ($bare - (& $light $by[$i])) / [Math]::Max(1, $bare - $full)
        $seen = $by[$i][3] / $by[$without][3]; $through = $in[$i][3] / $in[$without][3]
        [pscustomobject]@{ frame = $i; at = [Film]::At($i); there = $there; beside = $seen; panel = $through; more = $through - (1 - $there) * $seen; light = & $light $in[$i] }
    })
    [IO.File]::AppendAllText("$Out\$name.txt", ("`r`nframe   ms  overlay  page beside  page in the panel  more than it lacks  panel light`r`n" +
        (($rows | ForEach-Object { '{0,5} {1,5:0} {2,8:0.00} {3,12:0.00} {4,18:0.00} {5,19:0.00} {6,12:0.0}' -f $_.frame, $_.at, $_.there, $_.beside, $_.panel, $_.more, $_.light }) -join "`r`n") + "`r`n"))
    $moving = @($rows | Where-Object { $_.frame -ne 0 })
    $worst = $rows | Sort-Object more -Descending | Select-Object -First 1
    $alone = @($rows | Where-Object { $_.beside -lt 0.3 -and $_.there -lt 0.1 }).Count
    Note ('{0}: {1:0} copies a second, {2} different frames, {3:0} to {4:0} ms after the key; the page through the panel at most {5:0.00} at {6:0} ms; frames with the blur and nothing on it: {7}' -f $name, ([Film]::Copies / [Film]::Seconds), $n, $moving[0].at, $moving[-1].at, $worst.more, $worst.at, $alone)
    $worst.more
}
function Film-Overlay([bool]$coming) {
    [Film]::Start(@(, [int[]](1160, 30, 640, 450)), 60)
    Start-Sleep -Milliseconds 120
    if ($coming) { [Desk]::Down($VK.Win); [Desk]::Down($VK.Shift); Start-Sleep -Milliseconds 25; [Film]::Mark(); [Desk]::Tap($VK.X); [Desk]::Up($VK.Shift); [Desk]::Up($VK.Win) }
    else { [Film]::Mark(); [Desk]::Tap($VK.Esc) }
    Start-Sleep -Milliseconds 650
    [Film]::Stop()
}
function Test-Motion {
    foreach ($kind in @('glass', @{ look = 'glass' }), @('layers', @{}), @('layers-blur', @{ background = 'blur' })) {
        $name, $overlay = $kind
        Start-With $overlay @('settings') @{ settings = $settingsAt }
        Show-Page 'text'
        $null = Show-Overlay; $null = Hide-Overlay  # the first time takes longer
        Rest-Pointer
        $worst = 0
        foreach ($round in 1..3) {
            foreach ($way in 'open', 'close') {
                Film-Overlay ($way -eq 'open')
                if ([Film]::Count -lt 3) { Check "$name, ${way}: there is a film" $false "$([Film]::Count) frames"; continue }
                $worst = [Math]::Max($worst, (Read-Film "motion-$name-$way" ($way -eq 'open')))
                if ($round -eq 2) { [Film]::Sheet("$Out\motion-$name-$way.png", [int[]](0..([Math]::Min(15, [Film]::Count - 1))), 4, 0.6) }
                Start-Sleep -Milliseconds 300
            }
        }
        Check "${name}: in no frame is the page seen through a panel that is there" ($worst -lt 0.05) ('{0:0.00}' -f $worst)
    }
}

# ---- 4: a panel dragged onto another, and off again

function Test-Drag {
    Start-With @{ look = 'glass' } @('output', 'settings') @{ settings = $settingsAt; output = $outputAt }
    foreach ($which in 'text', 'black') {
        Show-Page $which
        $null = Show-Overlay
        $x, $y = 1550, 58
        [Desk]::MoveTo($x, $y); Start-Sleep -Milliseconds 200
        [Desk]::Button($true)
        foreach ($way in @('onto', $x, ($x - 220)), @('off', ($x - 220), $x)) {
            [Film]::Start(@(, [int[]](1100, 30, 700, 460)), 130)
            [Desk]::Glide($way[1], $y, $way[2], $y, 1500)
            Start-Sleep -Milliseconds 300
            [Film]::Stop()
            # The empty part of the panel that is dragged, counted from the pointer.
            $rows = @(for ($i = 0; $i -lt [Film]::Count; $i++) { $c = [Film]::Read($i, @(-130, 290, 200, 108), $true); if ($c) { [pscustomobject]@{ frame = $i; at = [Film]::At($i); light = ($c[0] + $c[1] + $c[2]) / 3; sharp = $c[3] } } })
            $jump = $null
            for ($i = 1; $i -lt $rows.Count; $i++) { $by = [Math]::Abs($rows[$i].light - $rows[$i - 1].light); if (-not $jump -or $by -gt $jump.by) { $jump = [pscustomobject]@{ by = $by; row = $i } } }
            [IO.File]::WriteAllText("$Out\drag-$which-$($way[0]).txt", (($rows | ForEach-Object { '{0,5} {1,6:0} ms  light {2,6:0.0}  sharp {3:0.00}' -f $_.frame, $_.at, $_.light, $_.sharp }) -join "`r`n"))
            $a = $rows[0]; $b = $rows[-1]; $far = [Math]::Abs($b.light - $a.light)
            $between = @($rows | Where-Object { [Math]::Abs($_.light - $a.light) -gt 0.7 -and [Math]::Abs($_.light - $b.light) -gt 0.7 })
            $first = if ($between) { $between[0] } else { $rows[$jump.row] }
            Note ('over {0}, {1}: {2:0} copies a second, {3} frames' -f $which, $way[0], ([Film]::Copies / [Film]::Seconds), $rows.Count)
            Check "over $which, $($way[0]): the panel goes over from one body to the other" ($far -gt 4 -and $jump.by -lt 0.7 * $far) ('light {0:0.0} to {1:0.0}, {2} frames between from {3:0} ms on, the widest step {4:0.0}' -f $a.light, $b.light, $between.Count, $first.at, $jump.by)
            [Film]::Sheet("$Out\drag-$which-$($way[0]).png", [int[]](@(-1, 0, 1, 2, 3, 6) | ForEach-Object { [Math]::Max(0, [Math]::Min([Film]::Count - 1, $first.frame + $_)) }), 3, 0.7)
        }
        [Desk]::Button($false)
        Start-Sleep -Milliseconds 400
        $null = Hide-Overlay
    }
}

# ---- 5: another look while the overlay is up

function Press-Mute { [Desk]::Down($VK.Win); [Desk]::Down($VK.Shift); Start-Sleep -Milliseconds 25; [Desk]::Tap(0x4D); [Desk]::Up($VK.Shift); [Desk]::Up($VK.Win) }
function Tap-At([double]$x, [double]$y) { [Desk]::MoveTo([int]($settingsAt[0] + $x), [int]($settingsAt[1] + $y)); Start-Sleep -Milliseconds 40; [Desk]::Button($true); Start-Sleep -Milliseconds 30; [Desk]::Button($false) }
function Test-Change {
    foreach ($own in 'dim', 'blur') {
        Start-With @{ background = $own } @('settings') @{ settings = $settingsAt }
        Show-Page 'text'
        $null = Show-Overlay
        $null = Get-NewLog
        Rest-Pointer
        # The rail, the settings and the notice, all from the same moment.
        [Film]::Start(@([int[]](0, 330, 110, 420), [int[]](1390, 30, 400, 450), [int[]](660, 940, 600, 130)), 70)
        Press-Mute
        Start-Sleep -Milliseconds 220
        $each = { param($look) $settingsAt[2] - 16 - 65 * (@{ tinted = 0; glass = 1; layers = 2 }[$look] + 0.5) }
        Tap-At (& $each 'glass') $lookLine; Start-Sleep -Milliseconds 200
        if ($own -eq 'dim') { Tap-At 150 187; Start-Sleep -Milliseconds 200 }
        Tap-At (& $each 'tinted') $lookLine; Start-Sleep -Milliseconds 200
        Tap-At (& $each 'layers') $lookLine; Start-Sleep -Milliseconds 300
        [Film]::Stop()
        $log = Get-NewLog
        Check "own background ${own}: glass, tinted and layers one after the other, with a notice" ($log -match '(?s)look of the panels is glass.*look of the panels is tinted.*look of the panels is layers' -and $log -match 'notice: ') (Get-Lines $log 'overlay background|notice')
        $parts = [ordered]@{ rail = 15, 480, 3, 180; settings = $empty; notice = 800, 985, 320, 40 }
        $lines = for ($i = 0; $i -lt [Film]::Count; $i++) { '{0,3} {1,6:0} ms  {2}' -f $i, [Film]::At($i), ((@($parts.Keys) | ForEach-Object { $c = [Film]::Read($i, $parts[$_], $false); '{0} {1:0.0} {2:0.0} {3:0.0} ({4:0.0})' -f $_, $c[0], $c[1], $c[2], $c[3] }) -join '   ') }
        [IO.File]::WriteAllLines("$Out\change-$own.txt", [string[]]$lines)
        [Film]::Sheet("$Out\change-$own.png", [int[]](0..([Math]::Min(39, [Film]::Count - 1))), 8, 0.45)
        Note ('{0:0} copies a second, {1} different frames' -f ([Film]::Copies / [Film]::Seconds), [Film]::Count)
        $most = (@(for ($i = 0; $i -lt [Film]::Count; $i++) { [Film]::Read($i, $parts.rail, $false)[3] }) | Measure-Object -Maximum).Maximum
        Check "own background ${own}: in no frame is the page sharp behind the rail" ($most -lt 1) ('sharp {0:0.0} at most' -f $most)
        # At rest, one after the other.
        foreach ($look in 'glass', 'tinted', 'layers') {
            Choose-Look $look
            Look "change-$own-$look" "$look, own background ${own}: the third line shows $(if ($look -eq 'glass') { 'Blur, dimmed' } else { $own })"
            $kept = Wait-For { $s = Get-Settings; "$($s.overlay.look)" -eq $look } 3000
            $o = (Get-Settings).overlay
            Check "settings.json says $look, and still $own" ($kept -and $o.background -eq $own) ($o | ConvertTo-Json -Compress)
            if ($look -eq 'glass') {
                $null = Get-NewLog
                Click-Background $(if ($own -eq 'dim') { 'dim' } else { 'blur' }); Click-Background $(if ($own -eq 'dim') { 'blur' } else { 'dim' })
                Start-Sleep -Milliseconds 1200
                $log = Get-NewLog
                Check 'the line of the background does nothing meanwhile' ($log -notmatch 'background|gpu:' -and (Get-Settings).overlay.background -eq $own) (Get-Lines $log 'background|gpu:')
            }
        }
        $null = Hide-Overlay
    }
}

# ---- 6: the question

function Test-Ask {
    $panel = 1380, 20, 420, 470
    Start-With @{} @('settings') @{ settings = $settingsAt }
    Show-Page 'text'
    $null = Show-Overlay
    foreach ($about in 'look', 'background') {
        foreach ($answer in 'cancel', 'blur') {
            $null = Get-NewLog
            if ($about -eq 'look') { Click-Look glass } else { Click-Background blur }
            Start-Sleep -Milliseconds 500
            $log = Get-NewLog
            Check "${about}: a blur is asked about first" ($log -match 'gpu: .*there is not a discrete one' -and $log -notmatch 'overlay background now') (Get-Lines $log 'gpu|background')
            if ($answer -eq 'cancel') { Rest-Pointer; Start-Sleep -Milliseconds 400; Look "ask-$about" 'the question below the line that was pressed, nothing blurred yet' $panel }
            Answer-Question $about $answer
            Start-Sleep -Milliseconds 500
            $log = Get-NewLog
            if ($answer -eq 'cancel') { Check "${about}: Cancel leaves everything as it was" ($log -notmatch 'background|look' -and (Get-Sharp $beside) -gt 5) (Get-Lines $log 'background|look'); Rest-Pointer; Start-Sleep -Milliseconds 300; Look "ask-$about-cancelled" 'no question; what there was is taken' $panel }
            else { Check "${about}: Use blur blurs at once" ($log -match 'overlay background now blur, blurred' -and (Get-Sharp $beside) -lt 1.5) "$(Get-Lines $log 'background'); sharp $('{0:0.00}' -f (Get-Sharp $beside))" }
        }
        # On to the second question from Layers; and with the blur chosen, Glass asks nothing.
        $null = Get-NewLog
        if ($about -eq 'look') { Click-Look layers; Start-Sleep -Milliseconds 500; Check 'back to Layers, and to the dim background' ((Get-NewLog) -match 'overlay background now dim; the look of the panels is layers' -and (Get-Sharp $beside) -gt 5) }
    }
    $null = Get-NewLog
    Click-Look glass
    Start-Sleep -Milliseconds 500
    $log = Get-NewLog
    Check 'with Blur chosen already, Glass asks nothing' ($log -match 'look of the panels is glass' -and $log -notmatch 'gpu:') (Get-Lines $log 'look|gpu')
    $null = Hide-Overlay
}

# ---- 7: when Windows shows no transparency

$personalize = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Themes\Personalize'
function Read-Effects {
    $null = [Windows.UI.ViewManagement.UISettings, Windows.UI.ViewManagement, ContentType = WindowsRuntime]
    $null = [Windows.System.Power.PowerManager, Windows.System.Power, ContentType = WindowsRuntime]
    $power = New-Object Looks.Power+STATUS
    $null = [Looks.Power]::GetSystemPowerStatus([ref]$power)
    "EnableTransparency $((Get-ItemProperty $personalize -ErrorAction SilentlyContinue).EnableTransparency), AdvancedEffectsEnabled $((New-Object Windows.UI.ViewManagement.UISettings).AdvancedEffectsEnabled), energy saver $([Windows.System.Power.PowerManager]::EnergySaverStatus), power flag $($power.saver), line $($power.line)"
}
# What is there of the page, in the panel and beside it, of what there is without the overlay.
function See-Through([string]$name, [string]$shows) {
    Rest-Pointer
    Start-Sleep -Milliseconds 1500
    $in = (Get-Sharp $empty) / $script:bare[0]; $by = (Get-Sharp $beside) / $script:bare[1]
    Look "effects-$name" $shows
    $log = Get-NewLog
    Note ("{0}: {1}; {2}" -f $name, (Read-Effects), (Get-Lines $log 'overlay|blur'))
    Check "${name}: no panel is seen through over a sharp screen" ((Test-Overlay) -and ($in -lt 0.05)) ('of the page {0:0.00} are left in the panel and {1:0.00} beside it, which is {2}; the panel is {3}' -f $in, $by, $(if ($by -lt 0.15) { 'blurred' } else { 'sharp' }), [Desk]::Name((Get-Ink $empty)[1]))
    $light = ([int](Get-Ink $beside)[1] -shr 16) -band 255
    Check "${name}: the white page behind the overlay is still seen" ($light -ge 64) ('beside the panel the screen is {0}' -f [Desk]::Name((Get-Ink $beside)[1]))
}
# Presses the switch as a click does. Windows that is not activated shows the switch of the transparency but does not let it
# be pressed: then its value is written and told to every window, which is what Settings does.
function Press-Again([string]$which) {
    $switch = Find-Switch $which 4000
    if ($switch.Current.IsEnabled) { Press-Switch $switch; Note "'$($switch.Current.Name)' is $(Get-Switch $switch) now"; return }
    if ($which -notmatch 'Transparency') { throw "'$($switch.Current.Name)' cannot be pressed" }
    $to = 1 - [int](Get-ItemProperty $personalize).EnableTransparency
    Set-ItemProperty $personalize EnableTransparency $to -Type DWord
    $r = [IntPtr]::Zero
    $null = [Looks.Power]::SendMessageTimeoutW([IntPtr]0xFFFF, 0x1A, [IntPtr]::Zero, 'ImmersiveColorSet', 2, 1000, [ref]$r)
    Note "'$($switch.Current.Name)' cannot be pressed here: EnableTransparency is $to now, and every window was told"
    Start-Sleep -Milliseconds 1000
}
function Test-Without([string]$name, [string]$settingsPage, [string]$which) {
    Start-With @{ look = 'glass'; background = 'blur' } @('settings') @{ settings = $settingsAt }
    Show-Page 'text'
    # The page may still be painting its text: everything after this is measured by how sharp that is.
    Check "${name}: the page is there to compare with" (Wait-For { (Get-Sharp $empty) -gt 5 -and (Get-Sharp $beside) -gt 5 } 8000) ('sharp {0:0.0} and {1:0.0}' -f (Get-Sharp $empty), (Get-Sharp $beside))
    $script:bare = (Get-Sharp $empty), (Get-Sharp $beside)
    Open-Settings $settingsPage
    $null = [Looks.Power]::MoveWindow([IntPtr]$script:settings.Current.NativeWindowHandle, 110, 420, 1000, 600, $true)
    Start-Sleep -Milliseconds 800
    $switch = Find-Switch $which 8000
    if (-not $switch) {
        # It may be in a group that has to be unfolded first.
        $called = $which  # Find-Ui has a $which of its own
        $group = Find-Ui $script:settings { param($e) $e.Current.ControlType -eq [Windows.Automation.ControlType]::Group -and $e.Current.Name -match $called } 4000
        $more = if ($group) { Find-Ui $group { param($e) $e.Current.ControlType -eq [Windows.Automation.ControlType]::Button } 2000 }
        if ($more) {
            $can = @($more.GetSupportedPatterns())
            $p = @($can | Where-Object { $_.Id -eq [Windows.Automation.ExpandCollapsePattern]::Pattern.Id })[0]
            if ($p) { $more.GetCurrentPattern($p).Expand() }
            elseif ($can | Where-Object { $_.Id -eq $Toggle.Id }) { $more.GetCurrentPattern($Toggle).Toggle() }
            else { $more.GetCurrentPattern([Windows.Automation.InvokePattern]::Pattern).Invoke() }
            Start-Sleep -Milliseconds 1200
            $switch = Find-Switch $which 4000
        }
    }
    if (-not $switch) {
        Dump-Ui $script:settings $name
        $power = New-Object Looks.Power+STATUS
        $null = [Looks.Power]::GetSystemPowerStatus([ref]$power)
        # Windows 10 has a battery saver only where there is a battery.
        if ($name -eq 'saver' -and [Environment]::OSVersion.Version.Build -lt 22000 -and ($power.flag -band 128)) { Note 'no battery, so no battery saver here'; return }
        Check "${name}: there is a switch" $false
        return
    }
    Note "$name : '$($switch.Current.Name)' is $(Get-Switch $switch)"
    $null = Show-Overlay
    See-Through "$name-before" 'Glass, blurred'
    Press-Again $which
    See-Through "$name-switched" 'Glass, just after the switch was pressed with the overlay up'
    $null = Hide-Overlay; $null = Show-Overlay
    See-Through "$name-opened" 'Glass, opened with the switch as it is now'
    Click-Look layers
    See-Through "$name-layers" 'Layers with the background Blur'
    Click-Look glass
    Start-Sleep -Milliseconds 300
    Press-Again $which
    # The overlay had the focus by now, and goes when Windows' settings take it.
    if (-not (Test-Overlay)) { Note 'the overlay went when the switch was pressed; it is opened again'; $null = Show-Overlay }
    See-Through "$name-back" 'Glass, just after the switch was pressed back'
    $null = Hide-Overlay
    Close-Settings
}
function Test-Effects {
    Note "at first: $(Read-Effects)"
    Test-Without 'transparency' 'colors' '^Transparency effects$'
}
function Test-Saver {
    Note "at first: $(Read-Effects)"
    Test-Without 'saver' 'powersleep' '^Always use energy saver$|^Energy saver$'
}

# ---- 8: the rest

function Test-Rest {
    Start-With @{ background = 'blur' } @('settings', 'volume') @{ settings = $settingsAt; volume = $volumeAt } 96 @(560, 700, 360, 96)
    Show-Page 'text'
    $null = Show-Overlay
    foreach ($look in 'layers', 'glass', 'tinted') {
        Choose-Look $look
        Click-At 740 748
        Start-Sleep -Milliseconds 700
        [Desk]::MoveTo($settingsAt[0] + $settingsAt[2] - 20, $settingsAt[1] + 20)
        Press-Mute
        Start-Sleep -Milliseconds 850
        Look "rest-$look-card" "${look}: the settings card of the waveform, a tip at the button that closes the settings, a notice below"
        Click-Settings ($settingsAt[2] - 58) 176
        Rest-Pointer
        Start-Sleep -Milliseconds 500
        Look "rest-$look-list" "${look}: the list of the lengths over the settings"
        [Desk]::Tap($VK.Esc)
        Start-Sleep -Milliseconds 400
        if (-not (Test-Overlay)) { $null = Show-Overlay }
    }
    $null = Hide-Overlay
}

try {
    Note "$([Environment]::OSVersion.Version), $((Get-CimInstance Win32_VideoController).Name -join ', '), scaling $([Desk]::SetScale(0, 0))"
    Remove-Item "$SoundHUDData\soundhud.log" -ErrorAction SilentlyContinue
    foreach ($one in $Part -split ',') {
        Say "-- $one"
        $clock = [Diagnostics.Stopwatch]::StartNew()
        try { & "Test-$one" } catch { Check "$one came to its end: $_ at line $($_.InvocationInfo.ScriptLineNumber)" $false; [Desk]::Button($false) }
        Note ('{0} took {1:0} s' -f $one, $clock.Elapsed.TotalSeconds)
    }
    $said = Read-Shared "$SoundHUDData\soundhud.log"
    Check 'nothing in the log is a failure' ($said -notmatch 'could not|failed|0x8') (Get-Lines $said 'could not|failed|0x8')
    Check 'SoundHUD ends' (Stop-SoundHUD)
} finally {
    Close-Settings
    if ($script:page) { $script:page | Stop-Process -Force -ErrorAction SilentlyContinue }
    [IO.File]::WriteAllText("$Out\log.txt", (Read-Shared "$SoundHUDData\soundhud.log"))
    Say "$script:wrong wrong"
}
