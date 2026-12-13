# Notifications of a program, sent and heard, for the checks in a virtual machine. Dot-source it after desk.ps1. The program is
# Windows PowerShell: it is in Start, so it may send them. ASCII only, see desk.ps1.
$Sender = '{1AC14E77-02E7-4E5D-B744-2EB1AE5198B7}\WindowsPowerShell\v1.0\powershell.exe'
$SenderKey = "Software\Microsoft\Windows\CurrentVersion\Notifications\Settings\$($Sender -replace '\\', '/')"  # as Windows names it
function Send-Notification([string]$text) {
    $null = [Windows.UI.Notifications.ToastNotificationManager, Windows.UI.Notifications, ContentType = WindowsRuntime]
    $null = [Windows.Data.Xml.Dom.XmlDocument, Windows.Data.Xml.Dom, ContentType = WindowsRuntime]
    $xml = New-Object Windows.Data.Xml.Dom.XmlDocument
    $xml.LoadXml("<toast><visual><binding template=`"ToastGeneric`"><text>$text</text></binding></visual></toast>")
    [Windows.UI.Notifications.ToastNotificationManager]::CreateToastNotifier($Sender).Show((New-Object Windows.UI.Notifications.ToastNotification $xml))
}
# How loud the device is in the three seconds after one is sent.
function Hear-Notification([string]$text) { Send-Notification $text; $peak = [Sound]::Peak([Sound]::Defaults()[0], 3000); Start-Sleep -Seconds 4; $peak }
# Opened by its name: the provider of the shell takes the slashes for a path.
function Get-SoundFile {
    $key = [Microsoft.Win32.Registry]::CurrentUser.OpenSubKey($SenderKey)
    if (-not $key) { return 'no key' }
    try { if ($key.GetValueNames() -contains 'SoundFile') { "'$($key.GetValue('SoundFile'))'" } else { 'none' } } finally { $key.Close() }
}
# Half a second of a tone at -50 dBFS as Windows' sound for notifications.
function Use-QuietSound {
    $s = New-Object IO.MemoryStream; $w = New-Object IO.BinaryWriter $s
    $tag = { param($four) $w.Write([Text.Encoding]::ASCII.GetBytes($four)) }
    & $tag 'RIFF'; $w.Write([int](36 + 48000)); & $tag 'WAVEfmt '; $w.Write(16); $w.Write([int16]1); $w.Write([int16]1); $w.Write(48000); $w.Write(96000); $w.Write([int16]2); $w.Write([int16]16)
    & $tag 'data'; $w.Write(48000)
    for ($i = 0; $i -lt 24000; $i++) { $w.Write([int16][Math]::Round(103 * [Math]::Sin(2 * [Math]::PI * 1000 * $i / 48000))) }
    [IO.File]::WriteAllBytes("$Out\notification.wav", $s.ToArray())
    $null = New-Item -Force 'HKCU:\AppEvents\Schemes\Apps\.Default\Notification.Default\.Current'
    Set-ItemProperty 'HKCU:\AppEvents\Schemes\Apps\.Default\Notification.Default\.Current' '(default)' "$Out\notification.wav"
}
