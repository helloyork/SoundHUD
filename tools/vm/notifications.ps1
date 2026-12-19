# Notifications of a program, sent and heard, for the checks in a virtual machine. Dot-source it after desk.ps1. The program is
# Windows PowerShell: it is in Start, so it may send them. ASCII only, see desk.ps1.
$Sender = '{1AC14E77-02E7-4E5D-B744-2EB1AE5198B7}\WindowsPowerShell\v1.0\powershell.exe'
$Notifications = 'Software\Microsoft\Windows\CurrentVersion\Notifications'
# Windows can keep what is set for a sender. On a machine that was made from an image this key may be one that ends with the
# session: nothing lasting can be made below it, and Windows' own switch does not stay where it is put either. Then it is
# made anew, and this says no: it is as it should be from the next sign-in on.
function Test-Kept {
    $user = [Microsoft.Win32.Registry]::CurrentUser
    try { $user.CreateSubKey("$Notifications\Settings").Close(); return $true } catch [IO.IOException] { }
    $user.DeleteSubKeyTree($Notifications)
    $user.CreateSubKey("$Notifications\Settings").Close()
    $false
}
function Send-Notification([string]$text) {
    $null = [Windows.UI.Notifications.ToastNotificationManager, Windows.UI.Notifications, ContentType = WindowsRuntime]
    $null = [Windows.Data.Xml.Dom.XmlDocument, Windows.Data.Xml.Dom, ContentType = WindowsRuntime]
    $xml = New-Object Windows.Data.Xml.Dom.XmlDocument
    $xml.LoadXml("<toast><visual><binding template=`"ToastGeneric`"><text>$text</text></binding></visual></toast>")
    [Windows.UI.Notifications.ToastNotificationManager]::CreateToastNotifier($Sender).Show((New-Object Windows.UI.Notifications.ToastNotification $xml))
}
# How loud the device is in the three seconds after one is sent.
function Hear-Notification([string]$text) { Send-Notification $text; $peak = [Sound]::Peak([Sound]::Defaults()[0], 3000); Start-Sleep -Seconds 4; $peak }
# What Windows has been told about its sound: none, the text in quotes, or no key. The path of the program is in keys below
# each other or in the name of one, which the provider of the shell would take for a path.
function Get-SoundFile {
    $key = $null
    foreach ($name in $Sender, ($Sender -replace '\\', '/')) { if (-not $key) { $key = [Microsoft.Win32.Registry]::CurrentUser.OpenSubKey("$Notifications\Settings\$name") } }
    if (-not $key) { return 'no key' }
    try { if ($key.GetValueNames() -contains 'SoundFile') { "'$($key.GetValue('SoundFile'))'" } else { 'none' } } finally { $key.Close() }
}
# Half a second of a tone at -50 dBFS as Windows' sound for notifications. It has to be in Windows' own folder: what plays it
# may not read the files of users. Takes an administrator.
function Use-QuietSound {
    $s = New-Object IO.MemoryStream; $w = New-Object IO.BinaryWriter $s
    $tag = { param($four) $w.Write([Text.Encoding]::ASCII.GetBytes($four)) }
    & $tag 'RIFF'; $w.Write([int](36 + 48000)); & $tag 'WAVEfmt '; $w.Write(16); $w.Write([int16]1); $w.Write([int16]1); $w.Write(48000); $w.Write(96000); $w.Write([int16]2); $w.Write([int16]16)
    & $tag 'data'; $w.Write(48000)
    for ($i = 0; $i -lt 24000; $i++) { $w.Write([int16][Math]::Round(103 * [Math]::Sin(2 * [Math]::PI * 1000 * $i / 48000))) }
    $file = "$env:SystemRoot\Media\soundhud-check.wav"
    [IO.File]::WriteAllBytes($file, $s.ToArray())
    $null = New-Item -Force 'HKCU:\AppEvents\Schemes\Apps\.Default\Notification.Default\.Current'
    Set-ItemProperty 'HKCU:\AppEvents\Schemes\Apps\.Default\Notification.Default\.Current' '(default)' $file
    Set-ItemProperty 'HKCU:\AppEvents\Schemes' '(default)' '.Default'  # with the scheme without sounds there is none, whatever it is
}
# As prepare.ps1 leaves it.
function Use-NoSound {
    Set-ItemProperty 'HKCU:\AppEvents\Schemes' '(default)' '.None'
    Set-ItemProperty 'HKCU:\AppEvents\Schemes\Apps\.Default\Notification.Default\.Current' '(default)' ''
    Remove-Item "$env:SystemRoot\Media\soundhud-check.wav" -Force -ErrorAction SilentlyContinue
}
