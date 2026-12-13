# Where the buttons of the overlay's rail are, for the check scripts that press them. Dot-source it:
#
#   . "$PSScriptRoot\rail.ps1"
#   $rail = Get-Rail <Mixbar's log>               ordered, from the top: id of the panel -> x and y, in pixels from the
#                                                 top left of the overlay
#   $x, $y = Get-RailButton <Mixbar's log> who    the one of this panel; it is an error when there is none
#
# Mixbar writes them down each time the overlay is shown, and when its screen changes ("rail: volume 50,291; output
# 50,351"). So no script has to count panels, and none has to change when there is one more.
function Get-Rail([string]$log) {
    $file = [IO.File]::Open($log, 'Open', 'Read', 'ReadWrite, Delete')
    $reader = New-Object IO.StreamReader($file, [Text.Encoding]::UTF8)
    try { $text = $reader.ReadToEnd() } finally { $reader.Close() }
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
