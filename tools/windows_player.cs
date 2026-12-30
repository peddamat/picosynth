// Plays raw S16 stereo, 48 kHz, from standard input on the default Windows output. tools/play_on_windows.py starts it.
// Writes one byte to standard output for each block of 10 ms that it can take. So the sound card sets the pace, and no
// more than that number of blocks is on its way. Built by the PowerShell that comes with Windows: C# 5 only.
using System;
using System.IO;
using System.Runtime.InteropServices;
using System.Threading;

[ComImport, Guid("BCDE0395-E52F-467C-8E3D-C4579291692E")] class DeviceEnumerator { }

[ComImport, Guid("A95664D2-9614-4F35-A746-DE8DB63617E6"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
interface IDeviceEnumerator {
    [PreserveSig] int EnumAudioEndpoints(int flow, int mask, out IntPtr devices);
    [PreserveSig] int GetDefaultAudioEndpoint(int flow, int role, out IDevice device);
}

[ComImport, Guid("D666063F-1587-4E43-81F1-B948E807363F"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
interface IDevice {
    [PreserveSig] int Activate(ref Guid id, int context, IntPtr p, [MarshalAs(UnmanagedType.IUnknown)] out object o);
    [PreserveSig] int OpenPropertyStore(int access, out IntPtr store);
    [PreserveSig] int GetId([MarshalAs(UnmanagedType.LPWStr)] out string id);
}

[StructLayout(LayoutKind.Sequential)] struct ClientProperties { public int size, offload, category, options; }

// IAudioClient2, with the methods of IAudioClient first
[ComImport, Guid("726778CD-F60A-4eda-82DE-E47610CD78AA"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
interface IClient {
    [PreserveSig] int Initialize(int mode, uint flags, long buffer, long period, IntPtr format, IntPtr session);
    [PreserveSig] int GetBufferSize(out uint frames);
    [PreserveSig] int GetStreamLatency(out long latency);
    [PreserveSig] int GetCurrentPadding(out uint frames);
    [PreserveSig] int IsFormatSupported(int mode, IntPtr format, out IntPtr closest);
    [PreserveSig] int GetMixFormat(out IntPtr format);
    [PreserveSig] int GetDevicePeriod(out long normal, out long shortest);
    [PreserveSig] int Start();
    [PreserveSig] int Stop();
    [PreserveSig] int Reset();
    [PreserveSig] int SetEventHandle(IntPtr handle);
    [PreserveSig] int GetService(ref Guid id, [MarshalAs(UnmanagedType.IUnknown)] out object o);
    [PreserveSig] int IsOffloadCapable(int category, out int capable);
    [PreserveSig] int SetClientProperties(ref ClientProperties p);
}

[ComImport, Guid("F294ACFC-3146-4483-A7BF-ADDCA7C260E2"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
interface IRender {
    [PreserveSig] int GetBuffer(uint frames, out IntPtr data);
    [PreserveSig] int ReleaseBuffer(uint frames, uint flags);
}

public static class WasapiPlayer {
    [DllImport("avrt.dll", CharSet = CharSet.Unicode)]
    static extern IntPtr AvSetMmThreadCharacteristics(string task, ref uint index);

    static void Check(int hr, string what) { if (hr < 0) throw new Exception(what + " 0x" + hr.ToString("X8")); }

    static IDevice Default() {
        IDevice device;
        Check(((IDeviceEnumerator)new DeviceEnumerator()).GetDefaultAudioEndpoint(0, 0, out device), "endpoint");
        return device;
    }

    static string Id(IDevice device) {
        string id;
        Check(device.GetId(out id), "id");
        return id;
    }

    static IClient Open(IDevice device, bool raw, IntPtr format) {
        object o;
        Guid id = typeof(IClient).GUID;
        Check(device.Activate(ref id, 23, IntPtr.Zero, out o), "activate");
        var client = (IClient)o;
        if (raw) {  // without the sound effects of the PC, which change the level and the sound
            var p = new ClientProperties { size = 16, options = 1 };
            if (client.SetClientProperties(ref p) < 0) return null;
        }
        // Signals an event when the card wants sound, and Windows converts to the format of its mix.
        int hr = client.Initialize(0, 0x40000u | 0x80000000u | 0x08000000u, 1000000, 0, format, IntPtr.Zero);
        if (hr < 0 && raw) return null;
        Check(hr, "initialize");
        return client;
    }

    public static void Run(int blocks, int inDevice, bool effects) {
        const int frames = 480, bytes = frames * 4;
        IntPtr format = Marshal.AllocHGlobal(18);
        Marshal.WriteInt16(format, 0, 1); Marshal.WriteInt16(format, 2, 2);
        Marshal.WriteInt32(format, 4, 48000); Marshal.WriteInt32(format, 8, 192000);
        Marshal.WriteInt16(format, 12, 4); Marshal.WriteInt16(format, 14, 16); Marshal.WriteInt16(format, 16, 0);

        IDevice device = Default();
        string playsOn = Id(device);
        IClient client = effects ? null : Open(device, true, format);
        bool raw = client != null;
        if (!raw) client = Open(device, false, format);
        var wanted = new AutoResetEvent(false);
        Check(client.SetEventHandle(wanted.SafeWaitHandle.DangerousGetHandle()), "event");
        object o;
        Guid id = typeof(IRender).GUID;
        Check(client.GetService(ref id, out o), "service");
        var render = (IRender)o;
        uint index = 0;
        AvSetMmThreadCharacteristics("Pro Audio", ref index);

        Stream input = Console.OpenStandardInput(), output = Console.OpenStandardOutput();
        output.Write(new byte[blocks], 0, blocks);
        output.Flush();
        var block = new byte[bytes];
        int holes = 0, written = 0;
        for (;;) {
            for (int got = 0; got < bytes; ) {
                int n = input.Read(block, got, bytes - got);
                if (n <= 0) {
                    Thread.Sleep(inDevice * 10 + 50);
                    client.Stop();
                    Console.Error.WriteLine("player: " + written + " blocks, " + holes + " holes" +
                                            (raw ? ", without effects" : ", with effects"));
                    return;
                }
                got += n;
            }
            // Windows goes on playing on the old device when the default changes, so ask once a second.
            if (written % 100 == 99 && Id(Default()) != playsOn) {
                client.Stop();
                Console.Error.WriteLine("player: the default output changed");
                return;
            }
            uint queued;
            for (;;) {
                Check(client.GetCurrentPadding(out queued), "padding");
                if (queued + frames <= inDevice * frames) break;
                wanted.WaitOne(100);
            }
            if (written > inDevice && queued == 0) Console.Error.WriteLine("player: hole " + ++holes);
            IntPtr data;
            Check(render.GetBuffer(frames, out data), "buffer");
            Marshal.Copy(block, 0, data, bytes);
            Check(render.ReleaseBuffer(frames, 0), "release");
            if (++written == inDevice) Check(client.Start(), "start");
            output.WriteByte(1);
            output.Flush();
        }
    }
}
