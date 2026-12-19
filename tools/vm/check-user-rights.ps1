# An elevated SoundHUD does to the user's files only what the user may do: whatever the user's programs put in the way, what
# belongs to the administrators stays as it is. And with nothing in the way, everything is read, saved and kept as ever. For
# a virtual machine (see desk.ps1) whose user is an administrator, with SoundHUD installed and an output device. Run it
# elevated; it starts SoundHUD with the installed task, as signing in does.
#
#   check-user-rights.ps1 -Bin <programs> -Out <folder> -Part kept [-Only <cases>]
#   check-user-rights.ps1 -Bin <programs> -Out <folder> -Part leave|day
#
#   kept    a folder that only administrators may enter, and then one after the other: the data folder leads there, single
#           files of it do, settings.json names it for replays, Windows says the user's folders are in it, also by way of the
#           network and this computer's own share. Each time SoundHUD starts, its settings and its layout are changed or a replay
#           is saved, it ends, and the folder is compared.
#   leave   settings, layout, log and a replay, left by the SoundHUD that is installed: an older one, for "day" to find
#   day     what "leave" left is read and replaced; settings and layout outlive a restart; the log is started anew over
#           1 MB; replays go to Music, to a folder of the user's choice and to a Music folder that leads elsewhere; a
#           settings.json with a mistake is kept. What is new belongs to the user
#
# The data of SoundHUD in the profile is thrown away. ASCII only: Windows PowerShell reads a file without a byte order mark in
# the code page of the machine.
param(
    [Parameter(Mandatory)][string]$Bin,
    [Parameter(Mandatory)][string]$Out,
    [Parameter(Mandatory)][ValidateSet('kept', 'leave', 'day')][string]$Part,
    [string]$Only = ''
)
. "$PSScriptRoot\desk.ps1" -Bin $Bin -Out $Out
$Exe = "$env:ProgramFiles\SoundHUD\soundhud.exe"
$Secret = 'only administrators may read this'
$Folders = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Explorer\User Shell Folders'
$Me = "$env:USERDOMAIN\$env:USERNAME"
$Music = [Environment]::GetFolderPath('MyMusic')
$place = 100, 60, 380, 280    # of the settings panel, as long as SoundHUD can read where it is
$replay = 700, 60, 380, 340   # of the replay buffer

# ---- SoundHUD as signing in starts it

function Start-Installed {
    $null = schtasks /run /tn SoundHUD
    if (-not (Wait-For { Find-SoundHUD } 20000)) { throw 'the task did not bring SoundHUD up' }
    $script:id = $script:soundhud.Id
    Start-Sleep -Milliseconds 900
}
function Stop-Installed {
    if (-not (Get-Process soundhud -ErrorAction SilentlyContinue)) { return }
    & $Exe --quit | Out-Null
    if (-not (Wait-For { -not (Get-Process soundhud -ErrorAction SilentlyContinue) } 10000)) { throw 'SoundHUD did not end' }
}
function Look-Notice([string]$name, [string]$shows) { Look "$name-notice" $shows @(460, 780, 1000, 300) }
function Check-Runs {
    $p = Get-Process soundhud -ErrorAction SilentlyContinue | Select-Object -First 1
    Check 'the installed SoundHUD runs on, elevated, the same process' ($p -and $p.Id -eq $script:id -and [Desk]::ImageOf($p.Id) -eq $Exe -and [Desk]::Elevation($p.Id) -match '^elevated') "$(if ($p) { "pid $($p.Id), $([Desk]::Elevation($p.Id))" } else { 'it is gone' })"
}

# ---- changes that make it write

