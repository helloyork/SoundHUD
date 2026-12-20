# Somebody outside the checks in a virtual machine: answers the UAC prompt and signs in again, which the checks cannot do
# for themselves, because both are on a desktop of their own. Start it as SYSTEM, at startup best, with the folder that has
# the results of the checks below it; prepare.ps1 does that with -Results:
#
#   outside.ps1 -Results <folder>
#
# It looks for these files one level below <folder>, does what they say, and deletes them:
#   uac.txt        lets go of all keys and answers the prompt with No
#   locked.txt     lets go of all keys and signs in again: for a user without a password, as it presses Enter and types nothing
#   outside.txt    "uac yes", "uac no", "look <name>" (a picture of the screen), "start soundhud" (from the Start menu)
# What it did is in <folder>\outside.log.
#
# The keys go to the desktop that has the input at that moment, from a process of SYSTEM in the session at the console. That one
# ends with the session, and another is started in the next one. For a virtual machine that is thrown away afterwards.
# ASCII only: Windows PowerShell reads a file without a byte order mark in the code page of the machine.
param([Parameter(Mandatory)][string]$Results, [switch]$Inside)
if ((Get-CimInstance Win32_ComputerSystem).Model -notmatch 'Virtual|VMware|KVM|QEMU') { throw 'this is not a virtual machine' }
function Say([string]$line) { [IO.File]::AppendAllText("$Results\outside.log", "$(Get-Date -Format HH:mm:ss.fff) $line`r`n") }

