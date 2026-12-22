// A program that fills the screen, to stand for what is behind the overlay in the checks in a virtual machine:
//
//   <name>.exe --text <file>
//
// It shows one of these, and another one when it is sent WM_APP with its number, also while something lies over it:
//   0  a white page full of black text      1  black      2  a colourful picture      3  white
//
// To the file it writes, each with the time, the messages by which Windows says that a setting or a colour has changed, so
// that a check can tell what a program is told when. desk.ps1 compiles it. C# 5.
using System;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;
using System.Windows.Forms;

class Page : Form {
    [DllImport("user32")] static extern bool SetProcessDpiAwarenessContext(IntPtr c);
    readonly string file;
    int kind;
    Page(string file) {
        this.file = file;
        Text = "Page";
        FormBorderStyle = FormBorderStyle.None;
        StartPosition = FormStartPosition.Manual;
        Bounds = Screen.PrimaryScreen.Bounds;
        SetStyle(ControlStyles.AllPaintingInWmPaint | ControlStyles.UserPaint | ControlStyles.OptimizedDoubleBuffer | ControlStyles.ResizeRedraw, true);
        Shown += delegate { Say("shown"); };
    }
    void Say(string what) { if (file != null) File.AppendAllText(file, DateTime.Now.ToString("HH:mm:ss.fff") + " " + what + "\r\n"); }

    // The same words each time, and no two lines alike.
    static readonly string[] kWords = ("the quick brown fox jumps over a lazy dog while seven sound engineers measure how much of every page can still be read " +
        "behind something that lies on it and whether anybody would rather look at the text or at the panel in front of it").Split(' ');
    static void PaintText(Graphics g, Size size) {
        g.Clear(Color.White);
        g.TextRenderingHint = System.Drawing.Text.TextRenderingHint.AntiAliasGridFit;
        using (var small = new Font("Segoe UI", 15, GraphicsUnit.Pixel))
        using (var large = new Font("Segoe UI", 34, FontStyle.Bold, GraphicsUnit.Pixel)) {
            int word = 0, line = 0;
            for (int y = 6; y < size.Height; ++line) {
                bool heading = line % 14 == 0;
                var text = new StringBuilder();
                for (int n = heading ? 24 : 60; n > 0; --n) text.Append(kWords[word++ * 7 % kWords.Length]).Append(' ');
                g.DrawString(text.ToString(), heading ? large : small, Brushes.Black, -4, y, StringFormat.GenericTypographic);
                y += heading ? 50 : 21;
            }
        }
    }
    static void PaintPicture(Graphics g, Size size) {
        g.SmoothingMode = SmoothingMode.AntiAlias;
        var all = new Rectangle(Point.Empty, size);
        using (var sky = new LinearGradientBrush(all, Color.FromArgb(20, 90, 220), Color.FromArgb(255, 150, 40), 60f)) g.FillRectangle(sky, all);
        Color[] colours = { Color.FromArgb(255, 220, 0), Color.FromArgb(230, 20, 60), Color.FromArgb(0, 190, 120), Color.White, Color.FromArgb(120, 40, 200), Color.FromArgb(0, 210, 255) };
        for (int i = 0; i < 40; ++i) {
            int d = 60 + i * 53 % 260;
            using (var brush = new SolidBrush(colours[i % colours.Length])) g.FillEllipse(brush, i * 397 % size.Width - d / 2, i * 211 % size.Height - d / 2, d, d);
        }
    }
    protected override void OnPaint(PaintEventArgs e) {
        if (kind == 0) PaintText(e.Graphics, ClientSize);
        else if (kind == 2) PaintPicture(e.Graphics, ClientSize);
        else e.Graphics.Clear(kind == 1 ? Color.Black : Color.White);
    }
    protected override void WndProc(ref Message m) {
        switch (m.Msg) {
        case 0x8000: kind = m.WParam.ToInt32(); Bounds = Screen.PrimaryScreen.Bounds; Invalidate(); Say("page " + kind); return;
        case 0x001A: Say("WM_SETTINGCHANGE " + m.WParam + " '" + (m.LParam == IntPtr.Zero ? "" : Marshal.PtrToStringUni(m.LParam)) + "'"); break;
        case 0x0015: Say("WM_SYSCOLORCHANGE"); break;
        case 0x0218: Say("WM_POWERBROADCAST " + m.WParam); break;
        case 0x031A: Say("WM_THEMECHANGED"); break;
        case 0x031E: Say("WM_DWMCOMPOSITIONCHANGED"); break;
        case 0x0320: Say("WM_DWMCOLORIZATIONCOLORCHANGED"); break;
        }
        base.WndProc(ref m);
    }
    [STAThread] static void Main(string[] all) {
        SetProcessDpiAwarenessContext((IntPtr)(-4));
        int i = Array.IndexOf(all, "--text");
        Application.Run(new Page(i >= 0 && i + 1 < all.Length ? all[i + 1] : null));
    }
}
