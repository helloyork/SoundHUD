# Where the buttons of the overlay's rail are, for the check scripts that press them. Dot-source it:
#
#   . "$PSScriptRoot\rail.ps1"
#   $rail = Get-Rail <SoundHUD's log>               ordered, from the top: id of the panel -> x and y, in pixels from the
#                                                 top left of the overlay
#   $x, $y = Get-RailButton <SoundHUD's log> who    the one of this panel; it is an error when there is none
#   $list = Get-RailList <SoundHUD's log>           the list that All opens, once it has been opened: id of the panel -> x and
#                                                 y of its line, and the x of the star on it
#
# Below the panels are "all", the button that opens the list, and "settings". SoundHUD writes them down each time the overlay
# is shown, and when its screen or what is on the rail changes ("rail: volume 50,291; output 50,351"). So no script has to
# count panels, and none has to change when there is one more.
#
# At first only some of the panels are on the rail. A script that opens another one by its button puts it there itself, in
# the state.json of its own data folder: { "overlay": { "rail": ["rules"] } }.
function Get-RailLog([string]$log) {
    $file = [IO.File]::Open($log, 'Open', 'Read', 'ReadWrite, Delete')
    $reader = New-Object IO.StreamReader($file, [Text.Encoding]::UTF8)
    try { $reader.ReadToEnd() } finally { $reader.Close() }
}
function Get-Rail([string]$log) {
    $text = Get-RailLog $log
    $lines = [regex]::Matches($text, '(?m)\brail: (\S+ -?\d+,-?\d+(; \S+ -?\d+,-?\d+)*)')
    if (-not $lines.Count) { throw "$log does not say where the buttons of the rail are: the overlay has not been shown" }
    $rail = [ordered]@{}
    foreach ($button in $lines[$lines.Count - 1].Groups[1].Value -split '; ') {
        $id, $at = $button -split ' '
        $rail[$id] = [int[]]($at -split ',')
    }
    $rail
}
function Get-RailButton([string]$log, [string]$id) {
    $rail = Get-Rail $log
    if (-not $rail.Contains($id)) { throw "there is no panel $id on the rail, only $(@($rail.Keys) -join ', ')" }
    $rail[$id]
}
function Get-RailList([string]$log) {
    $lines = [regex]::Matches((Get-RailLog $log), '(?m)\ball panels: (\S+ -?\d+,-?\d+,-?\d+(; \S+ -?\d+,-?\d+,-?\d+)*)')
    if (-not $lines.Count) { throw "$log does not say where the lines of the list are: it has not been opened" }
    $list = [ordered]@{}
    foreach ($line in $lines[$lines.Count - 1].Groups[1].Value -split '; ') {
        $id, $at = $line -split ' '
        $list[$id] = [int[]]($at -split ',')
    }
    $list
}
