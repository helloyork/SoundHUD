# Makes a virtual machine ready for the checks here: no recording device that could be somebody's real microphone by way of
# the host, then the virtual sound cards, then admin.ps1, also after each restart. Run it elevated, before anybody signs in
# and before anything else:
#
#   prepare.ps1 -Drivers <folder> [-Microphones 2] [-Results <folder>]
#
# <folder> has SteamStreamingMicrophone.inf and SteamStreamingSpeakers.inf with what belongs to them, each in a folder of its
# own (see add-device.ps1). With -Results, outside.ps1 runs as well: the checks then put their results below that folder.
# Prints the devices there are afterwards, and ends with "ready" when none of the recording ones is another than the virtual
# ones. ASCII only: Windows PowerShell reads a file without a byte order mark in the code page of the machine.
param([Parameter(Mandatory)][string]$Drivers, [int]$Microphones = 2, [string]$Results = '')
if ((Get-CimInstance Win32_ComputerSystem).Model -notmatch 'Virtual|VMware|KVM|QEMU') { throw 'this is not a virtual machine' }
Add-Type -ReferencedAssemblies System.Drawing -TypeDefinition ([IO.File]::ReadAllText("$PSScriptRoot\desk.cs"))
function Get-Real { @([Sound]::Inputs() | Where-Object { $_ -notmatch '\|.*\((\d+- )?Steam Streaming Microphone\)$' }) }

foreach ($d in Get-Real) { "recording device $d is disabled: $([Sound]::Show(($d -split '\|')[0], $false))" }
for ($i = 0; $i -lt 50 -and (Get-Real); $i++) { Start-Sleep -Milliseconds 100 }
if (Get-Real) { throw "still there: $((Get-Real) -join ', ')" }

$find = { param($name) (Get-ChildItem -LiteralPath $Drivers -Recurse -Filter $name | Select-Object -First 1).FullName }
$cards = @('SteamStreamingSpeakers') + @('SteamStreamingMicrophone') * $Microphones
foreach ($card in $cards) { "$card : $(& "$PSScriptRoot\add-device.ps1" -Inf (& $find "$card.inf") -HardwareId "ROOT\$card")" }
for ($i = 0; $i -lt 100 -and @([Sound]::Inputs()).Count -lt $Microphones; $i++) { Start-Sleep -Milliseconds 200 }

# Both as SYSTEM, now and at each start of the machine.
function Start-Always([string]$name, [string]$command) {
    $act = New-ScheduledTaskAction -Execute 'powershell.exe' -Argument "-NoProfile -WindowStyle Hidden -ExecutionPolicy Bypass -Command `"$command`""
    $who = New-ScheduledTaskPrincipal -UserId 'S-1-5-18' -LogonType ServiceAccount -RunLevel Highest
    $how = New-ScheduledTaskSettingsSet -ExecutionTimeLimit ([TimeSpan]::Zero) -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries
    Register-ScheduledTask -TaskName $name -Action $act -Principal $who -Settings $how -Trigger (New-ScheduledTaskTrigger -AtStartup) -Force | Out-Null
    Start-ScheduledTask -TaskName $name
}
# Requests that were left when the machine restarted are not carried out then.
$null = New-Item -ItemType Directory -Force 'C:\Users\Public\soundhud-ask'
Start-Always 'SoundHUDCheckAdmin' "Remove-Item C:\Users\Public\soundhud-ask\* -Force; & '$PSScriptRoot\admin.ps1'"
if ($Results) {
    $null = New-Item -ItemType Directory -Force $Results
    $null = icacls $Results /grant '*S-1-5-32-545:(OI)(CI)M'
    Start-Always 'SoundHUDCheckOutside' "& '$PSScriptRoot\outside.ps1' -Results '$Results'"
}
for ($i = 0; $i -lt 100 -and -not (Test-Path 'C:\Users\Public\soundhud-ask\ready.txt'); $i++) { Start-Sleep -Milliseconds 100 }

foreach ($d in [Sound]::Outputs()) { "output $d, $([Sound]::Format(($d -split '\|')[0]))" }
foreach ($d in [Sound]::Inputs()) { "input  $d, $([Sound]::Format(($d -split '\|')[0]))" }
if ((Get-Real) -or @([Sound]::Inputs()).Count -lt $Microphones -or -not (Test-Path 'C:\Users\Public\soundhud-ask\ready.txt')) { throw 'not ready' }
'ready'
