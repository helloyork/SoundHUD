# Windows' own Settings app, its switches found by UI Automation and pressed as a click presses them, for the checks in a virtual
# machine whose Windows is in English. Dot-source it after desk.ps1. ASCII only, see there.
Add-Type -AssemblyName UIAutomationClient, UIAutomationTypes
$UIA = [Windows.Automation.AutomationElement]
$Toggle = [Windows.Automation.TogglePattern]::Pattern

function Get-All($root) { @($root.FindAll([Windows.Automation.TreeScope]::Descendants, [Windows.Automation.Condition]::TrueCondition)) }
function Find-Ui($root, [scriptblock]$which, [int]$ms = 10000) {
    $script:found = $null
    $null = Wait-For { $script:found = @(Get-All $root | Where-Object { & $which $_ })[0]; [bool]$script:found } $ms
    $script:found
}
function Dump-Ui($root, [string]$name) {
    [IO.File]::WriteAllLines("$Out\uia-$name.txt", @(Get-All $root | Select-Object -First 600 | ForEach-Object { $e = $_.Current; "$($e.ControlType.ProgrammaticName) | $($e.Name) | $($e.AutomationId) | $($e.ClassName) | $($e.BoundingRectangle) | offscreen $($e.IsOffscreen)" }))
    Look "uia-$name" "the screen when UI Automation was asked; what it saw is in uia-$name.txt"
}
function Open-Settings([string]$page) {
    Get-Process SystemSettings -ErrorAction SilentlyContinue | Stop-Process -Force
    Start-Sleep -Milliseconds 700
    Start-Process "ms-settings:$page"
    $script:settings = $null
    $null = Wait-For { $script:settings = $UIA::RootElement.FindFirst([Windows.Automation.TreeScope]::Children, (New-Object Windows.Automation.PropertyCondition($UIA::NameProperty, 'Settings'))); [bool]$script:settings } 20000
    if (-not $script:settings) { throw 'Settings did not open' }
    Start-Sleep -Seconds 4
}
function Close-Settings { Get-Process SystemSettings -ErrorAction SilentlyContinue | Stop-Process -Force }
# A switch by its name, pressed through UI Automation, which is what its click does. "On" or "Off".
function Find-Switch([string]$name, [int]$ms = 8000) { Find-Ui $script:settings { param($e) $e.Current.Name -match $name -and @($e.GetSupportedPatterns() | Where-Object { $_.Id -eq $Toggle.Id }) } $ms }
function Get-Switch($switch) { "$($switch.GetCurrentPattern($Toggle).Current.ToggleState)" }
function Press-Switch($switch) { $switch.GetCurrentPattern($Toggle).Toggle(); Start-Sleep -Milliseconds 1200 }
# Windows 11 switches Do not disturb on by itself, for one on a computer that is new. Then no notification is shown or heard.
function Allow-Notifications {
    if ([Environment]::OSVersion.Version.Build -lt 22000) { return }
    Open-Settings 'notifications'
    $switch = Find-Switch '^Do not disturb$' 12000
    if (-not $switch) { Dump-Ui $script:settings 'disturb'; throw 'there is no switch for Do not disturb' }
    $was = Get-Switch $switch
    if ($was -eq 'On') { Press-Switch $switch }
    Note "do not disturb: $was, now $(Get-Switch $switch)"
    Close-Settings
}
# "Let desktop apps access your microphone". To write its value in the registry is not the same: a program that runs learns of
# the switch, and not of the value.
function Open-Access {
    Open-Settings 'privacy-microphone'
    $switch = Find-Ui $script:settings { param($e) ($e.Current.AutomationId -match 'Microphone.*Classic' -or $e.Current.Name -match 'desktop apps') -and @($e.GetSupportedPatterns() | Where-Object { $_.Id -eq $Toggle.Id }) } 12000
    if (-not $switch) { Dump-Ui $script:settings 'microphone'; throw 'there is no switch for desktop apps' }
    $switch
}
function Set-Access([bool]$on) {
    $switch = Open-Access
    if (((Get-Switch $switch) -eq 'On') -ne $on) { Press-Switch $switch }
    Note "desktop apps have access to the microphone: $(Get-Switch $switch)"
    Close-Settings
}
