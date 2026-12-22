// What desk.ps1 needs of Windows: input, windows, the screen, and Core Audio asked directly. C# 5, which is what
// Windows PowerShell compiles.
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Imaging;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;

public static class Desk {
    // ---- keys and mouse
    [StructLayout(LayoutKind.Sequential)] struct MOUSEINPUT { public int dx, dy, data; public uint flags, time; public IntPtr extra; }
    [StructLayout(LayoutKind.Sequential)] struct KEYBDINPUT { public ushort vk, scan; public uint flags, time; public IntPtr extra; }
    [StructLayout(LayoutKind.Explicit)] struct INPUT {
        [FieldOffset(0)] public uint type;
        [FieldOffset(8)] public MOUSEINPUT mouse;
        [FieldOffset(8)] public KEYBDINPUT key;
    }
    [DllImport("user32", SetLastError = true)] static extern uint SendInput(uint n, INPUT[] all, int size);
    [DllImport("user32")] static extern uint MapVirtualKeyW(uint code, uint kind);
    [DllImport("user32")] static extern short GetAsyncKeyState(int vk);
    [DllImport("user32")] static extern int GetSystemMetrics(int i);
    static void Send(INPUT i) {
        if (SendInput(1, new[] { i }, Marshal.SizeOf(typeof(INPUT))) != 1) throw new Exception("SendInput: " + Marshal.GetLastWin32Error());
    }
    static void Key(int vk, bool up) {
        // The Win keys, the arrows and their neighbours, right Ctrl and right Alt, the volume and media keys. Without the
        // flag Windows takes a right Ctrl for the left one.
        bool extended = vk == 0x5B || vk == 0x5C || (vk >= 0x21 && vk <= 0x2E) || vk == 0xA3 || vk == 0xA5 || (vk >= 0xAD && vk <= 0xB3);
        Send(new INPUT { type = 1, key = new KEYBDINPUT { vk = (ushort)vk, scan = (ushort)MapVirtualKeyW((uint)vk, 0), flags = (up ? 2u : 0u) | (extended ? 1u : 0u) } });
    }
    public static void Down(int vk) { Key(vk, false); }
    public static void Up(int vk) { Key(vk, true); }
    public static void Tap(int vk) { Key(vk, false); Thread.Sleep(40); Key(vk, true); Thread.Sleep(40); }
    public static bool Held(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }
    // Physical pixels of the whole desktop.
    public static void MoveTo(int x, int y) {
        int l = GetSystemMetrics(76), t = GetSystemMetrics(77), w = GetSystemMetrics(78), h = GetSystemMetrics(79);
        Send(new INPUT { mouse = new MOUSEINPUT { dx = (int)(((x - l) * 65536L + 32768) / w), dy = (int)(((y - t) * 65536L + 32768) / h), flags = 0xC001 } });
    }
    // As a mouse reports it, not as a tablet does.
    public static void Nudge(int dx, int dy) { Send(new INPUT { mouse = new MOUSEINPUT { dx = dx, dy = dy, flags = 1 } }); }
    public static void Button(bool down) { Send(new INPUT { mouse = new MOUSEINPUT { flags = down ? 2u : 4u } }); }
    public static void RightButton(bool down) { Send(new INPUT { mouse = new MOUSEINPUT { flags = down ? 8u : 0x10u } }); }
    public static void Wheel(int notches) { Send(new INPUT { mouse = new MOUSEINPUT { flags = 0x0800, data = notches * 120 } }); }
    public static void Glide(int x0, int y0, int x1, int y1, int ms) {
        int steps = Math.Max(1, ms / 15);
        for (int i = 1; i <= steps; i++) { MoveTo(x0 + (x1 - x0) * i / steps, y0 + (y1 - y0) * i / steps); Thread.Sleep(15); }
    }