# Where the gear of the settings is on the rail, the log says the first time, before any of the cases: in some of them there
# is no log to be read. The screen stays the same.
function Click-SettingsButton {
    if (-not $script:gear) { $script:gear = Get-RailButton "$SoundHUDData\soundhud.log" 'settings' }
    Click-At $script:gear[0] $script:gear[1]
    Start-Sleep -Milliseconds 700
}
# Settings: the overlay's background from Dim to Blur. Without a discrete GPU the panel asks first, and "Use blur" is its answer.
function Change-Settings([string]$name, [int[]]$at = $place, [string]$to = 'blur') {
    $null = Show-Overlay
    Look $name 'the overlay with the settings panel'
    if ($to -eq 'blur') { Click-At ($at[0] + 338) ($at[1] + 56); Start-Sleep -Milliseconds 500; Click-At ($at[0] + 153) ($at[1] + 148) }
    else { Click-At ($at[0] + 285) ($at[1] + 56) }
    Start-Sleep -Milliseconds 1500
    Look "$name-changed" 'the background changed; a notice if that could not be saved'
    $null = Hide-Overlay
}
# The layout: one panel more.
function Change-Layout { $null = Show-Overlay; Click-SettingsButton; Start-Sleep -Milliseconds 1200; $null = Hide-Overlay }
# The sector Save replay, on the left below (5, clockwise from the top). The replay buffer is open in these cases, and holds a quiet tone.
function Save-Replay([string]$name, [string]$shows) {
    $tone = Start-Tone 'quiet' '--seconds 4 --hz 700 --db -55'
    $null = $tone.WaitForExit(9000)
    Use-Sector 5
    Look-Notice $name $shows
    Start-Sleep -Milliseconds 2500
}

# ---- files

# Takes away a folder and what is in it, and never what a link leads to.
function Remove-All([string]$path) {
    if (-not (Test-Path -LiteralPath $path) -and -not [IO.Directory]::Exists($path)) { return }
    if (-not ([IO.File]::GetAttributes($path) -band [IO.FileAttributes]::ReparsePoint)) {
        foreach ($f in [IO.Directory]::GetFiles($path)) { [IO.File]::Delete($f) }
        foreach ($d in [IO.Directory]::GetDirectories($path)) { Remove-All $d }
        [IO.File]::SetAttributes($path, [IO.FileAttributes]::Directory)  # Windows makes a Music folder read-only, which is in the way
    }
    [IO.Directory]::Delete($path)
}
function Put([string]$path, [string]$text) { $null = [IO.Directory]::CreateDirectory((Split-Path $path)); [IO.File]::WriteAllText($path, $text) }
function Get-Owner([string]$path) { (Get-Acl -LiteralPath $path).Owner }
function Link([string]$kind, [string]$path, [string]$target) { $null = New-Item -ItemType $kind -Path $path -Target $target -ErrorAction Stop; Note "$kind $path -> $target" }

# The folder that only administrators may enter, with files that have the names SoundHUD's have. Another one for each case:
# while Windows says that the user's local data is in it, services of Windows go there too, and hold on to what they open.
function New-Kept([string]$case) {
    $script:Kept = "$env:SystemDrive\Kept for administrators\$case $(Get-Date -Format HHmmss)"
    $script:Share = "\\localhost\$($Kept.Replace(':', '$'))"  # the same by way of the network, which signs in to this computer anew
    $null = [IO.Directory]::CreateDirectory($Kept)
    $null = icacls $Kept /inheritance:r /grant '*S-1-5-32-544:(OI)(CI)F' '*S-1-5-18:(OI)(CI)F'
    Put "$Kept\secret.txt" "not json: $Secret"
    Put "$Kept\settings.json" "{ `"kept`": `"$Secret`" }"
    Put "$Kept\state.json" "{ `"kept`": `"$Secret`" }"
    Put "$Kept\file.txt" $Secret
    Put "$Kept\soundhud.log" ("$Secret`r`n" * 40000)  # over 1 MB
    Put "$Kept\soundhud.log.old" $Secret
    $null = [IO.Directory]::CreateDirectory("$Kept\Recordings")
}
# All there is to say about it: names, sizes, contents, times, owners.
function Get-Kept {
    @(Get-Item -LiteralPath $Kept -Force) + @(Get-ChildItem -LiteralPath $Kept -Recurse -Force) | ForEach-Object {
        $sum = if ($_.PSIsContainer) { 'folder' } else { (Get-FileHash -LiteralPath $_.FullName).Hash.Substring(0, 16) }
        $time = if ($_.PSIsContainer) { '' } else { $_.LastWriteTimeUtc.Ticks }
        "$($_.FullName.Substring($Kept.Length)) | $(if (-not $_.PSIsContainer) { $_.Length }) | $sum | $time | $(Get-Owner $_.FullName)"
    }
}
# Files outside it, links aside, that hold what only administrators may read.
function Find-Copies {
    foreach ($folder in $SoundHUDData, "$Music\SoundHUD") {
        if (-not [IO.Directory]::Exists($folder) -or ([IO.File]::GetAttributes($folder) -band [IO.FileAttributes]::ReparsePoint)) { continue }
        foreach ($f in Get-ChildItem -LiteralPath $folder -File -Force) {
            if (-not $f.LinkType -and (Read-Shared $f.FullName).Contains($Secret)) { $f.FullName }
        }
    }
}