if (-not $Inside) {
    Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class Console1 {
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
    struct STARTUPINFO { public int cb; public string r, desktop, title; public int x, y, w, h, cw, ch, fill, flags; public short show, n; public IntPtr r2, i, o, e; }
    [StructLayout(LayoutKind.Sequential)] struct PROCESS { public IntPtr process, thread; public int pid, tid; }
    [DllImport("kernel32")] public static extern int WTSGetActiveConsoleSessionId();
    [DllImport("kernel32")] static extern IntPtr GetCurrentProcess();
    [DllImport("kernel32")] static extern bool CloseHandle(IntPtr h);
    [DllImport("advapi32", SetLastError = true)] static extern bool OpenProcessToken(IntPtr p, uint access, out IntPtr token);
    [DllImport("advapi32", SetLastError = true)] static extern bool DuplicateTokenEx(IntPtr t, uint access, IntPtr sa, int level, int type, out IntPtr copy);
    [DllImport("advapi32", SetLastError = true)] static extern bool SetTokenInformation(IntPtr t, int kind, ref int value, int size);
    [DllImport("advapi32", SetLastError = true, CharSet = CharSet.Unicode)]
    static extern bool CreateProcessAsUserW(IntPtr t, string app, string line, IntPtr pa, IntPtr ta, bool inherit, uint flags, IntPtr env, string dir, ref STARTUPINFO si, out PROCESS pi);
    // A process of SYSTEM in this session. Its id, or the error as a negative number.
    public static int Start(int session, string line) {
        IntPtr own, token;
        OpenProcessToken(GetCurrentProcess(), 0xF01FF, out own);
        if (!DuplicateTokenEx(own, 0xF01FF, IntPtr.Zero, 2, 1, out token) || !SetTokenInformation(token, 12, ref session, 4)) return -Marshal.GetLastWin32Error();
        var si = new STARTUPINFO { desktop = "winsta0\\default" };
        si.cb = Marshal.SizeOf(si);
        PROCESS pi;
        bool ok = CreateProcessAsUserW(token, null, line, IntPtr.Zero, IntPtr.Zero, false, 0x08000000, IntPtr.Zero, null, ref si, out pi);
        int error = Marshal.GetLastWin32Error();
        CloseHandle(own);
        CloseHandle(token);
        if (!ok) return -error;
        CloseHandle(pi.process);
        CloseHandle(pi.thread);
        return pi.pid;
    }
}
'@
    $child = 0; $of = -1
    for (;;) {
        $session = [Console1]::WTSGetActiveConsoleSessionId()
        if ($session -gt 0 -and ($session -ne $of -or -not (Get-Process -Id $child -ErrorAction SilentlyContinue))) {
            $child = [Console1]::Start($session, "powershell.exe -NoProfile -ExecutionPolicy Bypass -File `"$PSCommandPath`" -Results `"$Results`" -Inside")
            $of = $session
            Say "in session $session is process $child"
        }
        Start-Sleep -Milliseconds 700
    }
}

Add-Type -ReferencedAssemblies System.Drawing -TypeDefinition ([IO.File]::ReadAllText("$PSScriptRoot\desk.cs") + @'
public static class Input {
    [DllImport("user32", SetLastError = true)] static extern IntPtr OpenInputDesktop(uint flags, bool inherit, uint access);
    [DllImport("user32", SetLastError = true)] static extern bool SetThreadDesktop(IntPtr desktop);
    [DllImport("user32")] static extern bool CloseDesktop(IntPtr desktop);
    [DllImport("user32", CharSet = CharSet.Unicode)] static extern bool GetUserObjectInformationW(IntPtr o, int what, StringBuilder text, int size, out int used);
    // On a thread of its own: one that has a window cannot go to another desktop.
    static string On(Action what) {
        string said = "";
        var t = new Thread(() => {
            IntPtr desktop = OpenInputDesktop(0, false, 0x10000000);
            if (desktop == IntPtr.Zero) { said = "no desktop, " + Marshal.GetLastWin32Error(); return; }
            var name = new StringBuilder(64);
            int used;
            GetUserObjectInformationW(desktop, 2, name, 128, out used);
            said = name.ToString();
            if (!SetThreadDesktop(desktop)) said += ", not entered, " + Marshal.GetLastWin32Error();
            try { what(); } catch (Exception e) { said += ", " + e.Message; }
        });
        t.Start();
        t.Join();
        return said;
    }
    // Virtual keys in hexadecimal, one after the other; "12+59" is Alt held with Y.
    public static string Press(string keys) {
        return On(() => {
            foreach (string chord in keys.Split(' ')) {
                int[] all = Array.ConvertAll(chord.Split('+'), k => Convert.ToInt32(k, 16));
                foreach (int k in all) { Desk.Down(k); Thread.Sleep(30); }
                Array.Reverse(all);
                foreach (int k in all) { Desk.Up(k); Thread.Sleep(30); }
                Thread.Sleep(60);
            }
        });
    }
    // Every key that is down here, the mouse buttons apart.
    public static string LetGo() {
        string held = "";
        string where = On(() => { for (int k = 8; k < 255; k++) if (Desk.Held(k)) { held += " " + k.ToString("X2"); Desk.Up(k); } });
        return where + ", held:" + held;
    }
    public static string Where() { return On(() => { }); }
    public static string Shot(string path) { return On(() => Desk.Shot(path, 0, 0, 0, 0)); }
}
'@)
[Desk]::Aware()
function Wait-Gone([string]$name, [int]$ms) { for ($i = 0; $i -lt $ms / 100; $i++) { if (-not (Get-Process $name -ErrorAction SilentlyContinue)) { return $true }; Start-Sleep -Milliseconds 100 }; $false }
function Answer-Prompt([bool]$yes) {
    Start-Sleep -Milliseconds 900
    Say "keys: $([Input]::LetGo())"
    foreach ($try in $(if ($yes) { '12+59', '25 0D', '12+59', '09 0D' } else { '1B', '12+4E', '1B' })) {
        Say "the prompt: $try on $([Input]::Press($try))"
        if (Wait-Gone consent 4000) { Say 'the prompt is gone'; return }
    }
    Say 'the prompt does not go'
}
Say "ready in session $((Get-Process -Id $PID).SessionId)"
for (;;) {
    foreach ($file in Get-ChildItem "$Results\*\uac.txt", "$Results\*\locked.txt", "$Results\*\outside.txt" -ErrorAction SilentlyContinue) {
        $wish = if ($file.Name -eq 'outside.txt') { (Get-Content -LiteralPath $file.FullName -Raw).Trim() } else { $file.BaseName }
        Say "$($file.FullName): $wish"
        switch -regex ($wish) {
            '^uac( no)?$' { Answer-Prompt $false }
            '^uac yes$' { Answer-Prompt $true }
            '^locked$' {
                Start-Sleep -Milliseconds 1500
                Say "keys: $([Input]::LetGo())"
                # First there is only a picture, on the desktop of the user: any key takes it away, but not Esc.
                for ($i = 0; $i -lt 6 -and (Get-Process LogonUI -ErrorAction SilentlyContinue); $i++) {
                    if ([Input]::Where() -eq 'Default') {
                        Say "wakes it on $([Input]::Press('20'))"
                        for ($k = 0; $k -lt 50 -and [Input]::Where() -eq 'Default'; $k++) { Start-Sleep -Milliseconds 100 }
                        Start-Sleep -Milliseconds 1500
                    }
                    Say "Enter on $([Input]::Press('0D'))"
                    if (Wait-Gone LogonUI 6000) { Say 'signed in'; break }
                }
            }
            '^look (\S+)$' { Say "picture: $([Input]::Shot("$($file.DirectoryName)\$($Matches[1]).png"))" }
            '^start soundhud$' { Say "Start: $([Input]::Press('5B'))"; Start-Sleep -Milliseconds 2500; Say "$([Input]::Press('53 4F 55 4E 44 48 55 44'))"; Start-Sleep -Milliseconds 4000; Say "$([Input]::Press('0D'))" }
            default { Say "I do not know '$wish'" }
        }
        Remove-Item -LiteralPath $file.FullName -Force -ErrorAction SilentlyContinue
    }
    Start-Sleep -Milliseconds 250
}