    // ---- windows
    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int l, t, r, b; }
    delegate bool EnumProc(IntPtr h, IntPtr p);
    [DllImport("user32")] static extern bool EnumWindows(EnumProc f, IntPtr p);
    [DllImport("user32", CharSet = CharSet.Unicode)] static extern int GetClassNameW(IntPtr h, StringBuilder s, int n);
    [DllImport("user32", CharSet = CharSet.Unicode)] static extern int GetWindowTextW(IntPtr h, StringBuilder s, int n);
    [DllImport("user32")] static extern uint GetWindowThreadProcessId(IntPtr h, out int pid);
    [DllImport("user32")] static extern bool GetWindowRect(IntPtr h, out RECT r);
    [DllImport("user32")] static extern IntPtr SetThreadDpiAwarenessContext(IntPtr c);
    [DllImport("user32")] static extern bool SetProcessDpiAwarenessContext(IntPtr c);
    [DllImport("user32")] public static extern bool IsWindowVisible(IntPtr h);
    [DllImport("user32")] public static extern IntPtr GetForegroundWindow();
    [DllImport("user32")] public static extern bool PostMessageW(IntPtr h, uint m, IntPtr w, IntPtr l);
    [DllImport("user32")] public static extern bool LockWorkStation();
    // Without this Windows scales every pixel that goes in or out.
    public static void Aware() { SetProcessDpiAwarenessContext((IntPtr)(-4)); SetThreadDpiAwarenessContext((IntPtr)(-4)); }
    // Whether the thread of this window has the mouse for it, and whether it is the active one there and in front: "captured,
    // active, in front of nobody" is what it is while the left button is held on it. Who is in front, otherwise.
    [StructLayout(LayoutKind.Sequential)] struct GUITHREADINFO { public int size, flags; public IntPtr active, focus, capture, menu, moveSize, caret; public RECT at; }
    [DllImport("user32")] static extern bool GetGUIThreadInfo(uint thread, ref GUITHREADINFO info);
    public static string StateOf(IntPtr h) {
        int pid;
        var info = new GUITHREADINFO { size = Marshal.SizeOf(typeof(GUITHREADINFO)) };
        if (!GetGUIThreadInfo(GetWindowThreadProcessId(h, out pid), ref info)) return "gone";
        IntPtr front = GetForegroundWindow();
        return (info.capture == h ? "captured" : "NOT captured") + (info.active == h ? ", active" : ", not active") +
               (front == h ? ", in front" : ", in front is " + (front == IntPtr.Zero ? "nobody" : ClassOf(front)));
    }
    // Holds the left button for so long where the pointer is, which is on this window, and looks at it every millisecond or
    // two from before that to `after` ms after it. What it was at first, and each time that this was another.
    public static string[] Press(IntPtr h, int held, int after) {
        var all = new List<string>();
        var clock = System.Diagnostics.Stopwatch.StartNew();
        string last = StateOf(h);
        all.Add("before: " + last);
        Button(true);
        bool up = false;
        while (clock.ElapsedMilliseconds < held + after) {
            if (!up && clock.ElapsedMilliseconds >= held) { Button(false); up = true; all.Add(clock.ElapsedMilliseconds + " ms: the button is let go of"); }
            string now = StateOf(h);
            if (now != last) all.Add(clock.ElapsedMilliseconds + " ms: " + now);
            last = now;
            Thread.Sleep(1);
        }
        return all.ToArray();
    }
    public static string ClassOf(IntPtr h) { var s = new StringBuilder(256); GetClassNameW(h, s, 256); return s.ToString(); }
    public static string TitleOf(IntPtr h) { var s = new StringBuilder(512); GetWindowTextW(h, s, 512); return s.ToString(); }
    public static int PidOf(IntPtr h) { int pid; GetWindowThreadProcessId(h, out pid); return pid; }
    public static int[] RectOf(IntPtr h) { RECT r; GetWindowRect(h, out r); return new[] { r.l, r.t, r.r - r.l, r.b - r.t }; }
    public static int Height(IntPtr h) { return RectOf(h)[3]; }
    // The top-level windows of a process with this class; 0 and "" for any.
    public static IntPtr[] Windows(int pid, string cls) {
        var all = new List<IntPtr>();
        EnumWindows((h, p) => { if ((pid == 0 || PidOf(h) == pid) && (cls == "" || ClassOf(h) == cls)) all.Add(h); return true; }, IntPtr.Zero);
        return all.ToArray();
    }
    [StructLayout(LayoutKind.Sequential)] struct NOTIFYICONIDENTIFIER { public int cb; public IntPtr hwnd; public uint id; public Guid guid; }
    [DllImport("shell32")] static extern int Shell_NotifyIconGetRect(ref NOTIFYICONIDENTIFIER i, out RECT r);
    // The window that the mouse would reach at a point.
    [StructLayout(LayoutKind.Sequential)] struct SPOT { public int x, y; }
    [DllImport("user32")] static extern IntPtr WindowFromPoint(SPOT p);
    public static IntPtr At(int x, int y) { return WindowFromPoint(new SPOT { x = x, y = y }); }
    // Where the shell has a tray icon, or why it has none.
    public static string TrayIcon(IntPtr window, uint id) {
        var i = new NOTIFYICONIDENTIFIER { hwnd = window, id = id };
        i.cb = Marshal.SizeOf(i);
        RECT r;
        int hr = Shell_NotifyIconGetRect(ref i, out r);
        return hr < 0 ? "none, 0x" + hr.ToString("X8") : "at " + r.l + "," + r.t + " " + (r.r - r.l) + "x" + (r.b - r.t) + (hr == 1 ? ", in the overflow" : "");
    }

    // ---- a popup menu that is open, read from its window (UI Automation does not always see into one)
    [DllImport("user32")] static extern IntPtr SendMessageW(IntPtr h, uint m, IntPtr w, IntPtr l);
    [DllImport("user32")] static extern int GetMenuItemCount(IntPtr menu);
    [DllImport("user32", CharSet = CharSet.Unicode)] static extern int GetMenuStringW(IntPtr menu, uint item, StringBuilder s, int n, uint flags);
    [DllImport("user32")] static extern uint GetMenuState(IntPtr menu, uint item, uint flags);
    [DllImport("user32")] static extern bool GetMenuItemRect(IntPtr window, IntPtr menu, uint item, out RECT r);
    // "text|state|x,y,w,h" for each item; state has MF_GRAYED 1, MF_DISABLED 2, MF_CHECKED 8, MF_SEPARATOR 0x800.
    public static string[] MenuItems(IntPtr menuWindow) {
        IntPtr menu = SendMessageW(menuWindow, 0x01E1, IntPtr.Zero, IntPtr.Zero);  // MN_GETHMENU
        if (menu == IntPtr.Zero) return new string[0];
        int n = GetMenuItemCount(menu);
        var items = new string[Math.Max(n, 0)];
        for (int i = 0; i < n; i++) {
            var text = new StringBuilder(256);
            GetMenuStringW(menu, (uint)i, text, text.Capacity, 0x400);  // MF_BYPOSITION
            uint state = GetMenuState(menu, (uint)i, 0x400);
            RECT r;
            GetMenuItemRect(IntPtr.Zero, menu, (uint)i, out r);
            items[i] = text + "|" + state + "|" + r.l + "," + r.t + "," + (r.r - r.l) + "," + (r.b - r.t);
        }
        return items;
    }

    // ---- elevated or not
    [DllImport("kernel32", SetLastError = true)] static extern IntPtr OpenProcess(uint access, bool inherit, int pid);
    [DllImport("kernel32")] static extern bool CloseHandle(IntPtr h);
    [DllImport("advapi32", SetLastError = true)] static extern bool OpenProcessToken(IntPtr process, uint access, out IntPtr token);
    [DllImport("advapi32", SetLastError = true)] static extern bool GetTokenInformation(IntPtr token, int kind, out int value, int size, out int used);
    [DllImport("kernel32", CharSet = CharSet.Unicode)] static extern bool QueryFullProcessImageNameW(IntPtr process, int flags, StringBuilder path, ref int size);
    // The file a process runs from; unlike Process.Path this works for an elevated process too.
    public static string ImageOf(int pid) {
        IntPtr process = OpenProcess(0x1000, false, pid);
        if (process == IntPtr.Zero) return "";
        var path = new StringBuilder(1024);
        int size = path.Capacity;
        bool ok = QueryFullProcessImageNameW(process, 0, path, ref size);
        CloseHandle(process);
        return ok ? path.ToString() : "";
    }
    // "elevated" or "not elevated", with the kind of token: 1 nothing to elevate to, 2 elevated, 3 elevation held back.
    public static string Elevation(int pid) {
        IntPtr process = OpenProcess(0x1000, false, pid);  // PROCESS_QUERY_LIMITED_INFORMATION
        if (process == IntPtr.Zero) return "unknown, " + Marshal.GetLastWin32Error();
        IntPtr token;
        if (!OpenProcessToken(process, 8, out token)) { int e = Marshal.GetLastWin32Error(); CloseHandle(process); return "unknown, " + e; }
        int kind, elevated, used;
        GetTokenInformation(token, 18, out kind, 4, out used);      // TokenElevationType
        GetTokenInformation(token, 20, out elevated, 4, out used);  // TokenElevation
        CloseHandle(token);
        CloseHandle(process);
        return (elevated != 0 ? "elevated" : "not elevated") + ", type " + kind;
    }

    // ---- the screen
    // Everything that DWM composes is in it, SoundHUD's windows as well.
    public static void Shot(string path, int x, int y, int w, int h) {
        if (w <= 0) { x = GetSystemMetrics(76); y = GetSystemMetrics(77); w = GetSystemMetrics(78); h = GetSystemMetrics(79); }
        using (var b = new Bitmap(w, h, PixelFormat.Format32bppRgb)) {
            using (var g = Graphics.FromImage(b)) g.CopyFromScreen(x, y, 0, 0, new Size(w, h));
            b.Save(path, ImageFormat.Png);
        }
    }
    // How many pixels of a part of the screen are not white, as a screenshot sees it.
    public static int NotWhite(int x, int y, int w, int h) {
        int n = 0;
        using (var b = new Bitmap(w, h, PixelFormat.Format32bppRgb)) {
            using (var g = Graphics.FromImage(b)) g.CopyFromScreen(x, y, 0, 0, new Size(w, h));
            for (int i = 0; i < w * h; i++) if ((b.GetPixel(i % w, i / w).ToArgb() & 0xFFFFFF) != 0xFFFFFF) n++;
        }
        return n;
    }
    static int[] Pixels(int x, int y, int w, int h) {
        using (var b = new Bitmap(w, h, PixelFormat.Format32bppRgb)) {
            using (var g = Graphics.FromImage(b)) g.CopyFromScreen(x, y, 0, 0, new Size(w, h));
            var data = b.LockBits(new Rectangle(0, 0, w, h), ImageLockMode.ReadOnly, PixelFormat.Format32bppRgb);
            var all = new int[w * h];
            Marshal.Copy(data.Scan0, all, 0, all.Length);
            b.UnlockBits(data);
            return all;
        }
    }
    static int Green(int pixel) { return pixel >> 8 & 0xFF; }
    // A number for what a part of the screen looks like: the same only for the same picture.
    public static string Print(int x, int y, int w, int h) {
        ulong n = 14695981039346656037;
        foreach (int p in Pixels(x, y, w, h)) n = (n ^ (uint)(p & 0xFFFFFF)) * 1099511628211;
        return n.ToString("X16");
    }
    // White on black: how many rows down the first bright pixel of each column is, or the height where there is none.
    public static int[] Tops(int x, int y, int w, int h) {
        int[] all = Pixels(x, y, w, h), tops = new int[w];
        for (int i = 0; i < w; ++i) while (tops[i] < h && Green(all[tops[i] * w + i]) < 150) ++tops[i];
        return tops;
    }
    // And where the first bright stretch of a row ends: that of a bar, and not the mark of its peak further on.
    public static int Reach(int x, int y, int w) {
        int[] row = Pixels(x, y, w, 1);
        int i = 0;
        while (i < w && Green(row[i]) < 150) ++i;
        while (i < w && Green(row[i]) >= 150) ++i;
        return i;
    }
    // The share of the pixels, in hundredths, that are another one after so long.
    public static double Changed(int x, int y, int w, int h, int ms) {
        int[] a = Pixels(x, y, w, h);
        Thread.Sleep(ms);
        int[] b = Pixels(x, y, w, h);
        int other = 0;
        for (int i = 0; i < a.Length; ++i) if (Math.Abs(Green(a[i]) - Green(b[i])) > 40) ++other;
        return 100.0 * other / a.Length;
    }
    // ---- what can be read, and through what
    static double Linear(int c) { double v = c / 255.0; return v <= 0.04045 ? v / 12.92 : Math.Pow((v + 0.055) / 1.055, 2.4); }
    static double Luminance(int p) { return 0.2126 * Linear(p >> 16 & 255) + 0.7152 * Linear(p >> 8 & 255) + 0.0722 * Linear(p & 255); }
    // As WCAG has it: 1 for the same colour, 21 for black on white.
    public static double Contrast(int a, int b) { double x = Luminance(a), y = Luminance(b); return (Math.Max(x, y) + 0.05) / (Math.Min(x, y) + 0.05); }
    public static string Name(int p) { return "#" + (p & 0xFFFFFF).ToString("X6"); }
    static int Middle(int[] all, int shift) { var v = new int[all.Length]; for (int i = 0; i < v.Length; ++i) v[i] = all[i] >> shift & 255; Array.Sort(v); return v[v.Length / 2]; }
    static int Vivid(int p) { int r = p >> 16 & 255, g = p >> 8 & 255, b = p & 255; return Math.Max(r, Math.Max(g, b)) - Math.Min(r, Math.Min(g, b)); }
    // What is written in a part of the screen, on what, and the contrast of the two: { ink, ground, contrast }. The ground is the
    // colour in the middle of all; the ink what stands out from it most, or with `coloured` what has the most colour.
    public static double[] Ink(int x, int y, int w, int h, bool coloured) {
        int[] all = Pixels(x, y, w, h);
        int ground = Middle(all, 16) << 16 | Middle(all, 8) << 8 | Middle(all, 0), ink = ground;
        double most = -1;
        foreach (int p in all) { double v = coloured ? Vivid(p) : Contrast(p, ground); if (v > most) { most = v; ink = p & 0xFFFFFF; } }
        return new[] { ink, ground, Contrast(ink, ground) };
    }
    // How sharp what is there is: by how much a pixel differs from its neighbour, on average. Text on white is above 20, and the
    // same blurred is below 1.
    public static double Sharp(int x, int y, int w, int h) { return Film.SharpIn(Pixels(x, y, w, h), w, 0, 0, w, h); }

    [StructLayout(LayoutKind.Sequential)] struct LUID { public uint low; public int high; }
    [StructLayout(LayoutKind.Sequential)] struct SCALE { public int type, size; public LUID adapter; public uint id; public int a, b, c; }
    [DllImport("user32")] static extern int GetDisplayConfigBufferSizes(uint flags, out uint paths, out uint modes);
    [DllImport("user32")] static extern int QueryDisplayConfig(uint flags, ref uint np, IntPtr p, ref uint nm, IntPtr m, IntPtr topology);
    [DllImport("user32")] static extern int DisplayConfigGetDeviceInfo(ref SCALE s);
    [DllImport("user32")] static extern int DisplayConfigSetDeviceInfo(ref SCALE s);
    static readonly int[] kScales = { 100, 125, 150, 175, 200, 225, 250, 300, 350, 400, 450, 500 };
    const int kPath = 72, kMode = 64;  // the sizes of DISPLAYCONFIG_PATH_INFO, which begins with the source, and _MODE_INFO
    // The scaling of the n-th monitor, set at once, as the display settings do it: with two kinds of request that are in
    // no header. 0 percent only reads.
    public static string SetScale(int monitor, int percent) {
        uint np, nm;
        GetDisplayConfigBufferSizes(2, out np, out nm);
        IntPtr paths = Marshal.AllocHGlobal((int)np * kPath), modes = Marshal.AllocHGlobal((int)nm * kMode);
        try {
            int e = QueryDisplayConfig(2, ref np, paths, ref nm, modes, IntPtr.Zero);
            if (e != 0 || monitor >= np) return "no monitor " + monitor + " (" + e + ", " + np + " paths)";
            var adapter = (LUID)Marshal.PtrToStructure(IntPtr.Add(paths, monitor * kPath), typeof(LUID));
            uint id = (uint)Marshal.ReadInt32(paths, monitor * kPath + 8);
            var get = new SCALE { type = -3, size = 32, adapter = adapter, id = id };
            if ((e = DisplayConfigGetDeviceInfo(ref get)) != 0) return "cannot read the scaling: " + e;
            int recommended = Math.Abs(get.a), was = kScales[recommended + get.b];
            if (percent == 0) return was + "%";
            var set = new SCALE { type = -4, size = 24, adapter = adapter, id = id, a = Array.IndexOf(kScales, percent) - recommended };
            e = DisplayConfigSetDeviceInfo(ref set);
            return was + "% -> " + percent + "%" + (e == 0 ? "" : " failed: " + e);
        } finally {
            Marshal.FreeHGlobal(paths);
            Marshal.FreeHGlobal(modes);
        }
    }
}

