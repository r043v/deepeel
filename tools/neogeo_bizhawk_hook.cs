// read-only bridge to the MAME Lua runtime inside the pinned BizHawk arcade core
using System;
using System.IO;
using System.Reflection;
using System.Runtime.InteropServices;
using BizHawk.Client.Common;
using BizHawk.Client.EmuHawk;
using BizHawk.Emulation.Common;
using BizHawk.Emulation.Cores.Arcades.MAME;

[ExternalTool("deepeel Neo Geo capture")]
public sealed class NeoGeoCapture : ToolFormBase, IExternalToolForm
{
    protected override string WindowTitleStatic => "deepeel Neo Geo capture";

    [RequiredService]
    private IEmulator Emulator { get; set; }
    [RequiredService]
    private IMemoryDomains Memory { get; set; }

    private readonly string root = Environment.GetEnvironmentVariable("DP_NG_REF_WORK");
    private readonly string script = Environment.GetEnvironmentVariable("DP_NG_MAME_SCRIPT");
    private readonly int first = int.Parse(Environment.GetEnvironmentVariable("DP_NG_FIRST"));
    private readonly int last = int.Parse(Environment.GetEnvironmentVariable("DP_NG_LAST"));
    private readonly bool trace = Environment.GetEnvironmentVariable("DP_NG_MMIO") == "1";
    private LibMAME core;
    private int captured;

    private byte[] Read(string command)
    {
        Memory.SystemBus.Enter();
        try
        {
            int length;
            IntPtr pointer = core.mame_lua_get_string(command, out length);
            if (pointer == IntPtr.Zero || length <= 0)
                throw new InvalidDataException("MAME returned no Neo Geo capture");
            try
            {
                var bytes = new byte[length];
                Marshal.Copy(pointer, bytes, 0, length);
                return bytes;
            }
            finally { core.mame_lua_free_string(pointer); }
        }
        finally { Memory.SystemBus.Exit(); }
    }

    private void Initialize()
    {
        if (core != null) return;
        var settings = ((MAME)Emulator).GetSyncSettings();
        // generic: any Neo Geo set, fixed RTC; the movie's `[<driver>] bios` key is optional (absent = MAME default "euro")
        string bios = null;
        if (settings.DriverSettings != null) {
            foreach (var pair in settings.DriverSettings) {
                if (pair.Key.EndsWith("] bios")) { bios = pair.Value; break; }
            }
        }
        if (settings.RTCSettings.UseRealTime ||
            settings.RTCSettings.InitialTime != new DateTime(2010, 1, 1))
            throw new InvalidDataException("Expected a fixed RTC 2010-01-01");
        var field = typeof(MAME).GetField("_core", BindingFlags.Instance | BindingFlags.NonPublic);
        core = (LibMAME)field.GetValue(Emulator);
        File.WriteAllBytes(Path.Combine(root, "mame-items.txt"), Read("local trace = " + (trace ? "true" : "false") + "\n" + File.ReadAllText(script)));
    }

    private void Fail(Exception error)
    {
        File.WriteAllText(Path.Combine(root, "hook-error"), error.ToString());
        Close();
    }

    protected override void FastUpdateBefore() { UpdateBefore(); }

    protected override void UpdateBefore()
    {
        if (!trace || core != null || Emulator.Frame + 1 < first ||
            Emulator.Frame >= last) return;
        try { Initialize(); }
        catch (Exception error) { Fail(error); }
    }

    // the finished frame straight from the core's video buffer: u32 width, u32 height, then BGRA bytes (alpha forced opaque).
    // Replaces client.screenshot, whose PNG encode + decode cost ~5 ms per frame.
    private byte[] screen;
    private byte[] GrabScreen()
    {
        IVideoProvider video = Emulator.AsVideoProvider();
        int[] pixels = video.GetVideoBuffer();
        int count = video.BufferWidth * video.BufferHeight;
        if (screen == null || screen.Length != 8 + count * 4) screen = new byte[8 + count * 4];
        BitConverter.GetBytes(video.BufferWidth).CopyTo(screen, 0);
        BitConverter.GetBytes(video.BufferHeight).CopyTo(screen, 4);
        Buffer.BlockCopy(pixels, 0, screen, 8, count * 4);
        for (int i = 8 + 3; i < screen.Length; i += 4) screen[i] = 0xFF;
        return screen;
    }

    // frames travel through a named pipe (DEEPEEL_REF_PIPE) read by `deepeel desync ingest` (src/core/refpipe.h, wire format DRP1):
    // no per-frame file, the reader's pace is the back-pressure.  The picture goes in as one more block, "image".
    private Stream pipe;
    private void Send(int frame, byte[] mame, byte[] picture)
    {
        if (pipe == null)
        {
            pipe = new FileStream(Environment.GetEnvironmentVariable("DEEPEEL_REF_PIPE"), FileMode.Open, FileAccess.Write, FileShare.None, 1 << 16);
            pipe.Write(new byte[] { (byte)'D', (byte)'R', (byte)'P', (byte)'1' }, 0, 4);
        }
        // the picture is the reserved "@screen" block: u16 width, u16 height, BGRA pixels (picture = u32 width, u32 height, pixels)
        int pixels = picture.Length - 8;
        int count = mame[0] | mame[1] << 8;
        var record = new byte[mame.Length + 1 + 7 + 4 + 4 + pixels];
        Buffer.BlockCopy(mame, 0, record, 0, mame.Length);
        record[0] = (byte)((count + 1) & 0xFF); record[1] = (byte)((count + 1) >> 8);
        int at = mame.Length;
        record[at++] = 7;
        foreach (char c in "@screen") record[at++] = (byte)c;
        BitConverter.GetBytes(pixels + 4).CopyTo(record, at); at += 4;
        record[at++] = picture[0]; record[at++] = picture[1]; record[at++] = picture[4]; record[at++] = picture[5];
        Buffer.BlockCopy(picture, 8, record, at, pixels);
        var head = new byte[8];
        BitConverter.GetBytes(frame).CopyTo(head, 0);
        BitConverter.GetBytes(record.Length).CopyTo(head, 4);
        pipe.Write(head, 0, 8);
        pipe.Write(record, 0, record.Length);
        pipe.Flush();
    }

    protected override void FastUpdateAfter() { UpdateAfter(); }

    protected override void UpdateAfter()
    {
        int frame = Emulator.Frame;
        if (frame < first || frame > last || frame == captured) return;
        try
        {
            Initialize();
            byte[] picture = GrabScreen();
            Send(frame, Read("return dp_ng_capture()"), picture);
            captured = frame;
        }
        catch (Exception error)
        {
            Fail(error);
        }
    }
}