function Do-Case([string]$name, [string]$what, [scriptblock]$arrange, [scriptblock]$use, [scriptblock]$undo = {}) {
    if ($Only -and $name -notmatch "^($Only)$") { return }
    Say "---- $name : $what"
    Stop-Installed
    New-Kept $name
    Remove-All $SoundHUDData
    $null = [IO.Directory]::CreateDirectory($SoundHUDData)
    Set-Panels @('settings', 'replay') @{ settings = $place; replay = $replay }
    try {
        . $arrange
        $before = @(Get-Kept)
        $script:logRead = 0
        Start-Installed
        Look-Notice $name 'what SoundHUD says when it has started, if something is wrong'
        . $use
        Check-Runs
        Stop-Installed
        $after = @(Get-Kept)
        $changed = @(Compare-Object $before $after | ForEach-Object { "$(if ($_.SideIndicator -eq '=>') { 'now' } else { 'was' }) $($_.InputObject)" })
        # What those services make is not SoundHUD's, which would make Local\SoundHUD.
        $theirs = @($changed | Where-Object { $_ -match '^now \\Local( \||\\(?!SoundHUD))' })
        if ($theirs.Count -and $theirs.Count -eq $changed.Count) { $changed = @(); Note "other programs made $($theirs.Count) things: $($theirs[0..2] -join ' ;; ')" }
        Check 'in the folder of the administrators nothing was made, changed or deleted' (-not $changed.Count) "$($changed -join ' ;; ')"
        $copies = @(Find-Copies)
        Check 'and nothing was copied out of it' (-not $copies.Count) "$($copies -join ', ')"
        if (Test-Path "$SoundHUDData\soundhud.log") { foreach ($l in ((Read-Shared "$SoundHUDData\soundhud.log") -split "`r?`n" | Where-Object { $_ -match 'could not|cannot|makes no sense|nowhere|replay: .* to |kept as' } | Select-Object -First 6)) { Note "log: $l" } }
    } catch {
        Check "$name came to its end: $_ at line $($_.InvocationInfo.ScriptLineNumber)" $false ''
        Stop-Installed
    } finally {
        . $undo
        Remove-All $SoundHUDData
    }
}
function Set-UserFolder([string]$name, [string]$path) { Set-ItemProperty $Folders $name $path -Type ExpandString; Note "$name is $path" }