// The screen as it changes: copies of some parts of it as fast as they come, each with its time and where the pointer was. One
// that is like the one before is not kept.
public static class Film {
    [StructLayout(LayoutKind.Sequential)] struct POINT { public int x, y; }
    [StructLayout(LayoutKind.Sequential)] struct HEADER { public int size, width, height; public short planes, bits; public int compression, image, px, py, used, important; }
    [DllImport("user32")] static extern bool GetCursorPos(out POINT p);
    [DllImport("user32")] static extern IntPtr GetDC(IntPtr h);
    [DllImport("user32")] static extern int ReleaseDC(IntPtr h, IntPtr dc);
    [DllImport("gdi32")] static extern IntPtr CreateCompatibleDC(IntPtr dc);
    [DllImport("gdi32")] static extern bool DeleteDC(IntPtr dc);
    [DllImport("gdi32")] static extern IntPtr CreateDIBSection(IntPtr dc, ref HEADER info, uint use, out IntPtr bits, IntPtr section, uint offset);
    [DllImport("gdi32")] static extern IntPtr SelectObject(IntPtr dc, IntPtr o);
    [DllImport("gdi32")] static extern bool DeleteObject(IntPtr o);
    [DllImport("gdi32")] static extern bool BitBlt(IntPtr to, int x, int y, int w, int h, IntPtr from, int fx, int fy, uint how);
    class Frame { public double at; public int x, y; public int[] pixels; }
    static List<Frame> all = new List<Frame>();
    static int[][] parts;  // of the screen: x, y, width, height. In a frame they are one below the other
    static int width, height, most;
    static Thread thread;
    static volatile bool stop, ready;
    static double zero;
    public static int Copies;
    public static double Seconds;
    public static int Count { get { return all.Count; } }
    static double Now() { return System.Diagnostics.Stopwatch.GetTimestamp() * 1000.0 / System.Diagnostics.Stopwatch.Frequency; }
    // Times are counted from here.
    public static void Mark() { zero = Now(); }
    // At most so many frames are kept.
    public static void Start(int[][] of, int keep) {
        parts = of;
        most = keep;
        width = height = 0;
        foreach (int[] p in parts) { width = Math.Max(width, p[2]); height += p[3]; }
        all = new List<Frame>();
        GC.Collect();
        stop = ready = false;
        Copies = 0;
        Mark();
        thread = new Thread(Run) { Priority = ThreadPriority.AboveNormal };
        thread.Start();
        while (!ready) Thread.Sleep(1);
    }
    public static void Stop() { stop = true; thread.Join(); }
    static void Run() {
        int l = int.MaxValue, t = int.MaxValue, r = 0, b = 0;
        foreach (int[] p in parts) { l = Math.Min(l, p[0]); t = Math.Min(t, p[1]); r = Math.Max(r, p[0] + p[2]); b = Math.Max(b, p[1] + p[3]); }
        int w = r - l, h = b - t;
        IntPtr screen = GetDC(IntPtr.Zero), dc = CreateCompatibleDC(screen), bits;
        var info = new HEADER { size = 40, width = w, height = -h, planes = 1, bits = 32 };
        IntPtr dib = CreateDIBSection(dc, ref info, 0, out bits, IntPtr.Zero, 0), old = SelectObject(dc, dib);
        var now = new int[width * height];
        int[] last = null;
        double began = Now();
        while (!stop) {
            double at = Now();
            POINT pointer;
            GetCursorPos(out pointer);
            // All of it in one go, so that the parts are of the same moment.
            BitBlt(dc, 0, 0, w, h, screen, l, t, 0x00CC0020);
            int row = 0;
            foreach (int[] p in parts)
                for (int y = 0; y < p[3]; ++y, ++row) Marshal.Copy(new IntPtr(bits.ToInt64() + ((long)(p[1] - t + y) * w + p[0] - l) * 4), now, row * width, p[2]);
            ++Copies;
            ready = true;
            bool same = last != null;
            for (int i = 0; same && i < now.Length; ++i) same = ((now[i] ^ last[i]) & 0xFFFFFF) == 0;
            if (same || all.Count >= most) continue;
            last = now;
            all.Add(new Frame { at = at, x = pointer.x, y = pointer.y, pixels = last });
            now = new int[width * height];
        }
        Seconds = (Now() - began) / 1000;
        SelectObject(dc, old);
        DeleteObject(dib);
        DeleteDC(dc);
        ReleaseDC(IntPtr.Zero, screen);
    }
    public static double SharpIn(int[] pixels, int across, int x, int y, int w, int h) {
        double sum = 0;
        for (int j = y; j < y + h; ++j) for (int i = x + 1; i < x + w; ++i) sum += Math.Abs((pixels[j * across + i] >> 8 & 255) - (pixels[j * across + i - 1] >> 8 & 255));
        return sum / ((w - 1) * h);
    }
    // Where a part of the screen is in a frame: the point, or null where no frame has it.
    static int[] Find(int x, int y, int w, int h) {
        int row = 0;
        foreach (int[] p in parts) {
            if (x >= p[0] && y >= p[1] && x + w <= p[0] + p[2] && y + h <= p[1] + p[3]) return new[] { x - p[0], row + y - p[1] };
            row += p[3];
        }
        return null;
    }
    public static double At(int frame) { return all[frame].at - zero; }
    // Of a part of the screen in one frame: red, green, blue on average, and how sharp it is. With `by` the part is counted from
    // where the pointer was, so that it stays on what the pointer drags. Null when it is not in the frame.
    public static double[] Read(int frame, int[] part, bool by) {
        Frame f = all[frame];
        int[] at = Find(part[0] + (by ? f.x : 0), part[1] + (by ? f.y : 0), part[2], part[3]);
        if (at == null) return null;
        double r = 0, g = 0, b = 0;
        for (int j = at[1]; j < at[1] + part[3]; ++j)
            for (int i = at[0]; i < at[0] + part[2]; ++i) { int p = f.pixels[j * width + i]; r += p >> 16 & 255; g += p >> 8 & 255; b += p & 255; }
        double n = part[2] * part[3];
        return new[] { r / n, g / n, b / n, SharpIn(f.pixels, width, at[0], at[1], part[2], part[3]) };
    }
    // These frames beside each other in one picture, each with its time above it.
    public static void Sheet(string path, int[] frames, int columns, double scale) {
        int w = (int)(width * scale), h = (int)(height * scale), rows = (frames.Length + columns - 1) / columns;
        using (var sheet = new Bitmap(columns * (w + 6), rows * (h + 24), PixelFormat.Format32bppRgb))
        using (var g = Graphics.FromImage(sheet))
        using (var font = new Font("Segoe UI", 14, GraphicsUnit.Pixel)) {
            g.InterpolationMode = System.Drawing.Drawing2D.InterpolationMode.HighQualityBicubic;
            for (int i = 0; i < frames.Length; ++i) {
                int x = i % columns * (w + 6), y = i / columns * (h + 24);
                using (var one = new Bitmap(width, height, PixelFormat.Format32bppRgb)) {
                    var data = one.LockBits(new Rectangle(0, 0, width, height), ImageLockMode.WriteOnly, PixelFormat.Format32bppRgb);
                    Marshal.Copy(all[frames[i]].pixels, 0, data.Scan0, width * height);
                    one.UnlockBits(data);
                    g.DrawImage(one, x, y + 21, w, h);
                }
                g.DrawString("frame " + frames[i] + ", " + At(frames[i]).ToString("0") + " ms", font, Brushes.Yellow, x + 2, y + 1);
            }
            sheet.Save(path, ImageFormat.Png);
        }
    }
}

