using System;
using System.Runtime.InteropServices;
using Microsoft.Win32.SafeHandles;

namespace Eco
{
    [StructLayout(LayoutKind.Sequential)]
    public struct LandscapeInfo
    {
        public ulong Revision, Day, CellCount, Water, Carbon, Nitrogen;
    }

    [StructLayout(LayoutKind.Sequential)]
    public struct LandscapeCell
    {
        public int X, Y, Elevation, TemperatureOffset;
        public uint RainFactor, Permeability, Fire, FireCount;
        public ulong SurfaceCapacity, GroundwaterCapacity, Surface, Groundwater, Snow, MineralN, LitterC, LitterN, LastBurn;
        public uint CohortCount, SeedCount;
    }

    public sealed class LandscapeWorld : SafeHandleZeroOrMinusOneIsInvalid
    {
        private const int MaxFrame = 256 * 1024 * 1024 + 24;
        private const int MaxJournal = 4 * 1024 * 1024 + 24;
        private LandscapeWorld(IntPtr ptr) : base(true) { SetHandle(ptr); }
        protected override bool ReleaseHandle() { LandscapeNative.eco_land_destroy(handle); return true; }

        private static void Check(int status)
        {
            if (status != 0)
                throw new InvalidOperationException(Marshal.PtrToStringAnsi(LandscapeNative.eco_land_error()) ?? "Landscape native failure");
        }

        public static LandscapeWorld Load(byte[] frame)
        {
            if (frame == null || frame.Length < 24 || frame.Length > MaxFrame)
                throw new ArgumentException("Invalid frame size", nameof(frame));
            if (LandscapeNative.eco_land_abi() != 1)
                throw new NotSupportedException("Incompatible landscape ABI");
            Check(LandscapeNative.eco_land_load(frame, (ulong)frame.Length, out IntPtr ptr));
            return new LandscapeWorld(ptr);
        }

        public LandscapeInfo Info()
        {
            Check(LandscapeNative.eco_land_get_info(this, out LandscapeInfo result));
            return result;
        }

        private ulong Revision()
        {
            Check(LandscapeNative.eco_land_get_clock(this, out ulong revision, out _, out _));
            return revision;
        }

        public void Step(uint workers = 1)
        {
            if (workers == 0 || workers > 64) throw new ArgumentOutOfRangeException(nameof(workers));
            Check(LandscapeNative.eco_land_step(this, Revision(), workers));
        }

        public void Replay(byte[] journal, uint workers = 1)
        {
            if (journal == null || journal.Length < 24 || journal.Length > MaxJournal)
                throw new ArgumentException("Invalid journal size", nameof(journal));
            if (workers == 0 || workers > 64) throw new ArgumentOutOfRangeException(nameof(workers));
            Check(LandscapeNative.eco_land_replay(this, Revision(), journal, (ulong)journal.Length, workers));
        }

        public LandscapeCell[] ReadCells(ulong revision, ulong offset, int capacity)
        {
            if (capacity < 1 || capacity > 65536) throw new ArgumentOutOfRangeException(nameof(capacity));
            var cells = new LandscapeCell[capacity];
            Check(LandscapeNative.eco_land_read_cells(this, revision, offset, cells, (ulong)capacity, out ulong count));
            if (count > (ulong)capacity) throw new InvalidOperationException("Invalid native page length");
            if ((int)count != capacity) Array.Resize(ref cells, (int)count);
            return cells;
        }

        public byte[] Save()
        {
            ulong revision = Revision();
            Check(LandscapeNative.eco_land_save_size(this, revision, IntPtr.Zero, 0, out ulong size));
            if (size < 24 || size > MaxFrame) throw new InvalidOperationException("Invalid native frame length");
            var buffer = new byte[(int)size];
            Check(LandscapeNative.eco_land_save_bytes(this, revision, buffer, size, out ulong written));
            if (written != size) throw new InvalidOperationException("Native frame length changed");
            return buffer;
        }
    }

    internal static class LandscapeNative
    {
        private const string Library = "eco_native";
        [DllImport(Library, CallingConvention = CallingConvention.Cdecl)] internal static extern uint eco_land_abi();
        [DllImport(Library, CallingConvention = CallingConvention.Cdecl)] internal static extern IntPtr eco_land_error();
        [DllImport(Library, CallingConvention = CallingConvention.Cdecl)] internal static extern void eco_land_destroy(IntPtr handle);
        [DllImport(Library, CallingConvention = CallingConvention.Cdecl)] internal static extern int eco_land_load(byte[] frame, ulong size, out IntPtr handle);
        [DllImport(Library, CallingConvention = CallingConvention.Cdecl)] internal static extern int eco_land_get_clock(LandscapeWorld handle, out ulong revision, out ulong day, out ulong cells);
        [DllImport(Library, CallingConvention = CallingConvention.Cdecl)] internal static extern int eco_land_get_info(LandscapeWorld handle, out LandscapeInfo info);
        [DllImport(Library, CallingConvention = CallingConvention.Cdecl)] internal static extern int eco_land_step(LandscapeWorld handle, ulong revision, uint workers);
        [DllImport(Library, CallingConvention = CallingConvention.Cdecl)] internal static extern int eco_land_replay(LandscapeWorld handle, ulong revision, byte[] journal, ulong size, uint workers);
        [DllImport(Library, CallingConvention = CallingConvention.Cdecl)] internal static extern int eco_land_read_cells(LandscapeWorld handle, ulong revision, ulong offset, [Out] LandscapeCell[] cells, ulong capacity, out ulong written);
        [DllImport(Library, EntryPoint = "eco_land_save", CallingConvention = CallingConvention.Cdecl)] internal static extern int eco_land_save_size(LandscapeWorld handle, ulong revision, IntPtr buffer, ulong capacity, out ulong size);
        [DllImport(Library, EntryPoint = "eco_land_save", CallingConvention = CallingConvention.Cdecl)] internal static extern int eco_land_save_bytes(LandscapeWorld handle, ulong revision, [Out] byte[] buffer, ulong capacity, out ulong size);
    }
}