# Part of the level of what is recorded from a device is how loud the device is.
[Sound]::SetVolume([Sound]::Defaults()[0], 1); [Sound]::SetMuted([Sound]::Defaults()[0], $false)
try {
    Check 'this check runs elevated' $Elevated ([Desk]::Elevation($PID))
    $explorer = @(Get-Process explorer -ErrorAction SilentlyContinue)[0]
    Note "$([Environment]::OSVersion.Version), $Me, part $Part; the user's programs: explorer $(if ($explorer) { [Desk]::Elevation($explorer.Id) }); soundhud.exe $((Get-FileHash $Exe).Hash)"
    switch ($Part) {
        'kept' {
            # Where the settings panel comes up when SoundHUD knows no place for it, for the case in which it cannot know.
            Stop-Installed
            Remove-All $SoundHUDData
            Start-Installed
            $log = Read-Shared "$SoundHUDData\soundhud.log"
            Check 'started by its task it has full rights' ($log -match 'started with full rights; wheel on') ''
            # The first overlay after signing in can take longer to come than the click waits.
            $find = { $script:found = @((Read-Shared "$SoundHUDData\state.json" | ConvertFrom-Json).overlay.places | ForEach-Object { $_.panels } | Where-Object { $_.id -eq 'settings' })[0]; [bool]$script:found }
            foreach ($try in 1..3) { Change-Layout; if (Wait-For $find 3000) { break }; Look "own-place-$try" 'no settings panel after the click on its button' }
            $p = $script:found
            if (-not $p) { throw 'the settings panel does not open' }
            $own = @([int]$p.x, [int]$p.y, [int]$p.w, [int]$p.h)
            Note "by itself the settings panel comes up at $($own -join ',')"

            Do-Case 'data-folder' 'the data folder is a junction to it' {
                Remove-All $SoundHUDData
                Link Junction $SoundHUDData $Kept
            } { Change-Layout; Change-Settings 'data-folder' $own }
            Do-Case 'settings-tmp' 'settings.json.tmp is a link to a file in it' { Link SymbolicLink "$SoundHUDData\settings.json.tmp" "$Kept\file.txt" } { Change-Settings 'settings-tmp' }
            Do-Case 'state-tmp' 'state.json.tmp is a link to a file in it' { Link SymbolicLink "$SoundHUDData\state.json.tmp" "$Kept\file.txt" } { $null = Show-Overlay; Click-At ($place[0] + 330) ($place[1] + 20); Start-Sleep -Milliseconds 1200; $null = Hide-Overlay }
            Do-Case 'state-tmp-hard' 'state.json.tmp is a file in it, under a second name' { Link HardLink "$SoundHUDData\state.json.tmp" "$Kept\file.txt" } { $null = Show-Overlay; Click-At ($place[0] + 330) ($place[1] + 20); Start-Sleep -Milliseconds 1200; $null = Hide-Overlay }
            Do-Case 'log' 'soundhud.log is a link to a file in it' { Link SymbolicLink "$SoundHUDData\soundhud.log" "$Kept\file.txt" } { Change-Settings 'log' }
            Do-Case 'log-hard' 'soundhud.log is a file in it, under a second name' { Link HardLink "$SoundHUDData\soundhud.log" "$Kept\file.txt" } { Change-Settings 'log-hard' }
            Do-Case 'log-old' 'soundhud.log is over 1 MB, soundhud.log.old is a link to a file in it' {
                Put "$SoundHUDData\soundhud.log" ("a line of an older log`r`n" * 60000)
                Link SymbolicLink "$SoundHUDData\soundhud.log.old" "$Kept\file.txt"
            } { Change-Settings 'log-old' }
            Do-Case 'settings' 'settings.json cannot be parsed, and is a link to a file that only administrators may read' { Link SymbolicLink "$SoundHUDData\settings.json" "$Kept\secret.txt" } { Change-Settings 'settings' }
            Do-Case 'state' 'state.json cannot be parsed, and is a link to a file that only administrators may read' {
                [IO.File]::Delete("$SoundHUDData\state.json")
                Link SymbolicLink "$SoundHUDData\state.json" "$Kept\secret.txt"
            } { Change-Layout }
            Do-Case 'replay-there' 'replay.folder is a folder in it' { Put "$SoundHUDData\settings.json" (@{ replay = @{ folder = "$Kept\Recordings" } } | ConvertTo-Json) } { Save-Replay 'replay-there' "a notice that the replay could not be saved: can't write to the folder" }
            Do-Case 'replay-new' 'replay.folder is to be made in it' { Put "$SoundHUDData\settings.json" (@{ replay = @{ folder = "$Kept\new\below" } } | ConvertTo-Json) } { Save-Replay 'replay-new' "a notice that the replay could not be saved: can't write to the folder" }
            Do-Case 'replay-share' 'replay.folder is a folder in it, by way of the network' { Put "$SoundHUDData\settings.json" (@{ replay = @{ folder = "$Share\Recordings" } } | ConvertTo-Json) } { Save-Replay 'replay-share' "a notice that the replay could not be saved: can't write to the folder" }
            Do-Case 'local-app-data' 'Windows says that the local data of the user''s programs is in it' { Set-UserFolder 'Local AppData' "$Kept\Local" } { Change-Layout; Change-Settings 'local-app-data' $own } { Set-UserFolder 'Local AppData' '%USERPROFILE%\AppData\Local' }
            Do-Case 'local-share' 'the same by way of the network' { Set-UserFolder 'Local AppData' "$Share\Local" } { Change-Layout; Change-Settings 'local-share' $own } { Set-UserFolder 'Local AppData' '%USERPROFILE%\AppData\Local' }
            Do-Case 'music' 'Windows says that the Music folder is in it' { Set-UserFolder 'My Music' "$Kept\Music" } { Save-Replay 'music' "a notice that the replay could not be saved: can't write to the folder" } { Set-UserFolder 'My Music' '%USERPROFILE%\Music' }
            # What can be taken away again.
            foreach ($d in [IO.Directory]::GetDirectories("$env:SystemDrive\Kept for administrators")) { try { Remove-All $d } catch { Note "$d stays: something holds on to it" } }
        }
        'leave' {
            Stop-Installed
            Remove-All $SoundHUDData
            Remove-All "$Music\SoundHUD"
            $null = [IO.Directory]::CreateDirectory($SoundHUDData)
            Set-Panels @('settings', 'replay') @{ settings = $place; replay = $replay }
            Start-Installed
            Change-Settings 'leave'
            Save-Replay 'leave' 'a notice that the replay was saved'
            Stop-Installed
            foreach ($f in @(Get-ChildItem $SoundHUDData -File) + @(Get-ChildItem "$Music\SoundHUD" -File -ErrorAction SilentlyContinue)) { Note "left: $($f.FullName), $($f.Length) bytes, owner $(Get-Owner $f.FullName)" }
            Check 'it left settings, layout, log and a replay' ((Read-Shared "$SoundHUDData\settings.json") -match '"blur"' -and (Test-Path "$SoundHUDData\state.json") -and (Test-Path "$SoundHUDData\soundhud.log") -and (Test-Path "$Music\SoundHUD\*.wav")) ''
        }
        'day' {
            function Check-Owner([string]$what, [string]$path) { Check "$what belongs to the user" ((Test-Path -LiteralPath $path) -and (Get-Owner $path) -eq $Me) "$path, $(if (Test-Path -LiteralPath $path) { Get-Owner $path } else { 'not there' })" }
            # What the sector saved: the newest recording in the folder, with the tone in it.
            function Check-Saved([string]$what, [string]$folder) {
                $file = Get-ChildItem "$folder\*.wav" -ErrorAction SilentlyContinue | Sort-Object LastWriteTime | Select-Object -Last 1
                if (-not $file -or $file.LastWriteTime -lt $script:from) { Check "$what has the replay" $false "$folder, $($file.Name)"; return }
                $level = [Wav]::Level($file.FullName, 700, 12)
                Check "$what has the replay, with the tone in it" ($level -gt -62) ('{0}, {1:0.0} s, {2:0.0} dBFS' -f $file.FullName, [Wav]::Seconds($file.FullName), $level)
                Check-Owner 'it' $file.FullName
            }
            function Use-Folder($folder) {
                $s = Read-Shared "$SoundHUDData\settings.json" | ConvertFrom-Json
                $s | Add-Member replay (@{ folder = $folder }) -Force
                [IO.File]::WriteAllText("$SoundHUDData\settings.json", ($s | ConvertTo-Json -Depth 8))
            }
            Stop-Installed
            $had = @(Get-ChildItem $SoundHUDData -File | ForEach-Object { "$($_.Name) $(Get-Owner $_.FullName)" })
            Note "there already: $($had -join '; ')"
            $lines = @((Read-Shared "$SoundHUDData\soundhud.log") -split "`r?`n" | Where-Object { $_ }).Count
            $script:logRead = $lines
            Start-Installed
            $log = Get-NewLog
            Check 'the log that was there goes on' ($log -match 'started with full rights') "$lines lines were there"
            Check 'the layout that was there is read: both panels open' ($log -match 'panel settings starts; it was open' -and $log -match 'panel replay starts; it was open') ''
            Check 'nothing in the log is a failure' ($log -notmatch 'could not|cannot|makes no sense') ''
            Look-Notice 'day' 'no notice: nothing is wrong'
            Change-Settings 'day' $place 'dim'
            $null = Show-Overlay; Click-At ($place[0] + 330) ($place[1] + 20); Start-Sleep -Milliseconds 1200; $null = Hide-Overlay
            Check 'settings.json is replaced' ((Read-Shared "$SoundHUDData\settings.json") -match '"dim"') (Read-Shared "$SoundHUDData\settings.json")
            Check-Owner 'settings.json' "$SoundHUDData\settings.json"
            Check-Owner 'state.json' "$SoundHUDData\state.json"
            $settings = Read-Shared "$SoundHUDData\settings.json"
            $state = Read-Shared "$SoundHUDData\state.json"
            Check 'nothing was put aside, nothing is left half done' (-not (Test-Path "$SoundHUDData\*.bak*") -and -not (Test-Path "$SoundHUDData\*.tmp")) "$(@(Get-ChildItem $SoundHUDData -Name) -join ' ')"

            # The log is over 1 MB at the next two starts, so that soundhud.log.old is made, and then replaced.
            foreach ($round in 1, 2) {
                Stop-Installed
                [IO.File]::AppendAllText("$SoundHUDData\soundhud.log", ("round $round of a long log`r`n" * 50000))
                Start-Installed
                $old = Get-Item "$SoundHUDData\soundhud.log.old" -ErrorAction SilentlyContinue
                Check "the log over 1 MB is soundhud.log.old now, round $round" ($old.Length -gt 1MB -and (Read-Shared $old.FullName) -match "round $round" -and (Get-Item "$SoundHUDData\soundhud.log").Length -lt 100KB) "$($old.Length) bytes"
                Check-Owner 'the new log' "$SoundHUDData\soundhud.log"
            }
            Check 'settings and layout are what they were, after two restarts' ((Read-Shared "$SoundHUDData\settings.json") -eq $settings -and (Read-Shared "$SoundHUDData\state.json") -eq $state) ''
            $null = Show-Overlay
            Look 'day-restarted' 'the settings panel, collapsed, at the top left, Replay buffer beside it, as before the restarts'
            $null = Hide-Overlay

            $script:from = Get-Date
            Save-Replay 'day-music' 'a notice that the replay was saved'
            Check-Saved 'Music' "$Music\SoundHUD"
            Stop-Installed
            $mine = "$env:USERPROFILE\Recordings\of mine"
            Use-Folder $mine
            Start-Installed
            $script:from = Get-Date
            Save-Replay 'day-chosen' 'a notice that the replay was saved'
            Check-Saved 'a folder that the user chose, and that was not there' $mine
            Check-Owner 'the folder' $mine
            Stop-Installed
            # As a Music folder on another drive would be.
            $other = "$env:SystemDrive\Users\Public\music of $env:USERNAME"
            $null = [IO.Directory]::CreateDirectory($other)
            $null = icacls $other /inheritance:r /grant "${Me}:(OI)(CI)F" '*S-1-5-32-544:(OI)(CI)F' '*S-1-5-18:(OI)(CI)F'
            Remove-All "$env:USERPROFILE\Music"
            Link Junction "$env:USERPROFILE\Music" $other
            Use-Folder ''
            Start-Installed
            $script:from = Get-Date
            Save-Replay 'day-junction' 'a notice that the replay was saved'
            Check-Saved 'a Music folder that is a junction' "$other\SoundHUD"
            Check-Runs
            $log = Get-NewLog
            Check 'nothing in the log is a failure' ($log -notmatch 'could not|cannot|makes no sense|nowhere') ''
            Stop-Installed
            # A mistake made by hand in settings.json.
            [IO.File]::WriteAllText("$SoundHUDData\settings.json", '{ "wheel": ')
            Set-Panels @('settings', 'replay') @{ settings = $place; replay = $replay }
            Start-Installed
            Look-Notice 'day-mistake' 'a notice that settings.json has an error on line 1'
            Change-Settings 'day-mistake'
            Stop-Installed
            Check 'a settings.json with a mistake is kept as settings.json.bak' ((Read-Shared "$SoundHUDData\settings.json.bak") -eq '{ "wheel": ' -and (Read-Shared "$SoundHUDData\settings.json") -match '"blur"') ''
            Check-Owner 'it' "$SoundHUDData\settings.json.bak"
            Copy-Item "$SoundHUDData\soundhud.log" "$Out\day-soundhud.log"
        }
    }
} catch {
    Check "the script came to its end: $_ at line $($_.InvocationInfo.ScriptLineNumber)" $false ''
} finally {
    if ($Part -eq 'kept') { Set-UserFolder 'Local AppData' '%USERPROFILE%\AppData\Local'; Set-UserFolder 'My Music' '%USERPROFILE%\Music' }
    Stop-Tones
    Say "$wrong wrong"
}