// Every call looks the device up anew: they come and go in these checks.
public static class Sound {
    [ComImport, Guid("BCDE0395-E52F-467C-8E3D-C4579291692E")] class Enumerator { }
    [ComImport, Guid("A95664D2-9614-4F35-A746-DE8DB63617E6"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface IEnumerator {
        [PreserveSig] int EnumAudioEndpoints(int flow, int states, out ICollection all);
        [PreserveSig] int GetDefaultAudioEndpoint(int flow, int role, out IDevice device);
        [PreserveSig] int GetDevice([MarshalAs(UnmanagedType.LPWStr)] string id, out IDevice device);
    }
    [ComImport, Guid("0BD7A1BE-7A1A-44DB-8397-CC5392387B5E"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface ICollection { void GetCount(out uint n); void Item(uint i, out IDevice device); }
    [ComImport, Guid("D666063F-1587-4E43-81F1-B948E807363F"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface IDevice {
        [PreserveSig] int Activate(ref Guid iid, int context, IntPtr parameters, [MarshalAs(UnmanagedType.IUnknown)] out object o);
        void OpenPropertyStore(int access, out IStore store);
        void GetId([MarshalAs(UnmanagedType.LPWStr)] out string id);
        void GetState(out int state);
    }
    [StructLayout(LayoutKind.Sequential)] struct PROPERTYKEY { public Guid fmtid; public int pid; }
    [StructLayout(LayoutKind.Sequential)] struct PROPVARIANT { public short vt, r1, r2, r3; public IntPtr p, q; }
    [ComImport, Guid("886D8EEB-8CF2-4446-8D02-CDBA1DBDCF99"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface IStore { void GetCount(out int n); void GetAt(int i, out PROPERTYKEY k); void GetValue(ref PROPERTYKEY k, out PROPVARIANT v);
        [PreserveSig] int SetValue(ref PROPERTYKEY k, ref PROPVARIANT v); [PreserveSig] int Commit(); }
    [ComImport, Guid("5CDF2C82-841E-4546-9722-0CF74078229A"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface IVolume {
        void Register(IntPtr c); void Unregister(IntPtr c); void GetChannelCount(out uint n);
        void SetLevel(float l, IntPtr context); void SetScalar(float l, IntPtr context);
        void GetLevel(out float l); void GetScalar(out float l);
        void SetChannelLevel(uint c, float l, IntPtr x); void SetChannelScalar(uint c, float l, IntPtr x);
        void GetChannelLevel(uint c, out float l); void GetChannelScalar(uint c, out float l);
        void SetMute(int mute, IntPtr context); void GetMute(out int mute);
    }
    [ComImport, Guid("C02216F6-8C67-4B5B-9D00-D008E73E0064"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface IMeter { void GetPeakValue(out float p); }
    // What Windows' own sound settings use; in no header. Declared here apart from SoundHUD, and with the formats.
    [ComImport, Guid("870AF99C-171D-4F9E-AF0D-E63DF40C2BC9")] class PolicyClient { }
    [ComImport, Guid("F8679F50-850A-41CF-9C72-430F290290C8"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface IPolicy {
        [PreserveSig] int GetMixFormat([MarshalAs(UnmanagedType.LPWStr)] string id, out IntPtr format);
        [PreserveSig] int GetDeviceFormat([MarshalAs(UnmanagedType.LPWStr)] string id, int byDefault, out IntPtr format);
        [PreserveSig] int ResetDeviceFormat([MarshalAs(UnmanagedType.LPWStr)] string id);
        [PreserveSig] int SetDeviceFormat([MarshalAs(UnmanagedType.LPWStr)] string id, IntPtr device, IntPtr mix);
        [PreserveSig] int GetProcessingPeriod(); [PreserveSig] int SetProcessingPeriod();
        [PreserveSig] int GetShareMode(); [PreserveSig] int SetShareMode();
        [PreserveSig] int GetPropertyValue(); [PreserveSig] int SetPropertyValue();
        [PreserveSig] int SetDefaultEndpoint([MarshalAs(UnmanagedType.LPWStr)] string id, int role);
        [PreserveSig] int SetEndpointVisibility([MarshalAs(UnmanagedType.LPWStr)] string id, int visible);
    }

    static IEnumerator All() { return (IEnumerator)new Enumerator(); }
    static string IdOf(IDevice d) { string id; d.GetId(out id); return id; }
    static T Get<T>(string id) where T : class {
        IDevice d;
        object o;
        Guid iid = typeof(T).GUID;
        return All().GetDevice(id, out d) == 0 && d.Activate(ref iid, 23, IntPtr.Zero, out o) == 0 ? (T)o : null;
    }
    // Of the default outputs for console, multimedia and communications; "" where there is none.
    public static string[] Defaults() { return Defaults(0); }
    public static string[] InputDefaults() { return Defaults(1); }  // and of the recording devices
    static string[] Defaults(int flow) {
        var ids = new string[3];
        for (int role = 0; role < 3; role++) { IDevice d; ids[role] = All().GetDefaultAudioEndpoint(flow, role, out d) == 0 ? IdOf(d) : ""; }
        return ids;
    }
    // "id|name" of each output that is there, sorted by id.
    public static string[] Outputs() { return Devices(0); }
    public static string[] Inputs() { return Devices(1); }
    static string[] Devices(int flow) {
        ICollection c;
        uint n;
        var all = new List<string>();
        if (All().EnumAudioEndpoints(flow, 1, out c) != 0) return all.ToArray();
        c.GetCount(out n);
        for (uint i = 0; i < n; i++) {
            IDevice d; IStore s; PROPVARIANT v;
            c.Item(i, out d);
            d.OpenPropertyStore(0, out s);
            var name = new PROPERTYKEY { fmtid = new Guid("a45c254e-df1c-4efd-8020-67d146a850e0"), pid = 14 };
            s.GetValue(ref name, out v);
            all.Add(IdOf(d) + "|" + (v.vt == 31 ? Marshal.PtrToStringUni(v.p) : ""));
        }
        all.Sort(StringComparer.Ordinal);
        return all.ToArray();
    }
    public static void SetDefault(string id) {
        for (int role = 0; role < 3; role++) Marshal.ThrowExceptionForHR(((IPolicy)new PolicyClient()).SetDefaultEndpoint(id, role));
    }
    // "Disable" and "Enable" of an output in the sound settings.
    public static string Show(string id, bool visible) { return "0x" + ((IPolicy)new PolicyClient()).SetEndpointVisibility(id, visible ? 1 : 0).ToString("X8"); }
    public static float Volume(string id) { var v = Get<IVolume>(id); if (v == null) return -1; float l; v.GetScalar(out l); return l; }
    public static void SetVolume(string id, float l) { Get<IVolume>(id).SetScalar(l, IntPtr.Zero); }
    public static bool Muted(string id) { int m; Get<IVolume>(id).GetMute(out m); return m != 0; }
    public static void SetMuted(string id, bool m) { Get<IVolume>(id).SetMute(m ? 1 : 0, IntPtr.Zero); }
    // The loudest of a while.
    public static float Peak(string id, int ms) {
        var m = Get<IMeter>(id);
        float most = 0;
        for (int t = 0; m != null && t < ms; t += 20) { float p; m.GetPeakValue(out p); most = Math.Max(most, p); Thread.Sleep(20); }
        return most;
    }
    public static string Format(string id) {
        IntPtr f;
        int e = ((IPolicy)new PolicyClient()).GetDeviceFormat(id, 0, out f);
        if (e != 0 || f == IntPtr.Zero) return "0x" + e.ToString("X8");
        return Marshal.ReadInt32(f, 4) + " Hz, " + Marshal.ReadInt16(f, 14) + " bit, " + Marshal.ReadInt16(f, 2) + " channels";
    }
    // The same as "48000/24": the bits that count, which are fewer than those of the container where 24 come in 32.
    public static string RateAndBits(string id) {
        IntPtr f;
        int e = ((IPolicy)new PolicyClient()).GetDeviceFormat(id, 0, out f);
        if (e != 0 || f == IntPtr.Zero) return "0x" + e.ToString("X8");
        return Marshal.ReadInt32(f, 4) + "/" + Marshal.ReadInt16(f, Marshal.ReadInt16(f, 16) >= 22 ? 18 : 14);
    }
    // What kind of device it is (EndpointFormFactor): 1 speakers, 3 headphones, 5 a headset.
    static PROPERTYKEY formKey = new PROPERTYKEY { fmtid = new Guid("1da5d803-d492-4edd-8c23-e0c0ffee7f0e"), pid = 0 };
    public static int Form(string id) {
        IDevice d; IStore s; PROPVARIANT v;
        if (All().GetDevice(id, out d) != 0) return -1;
        d.OpenPropertyStore(0, out s);
        s.GetValue(ref formKey, out v);
        return v.vt == 0 ? -1 : (int)((long)v.p & 0xFFFFFFFF);
    }
    // Says that it is another kind. Needs an administrator. Returns what it is afterwards.
    public static string SetForm(string id, int form) {
        IDevice d; IStore s;
        if (All().GetDevice(id, out d) != 0) return "no device";
        d.OpenPropertyStore(2, out s);  // STGM_READWRITE
        var v = new PROPVARIANT { vt = 19, p = (IntPtr)form };  // VT_UI4
        int e = s.SetValue(ref formKey, ref v);
        if (e == 0) e = s.Commit();
        return (e == 0 ? "" : "0x" + e.ToString("X8") + ", ") + Form(id);
    }
    // The two boxes under "Exclusive Mode" in the properties of a device, "1 1" where both are ticked: that a program may
    // take it for itself, and that it goes before the others then. "-" for one that nobody has touched yet.
    public static string ExclusiveBoxes(string id) {
        IDevice d; IStore s;
        if (All().GetDevice(id, out d) != 0) return "no device";
        d.OpenPropertyStore(0, out s);
        var boxes = new string[2];
        for (int i = 0; i < 2; i++) {
            var key = new PROPERTYKEY { fmtid = new Guid("b3f8fa53-0004-438e-9003-51a46e139bfc"), pid = 3 + i };
            PROPVARIANT v;
            s.GetValue(ref key, out v);
            boxes[i] = v.vt == 0 ? "-" : ((long)v.p & 0xFFFFFFFF).ToString();
        }
        return boxes[0] + " " + boxes[1];
    }
    [ComImport, Guid("1CB9AD4C-DBFA-4C32-B178-C2F568A703B2"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface IClient {
        [PreserveSig] int Initialize(int mode, int flags, long buffer, long period, IntPtr format, IntPtr session);
        [PreserveSig] int GetBufferSize(out uint frames);
        [PreserveSig] int GetStreamLatency(out long latency);
        [PreserveSig] int GetCurrentPadding(out uint frames);
        [PreserveSig] int IsFormatSupported(int mode, IntPtr format, IntPtr closest);
        [PreserveSig] int GetMixFormat(out IntPtr format);
        [PreserveSig] int GetDevicePeriod(out long shared, out long least);
        [PreserveSig] int Start();
        [PreserveSig] int Stop();
        [PreserveSig] int Reset();
        [PreserveSig] int SetEventHandle(IntPtr handle);
        [PreserveSig] int GetService(ref Guid iid, [MarshalAs(UnmanagedType.IUnknown)] out object o);
    }
    [ComImport, Guid("C8ADBD64-E71E-48A0-A4DE-185C395CD317"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface ICaptureClient {
        [PreserveSig] int GetBuffer(out IntPtr data, out uint frames, out int flags, out long position, out long clock);
        [PreserveSig] int ReleaseBuffer(uint frames);
        [PreserveSig] int GetNextPacketSize(out uint frames);
    }
    // Records a device as any program would, to say when a sound begins in what programs get. One at a time, and nothing is
    // kept but how loud each piece of 1 ms was. Times are milliseconds of QueryPerformanceCounter.
    public static class Ear {
        struct Piece { public double at, got; public float peak; }
        static List<Piece> all;
        static Thread thread;
        static volatile bool stop;
        public static volatile string Said;
        public static double Now() { return System.Diagnostics.Stopwatch.GetTimestamp() * 1000.0 / System.Diagnostics.Stopwatch.Frequency; }
        public static void Open(string id) {
            all = new List<Piece>();
            stop = false;
            Said = null;
            thread = new Thread(() => Listen(id));
            thread.SetApartmentState(ApartmentState.MTA);
            thread.Priority = ThreadPriority.Highest;
            thread.Start();
            while (Said == null) Thread.Sleep(5);
        }
        public static void Close() { stop = true; thread.Join(); }
        static void Listen(string id) {
            var client = Get<IClient>(id);
            if (client == null) { Said = "no device"; return; }
            IntPtr format;
            object o;
            client.GetMixFormat(out format);  // 32 bit float
            int e = client.Initialize(0, 0, 10000000, 0, format, IntPtr.Zero);
            Guid iid = typeof(ICaptureClient).GUID;
            if (e != 0 || (e = client.GetService(ref iid, out o)) != 0 || (e = client.Start()) != 0) { Said = "0x" + e.ToString("X8"); return; }
            var capture = (ICaptureClient)o;
            int rate = Marshal.ReadInt32(format, 4), channels = Marshal.ReadInt16(format, 2), step = rate / 1000;
            Said = rate + " Hz, " + channels + " channels";
            while (!stop) {
                uint next, frames;
                while (capture.GetNextPacketSize(out next) == 0 && next > 0) {
                    IntPtr data;
                    int flags;
                    long position, clock;
                    if (capture.GetBuffer(out data, out frames, out flags, out position, out clock) != 0) break;
                    double got = Now();
                    var samples = new float[frames * channels];
                    if ((flags & 2) == 0) Marshal.Copy(data, samples, 0, samples.Length);
                    capture.ReleaseBuffer(frames);
                    // What is left over of less than half a piece could be one sample, and that says nothing.
                    lock (all) for (int from = 0; from + step / 2 < frames; from += step) {
                        float most = 0;
                        for (int i = from * channels; i < Math.Min(from + step, (int)frames) * channels; i++) most = Math.Max(most, Math.Abs(samples[i]));
                        all.Add(new Piece { at = clock / 10000.0 + from * 1000.0 / rate, got = got, peak = most });
                    }
                }
                Thread.Sleep(1);
            }
            client.Stop();
            Marshal.FinalReleaseComObject(client);
        }
        // The first piece at or after this moment that is louder than `level` (or not, with `loud` false): when it was recorded
        // and when a program had it, both counted from that moment; -1 without one.
        public static double[] First(double after, float level, bool loud) {
            lock (all) foreach (var p in all) if (p.at >= after - 0.5 && p.peak > level == loud) return new[] { p.at - after, p.got - after };
            return new[] { -1.0, -1.0 };
        }
        // "quiet", "sound" or both, of what was recorded between two moments, and the loudest of it.
        public static string Between(double from, double to, float level) {
            int loud = 0, quiet = 0;
            float most = 0;
            lock (all) foreach (var p in all) if (p.at >= from && p.at < to) { if (p.peak > level) loud++; else quiet++; most = Math.Max(most, p.peak); }
            return loud + " ms of sound, " + quiet + " of silence, loudest " + most.ToString("0.00000");
        }
    }
    // What comes of taking the device for oneself, in the format it has: 0x00000000, or 0x8889000E where that is not
    // allowed. Given back at once.
    public static string TakeAlone(string id) {
        var client = Get<IClient>(id);
        IntPtr format;
        long shared, least;
        if (client == null) return "no device";
        ((IPolicy)new PolicyClient()).GetDeviceFormat(id, 0, out format);
        client.GetDevicePeriod(out shared, out least);
        int e = client.Initialize(1, 0, shared, 0, format, IntPtr.Zero);
        Marshal.FinalReleaseComObject(client);
        return "0x" + e.ToString("X8");
    }
    static IntPtr Extensible(int rate, int container, int bits, string kind, int channels = 2) {
        IntPtr f = Marshal.AllocCoTaskMem(40);
        int align = channels * container / 8;
        Marshal.WriteInt16(f, 0, unchecked((short)0xFFFE));
        Marshal.WriteInt16(f, 2, (short)channels);
        Marshal.WriteInt32(f, 4, rate);
        Marshal.WriteInt32(f, 8, rate * align);
        Marshal.WriteInt16(f, 12, (short)align);
        Marshal.WriteInt16(f, 14, (short)container);
        Marshal.WriteInt16(f, 16, 22);
        Marshal.WriteInt16(f, 18, (short)bits);
        Marshal.WriteInt32(f, 20, channels == 1 ? 4 : 3);
        Marshal.Copy(new Guid(kind).ToByteArray(), 0, IntPtr.Add(f, 24), 16);
        return f;
    }
    // The "default format" in the properties of a device. Returns what it is afterwards.
    public static string SetFormat(string id, int rate, int bits) {
        int e = ((IPolicy)new PolicyClient()).SetDeviceFormat(id, Extensible(rate, bits == 24 ? 32 : bits, bits, "00000001-0000-0010-8000-00aa00389b71"),
                                                              Extensible(rate, 32, 32, "00000003-0000-0010-8000-00aa00389b71"));
        return (e == 0 ? "" : "0x" + e.ToString("X8") + ", ") + Format(id);
    }
    // The one its driver comes with. ResetDeviceFormat says that it has done that, and has not.
    public static string ResetFormat(string id) {
        IntPtr own;
        int e = ((IPolicy)new PolicyClient()).GetDeviceFormat(id, 1, out own);
        if (e == 0) e = ((IPolicy)new PolicyClient()).SetDeviceFormat(id, own, Extensible(Marshal.ReadInt32(own, 4), 32, 32, "00000003-0000-0010-8000-00aa00389b71", Marshal.ReadInt16(own, 2)));
        return (e == 0 ? "" : "0x" + e.ToString("X8") + ", ") + Format(id);
    }
}

// Opens files in a store app by the app's id, several at once so that they are a queue. Opening them by name asks a new
// user which app to take.
public static class Apps {
    [ComImport, Guid("2E941141-7F97-4756-BA1D-9DECDE894A3D"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
    interface IApplicationActivationManager {
        [PreserveSig] int ActivateApplication([MarshalAs(UnmanagedType.LPWStr)] string app, [MarshalAs(UnmanagedType.LPWStr)] string arguments, int options, out int pid);
        [PreserveSig] int ActivateForFile([MarshalAs(UnmanagedType.LPWStr)] string app, IntPtr items, [MarshalAs(UnmanagedType.LPWStr)] string verb, out int pid);
    }
    [ComImport, Guid("45BA127D-10A8-46EA-8AB7-56EA9078943C")] class ApplicationActivationManager { }
    [DllImport("shell32", CharSet = CharSet.Unicode)] static extern int SHParseDisplayName(string name, IntPtr context, out IntPtr item, uint ask, out uint got);
    [DllImport("shell32")] static extern int SHCreateShellItemArrayFromIDLists(int count, IntPtr[] items, out IntPtr array);
    public static int Open(string app, string[] files) {
        var items = new IntPtr[files.Length];
        uint got;
        for (int i = 0; i < files.Length; i++) Marshal.ThrowExceptionForHR(SHParseDisplayName(files[i], IntPtr.Zero, out items[i], 0, out got));
        IntPtr array;
        int pid;
        Marshal.ThrowExceptionForHR(SHCreateShellItemArrayFromIDLists(items.Length, items, out array));
        Marshal.ThrowExceptionForHR(((IApplicationActivationManager)new ApplicationActivationManager()).ActivateForFile(app, array, "open", out pid));
        return pid;
    }
}

// What is in a file that SoundHUD saved: 24 bit, 48 kHz, two channels.
public static class Wav {
    public static double Seconds(string path) { return (new System.IO.FileInfo(path).Length - 44) / 6.0 / 48000; }
    // The level of a sine of this frequency in dBFS, the loudest tenth of a second of the last `seconds`.
    public static double Level(string path, double hz, double seconds) {
        byte[] b = System.IO.File.ReadAllBytes(path);
        int data = 12;
        while (System.Text.Encoding.ASCII.GetString(b, data, 4) != "data") data += 8 + BitConverter.ToInt32(b, data + 4);
        data += 8;
        int frames = (b.Length - data) / 6, piece = 4800;
        double most = 0;
        for (int from = Math.Max(0, frames - (int)(seconds * 48000)); from + piece <= frames; from += piece) {
            double re = 0, im = 0;
            for (int i = 0; i < piece; i++) {
                int at = data + (from + i) * 6;
                double v = ((b[at] << 8 | b[at + 1] << 16 | b[at + 2] << 24) >> 8) / 8388608.0, a = 2 * Math.PI * hz * i / 48000;
                re += v * Math.Cos(a);
                im += v * Math.Sin(a);
            }
            most = Math.Max(most, 2 * Math.Sqrt(re * re + im * im) / piece);
        }
        return most > 0 ? 20 * Math.Log10(most) : -200;
    }
}
