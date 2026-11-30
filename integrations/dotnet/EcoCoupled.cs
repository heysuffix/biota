using System;
using System.Runtime.InteropServices;
using Microsoft.Win32.SafeHandles;

namespace Eco
{
    [StructLayout(LayoutKind.Sequential)]
    public struct CoupledCoord
    {
        public int X, Y;
        public CoupledCoord(int x, int y) { X = x; Y = y; }
    }

    [StructLayout(LayoutKind.Sequential)]
    public struct CoupledHandle
    {
        public uint Slot, Generation;
    }

    [StructLayout(LayoutKind.Sequential)]
    public struct CoupledInfo
    {
        public ulong Revision, Day, Cells, Individuals, Aggregated, Water, Carbon, Nitrogen;
        public ulong StoredChunks, ResidentChunks;
        public uint Mode, PagedWater, PagedFauna, Reserved;
    }

    [StructLayout(LayoutKind.Sequential)]
    public struct CoupledCommand
    {
        public uint Kind;
        public int X, Y;
        public uint Species;
        public ulong Carbon, Nitrogen;
    }

    [StructLayout(LayoutKind.Sequential)]
    public struct CoupledSpecies
    {
        public uint Id, Prey;
        public ulong Food, Metabolism, Thirst, BodyCapacity, Offspring;
        public uint Maturity, Lifespan, Breeding, Mutation, BrowseMask, Assimilation, Social;
        public uint GestationDays, JuvenileFood, JuvenileMetabolism, MemoryDays;
    }

    [StructLayout(LayoutKind.Sequential)]
    public struct CoupledStrain
    {
        public uint Id, Transmission, Recovery, ImmunityDays, Virulence, Shedding, Decay, Environmental;
    }

    [StructLayout(LayoutKind.Sequential)]
    public struct CoupledAnimal
    {
        public long X, Y;
        public ulong Carbon, Nitrogen, Energy;
        public CoupledHandle Mother, Father;
        public uint Species, Age, Female;
        public ushort A0, A1, A2, A3, A4, A5, A6, A7, A8, A9, A10, A11;
    }

    [StructLayout(LayoutKind.Sequential)]
    public struct CoupledIndividual
    {
        public CoupledHandle Handle;
        public CoupledAnimal Animal;
    }

    [StructLayout(LayoutKind.Sequential)]
    public struct CoupledWater
    {
        public ulong Capacity, Water, Oxygen, MineralN, ProducerC, ProducerN, GrazerC, GrazerN;
        public ulong PredatorC, PredatorN, DetritusC, DetritusN;
        public uint Production, Grazing, Hunting, Respiration, Aeration;
    }

    [StructLayout(LayoutKind.Sequential)]
    public struct CoupledFlux
    {
        public ulong Precipitation, Evaporation, Transpiration, Overflow, FireWater, Assimilation, Respiration, Combustion, NitrogenEmission;
        public ulong AquaticCarbonIn, AquaticCarbonOut, AquaticWaterOut, AquaticNitrogenOut, OxygenIn, OxygenOut;
        public ulong Drinking, AnimalRespiration, Births, Deaths, Predation, NewInfections, Groups, Fissions, Fusions;
    }

    [StructLayout(LayoutKind.Sequential)]
    public struct CoupledAudit
    {
        public uint Population, Distribution, AnimalCarbon, AnimalNitrogen, AnimalEnergy;
        public uint LandWater, LandCarbon, LandNitrogen, AquaticWater, AquaticCarbon, AquaticNitrogen, AquaticOxygen;
        public uint FirstExceededDay, CandidateFailed, Accepted;
    }

    public sealed class CoupledWorld : SafeHandleZeroOrMinusOneIsInvalid
    {
        private const int MaxFrame = 256 * 1024 * 1024 + 24;
        private const int MaxJournal = 4 * 1024 * 1024 + 24;
        private CoupledWorld(IntPtr ptr) : base(true) { SetHandle(ptr); }
        protected override bool ReleaseHandle() { CoupledNative.eco_sim_destroy(handle); return true; }
        private static void Check(int status)
        {
            if (status != 0) throw new InvalidOperationException(Marshal.PtrToStringAnsi(CoupledNative.eco_sim_error()) ?? "Coupled native failure");
        }
        private static void Abi()
        {
            if (CoupledNative.eco_sim_abi() != 1) throw new NotSupportedException("Incompatible coupled ABI");
        }
        private static void Frame(byte[] data, int max)
        {
            if (data == null || data.Length < 24 || data.Length > max) throw new ArgumentException("Frame size limit", nameof(data));
        }
        private static void Workers(uint n)
        {
            if (n < 1 || n > 64) throw new ArgumentOutOfRangeException(nameof(n));
        }
        private static string LocalPath(string path)
        {
            if (string.IsNullOrWhiteSpace(path) || path.IndexOf('\0') >= 0) throw new ArgumentException("Invalid local path");
            return System.IO.Path.GetFullPath(path);
        }
        public static CoupledWorld Load(byte[] data)
        {
            Abi(); Frame(data, MaxFrame);
            Check(CoupledNative.eco_sim_load(data, (ulong)data.Length, out var ptr));
            return new CoupledWorld(ptr);
        }
        public static CoupledWorld FromLand(byte[] data, ulong capacity = 4096)
        {
            Abi(); Frame(data, MaxFrame);
            Check(CoupledNative.eco_sim_from_land(data, (ulong)data.Length, capacity, out var ptr));
            return new CoupledWorld(ptr);
        }
        public static CoupledWorld FromLandAtlas(byte[] data, string scratch, ulong capacity = 4096)
        {
            Abi(); Frame(data, MaxFrame);
            Check(CoupledNative.eco_sim_atlas_from_land(data, (ulong)data.Length, capacity, LocalPath(scratch), out var ptr));
            return new CoupledWorld(ptr);
        }
        public static CoupledWorld OpenCatalog(string directory, string scratch, bool pagedWater = true, uint faunaCache = 8)
        {
            Abi();
            Check(CoupledNative.eco_sim_open_catalog(LocalPath(directory), LocalPath(scratch), pagedWater ? 1u : 0u, faunaCache, out var ptr));
            return new CoupledWorld(ptr);
        }
        public CoupledInfo Info()
        {
            Check(CoupledNative.eco_sim_get_info(this, out var value)); return value;
        }
        public ulong Revision()
        {
            Check(CoupledNative.eco_sim_get_clock(this, out var revision, out _, out _, out _)); return revision;
        }
        public ulong Digest()
        {
            Check(CoupledNative.eco_sim_digest(this, Revision(), out var value)); return value;
        }
        public void Step(uint workers = 1)
        {
            Workers(workers); Check(CoupledNative.eco_sim_step(this, Revision(), workers));
        }
        public void Replay(byte[] journal, uint workers = 1)
        {
            Frame(journal, MaxJournal); Workers(workers);
            Check(CoupledNative.eco_sim_replay(this, Revision(), journal, (ulong)journal.Length, workers));
        }
        public void Apply(CoupledCommand[] commands)
        {
            if (commands == null || commands.Length < 1 || commands.Length > 65536) throw new ArgumentException("Command batch limit");
            Check(CoupledNative.eco_sim_apply_land(this, Revision(), commands, (ulong)commands.Length));
        }
        public LandscapeCell?[] ReadCells(ulong revision, CoupledCoord[] coordinates)
        {
            if (coordinates == null || coordinates.Length > 4096) throw new ArgumentException("Coordinate page limit");
            var values = new LandscapeCell[coordinates.Length];
            var present = new byte[coordinates.Length];
            Check(CoupledNative.eco_sim_read_cells(this, revision, coordinates, (ulong)coordinates.Length, values, present));
            var result = new LandscapeCell?[coordinates.Length];
            for (int i = 0; i < values.Length; ++i) if (present[i] != 0) result[i] = values[i];
            return result;
        }
        public CoupledIndividual[] ReadAnimals(ulong revision, ulong offset, int capacity = 256)
        {
            if (capacity < 1 || capacity > 4096) throw new ArgumentOutOfRangeException(nameof(capacity));
            var result = new CoupledIndividual[capacity];
            Check(CoupledNative.eco_sim_read_animals(this, revision, offset, result, (ulong)capacity, out var written));
            if (written > (ulong)capacity) throw new InvalidOperationException("Invalid native page size");
            Array.Resize(ref result, (int)written); return result;
        }
        public CoupledAnimal ReadAnimal(ulong revision, CoupledHandle handle)
        {
            Check(CoupledNative.eco_sim_read_animal(this, revision, handle, out var value)); return value;
        }
        public CoupledWater ReadWater(ulong revision, uint id)
        {
            Check(CoupledNative.eco_sim_read_water(this, revision, id, out var value)); return value;
        }
        public CoupledFlux Flux()
        {
            Check(CoupledNative.eco_sim_read_flux(this, Revision(), out var value)); return value;
        }
        public static CoupledSpecies DefaultSpecies() { Abi(); Check(CoupledNative.eco_sim_default_species(out var value)); return value; }
        public static CoupledStrain DefaultStrain() { Abi(); Check(CoupledNative.eco_sim_default_strain(out var value)); return value; }
        public static CoupledAnimal DefaultAnimal() { Abi(); Check(CoupledNative.eco_sim_default_animal(out var value)); return value; }
        public static CoupledWater DefaultWater() { Abi(); Check(CoupledNative.eco_sim_default_water(out var value)); return value; }
        public void Register(CoupledSpecies value) { Check(CoupledNative.eco_sim_register_species(this, Revision(), ref value)); }
        public void Register(CoupledStrain value) { Check(CoupledNative.eco_sim_register_strain(this, Revision(), ref value)); }
        public CoupledHandle Spawn(CoupledAnimal value) { Check(CoupledNative.eco_sim_spawn(this, Revision(), ref value, out var id)); return id; }
        public void Infect(CoupledHandle handle, uint strain) { Check(CoupledNative.eco_sim_infect(this, Revision(), handle, strain)); }
        public void AddWater(uint id, CoupledWater value) { Check(CoupledNative.eco_sim_add_water(this, Revision(), id, ref value)); }
        public void ConnectWater(uint source, uint target, uint fraction) { Check(CoupledNative.eco_sim_connect_water(this, Revision(), source, target, fraction)); }
        public void WaterPort(CoupledCoord cell, uint body, uint fraction) { Check(CoupledNative.eco_sim_water_port(this, Revision(), cell, body, fraction)); }
        public void Barrier(CoupledCoord cell, uint cost) { Check(CoupledNative.eco_sim_barrier(this, Revision(), cell, cost)); }
        public void Route(uint species, CoupledCoord summer, CoupledCoord winter) { Check(CoupledNative.eco_sim_route(this, Revision(), species, summer, winter)); }
        public void Focus(CoupledCoord[] points, ulong residentBudget)
        {
            if (points == null || points.Length > 64) throw new ArgumentException("Focus limit");
            Check(CoupledNative.eco_sim_focus(this, Revision(), points, (ulong)points.Length, residentBudget));
        }
        public void PageWater(bool enabled) { Check(CoupledNative.eco_sim_page_water(this, Revision(), enabled ? 1u : 0u)); }
        public void PageFauna(bool enabled, uint pages = 8) { Check(CoupledNative.eco_sim_page_fauna(this, Revision(), enabled ? 1u : 0u, pages)); }
        public (uint Remaining, uint Immune) ReadInfection(ulong revision, CoupledHandle handle, uint strain)
        {
            Check(CoupledNative.eco_sim_read_infection(this, revision, handle, strain, out var remaining, out var immune));
            return (remaining, immune);
        }
        public CoupledAudit FocusCohorts(CoupledCoord[] points, uint radius, uint minimumGroup, uint days, uint tolerancePermille, uint workers = 1)
        {
            if (points == null || points.Length < 1 || points.Length > 64) throw new ArgumentException("Cohort focus limit");
            Workers(workers);
            Check(CoupledNative.eco_sim_focus_cohorts(this, Revision(), points, (ulong)points.Length, radius, minimumGroup, days, tolerancePermille, workers, out var value));
            return value;
        }
        public void Promote() { Check(CoupledNative.eco_sim_promote(this, Revision())); }
        public byte[] Save()
        {
            var revision = Revision();
            Check(CoupledNative.SaveSize(this, revision, IntPtr.Zero, 0, out var size));
            if (size < 24 || size > MaxFrame) throw new InvalidOperationException("Native frame size limit");
            var data = new byte[(int)size];
            Check(CoupledNative.SaveBytes(this, revision, data, size, out var written));
            if (written != size) throw new InvalidOperationException("Native frame size changed");
            return data;
        }
        public void SaveCatalog(string path, bool paged = true)
        {
            Check(CoupledNative.eco_sim_save_catalog(this, Revision(), LocalPath(path), paged ? 1u : 0u));
        }
    }

    internal static class CoupledNative
    {
        private const string Library = "eco_native";
        private const CallingConvention Cdecl = CallingConvention.Cdecl;
        [DllImport(Library, CallingConvention = Cdecl)] internal static extern uint eco_sim_abi();
        [DllImport(Library, CallingConvention = Cdecl)] internal static extern IntPtr eco_sim_error();
        [DllImport(Library, CallingConvention = Cdecl)] internal static extern void eco_sim_destroy(IntPtr ptr);
        [DllImport(Library, CallingConvention = Cdecl)] internal static extern int eco_sim_load(byte[] data, ulong size, out IntPtr ptr);
        [DllImport(Library, CallingConvention = Cdecl)] internal static extern int eco_sim_from_land(byte[] data, ulong size, ulong capacity, out IntPtr ptr);
        [DllImport(Library, CallingConvention = Cdecl)] internal static extern int eco_sim_atlas_from_land(byte[] data, ulong size, ulong capacity, [MarshalAs(UnmanagedType.LPUTF8Str)] string scratch, out IntPtr ptr);
        [DllImport(Library, CallingConvention = Cdecl)] internal static extern int eco_sim_open_catalog([MarshalAs(UnmanagedType.LPUTF8Str)] string catalog, [MarshalAs(UnmanagedType.LPUTF8Str)] string scratch, uint water, uint cache, out IntPtr ptr);
        [DllImport(Library, CallingConvention = Cdecl)] internal static extern int eco_sim_get_info(CoupledWorld ptr, out CoupledInfo info);
        [DllImport(Library, CallingConvention = Cdecl)] internal static extern int eco_sim_get_clock(CoupledWorld ptr, out ulong revision, out ulong day, out ulong cells, out ulong individuals);
        [DllImport(Library, CallingConvention = Cdecl)] internal static extern int eco_sim_digest(CoupledWorld ptr, ulong revision, out ulong digest);
        [DllImport(Library, CallingConvention = Cdecl)] internal static extern int eco_sim_step(CoupledWorld ptr, ulong revision, uint workers);
        [DllImport(Library, CallingConvention = Cdecl)] internal static extern int eco_sim_replay(CoupledWorld ptr, ulong revision, byte[] data, ulong size, uint workers);
        [DllImport(Library, CallingConvention = Cdecl)] internal static extern int eco_sim_apply_land(CoupledWorld ptr, ulong revision, CoupledCommand[] commands, ulong count);
        [DllImport(Library, CallingConvention = Cdecl)] internal static extern int eco_sim_read_cells(CoupledWorld ptr, ulong revision, CoupledCoord[] coordinates, ulong count, [Out] LandscapeCell[] values, [Out] byte[] present);
        [DllImport(Library, CallingConvention = Cdecl)] internal static extern int eco_sim_read_animals(CoupledWorld ptr, ulong revision, ulong offset, [Out] CoupledIndividual[] values, ulong capacity, out ulong written);
        [DllImport(Library, CallingConvention = Cdecl)] internal static extern int eco_sim_read_animal(CoupledWorld ptr, ulong revision, CoupledHandle id, out CoupledAnimal value);
        [DllImport(Library, CallingConvention = Cdecl)] internal static extern int eco_sim_read_water(CoupledWorld ptr, ulong revision, uint id, out CoupledWater value);
        [DllImport(Library, CallingConvention = Cdecl)] internal static extern int eco_sim_read_flux(CoupledWorld ptr, ulong revision, out CoupledFlux value);
        [DllImport(Library, CallingConvention = Cdecl)] internal static extern int eco_sim_default_species(out CoupledSpecies value);
        [DllImport(Library, CallingConvention = Cdecl)] internal static extern int eco_sim_default_strain(out CoupledStrain value);
        [DllImport(Library, CallingConvention = Cdecl)] internal static extern int eco_sim_default_animal(out CoupledAnimal value);
        [DllImport(Library, CallingConvention = Cdecl)] internal static extern int eco_sim_default_water(out CoupledWater value);
        [DllImport(Library, CallingConvention = Cdecl)] internal static extern int eco_sim_register_species(CoupledWorld ptr, ulong revision, ref CoupledSpecies value);
        [DllImport(Library, CallingConvention = Cdecl)] internal static extern int eco_sim_register_strain(CoupledWorld ptr, ulong revision, ref CoupledStrain value);
        [DllImport(Library, CallingConvention = Cdecl)] internal static extern int eco_sim_spawn(CoupledWorld ptr, ulong revision, ref CoupledAnimal value, out CoupledHandle id);
        [DllImport(Library, CallingConvention = Cdecl)] internal static extern int eco_sim_infect(CoupledWorld ptr, ulong revision, CoupledHandle id, uint strain);
        [DllImport(Library, CallingConvention = Cdecl)] internal static extern int eco_sim_add_water(CoupledWorld ptr, ulong revision, uint id, ref CoupledWater value);
        [DllImport(Library, CallingConvention = Cdecl)] internal static extern int eco_sim_connect_water(CoupledWorld ptr, ulong revision, uint source, uint target, uint fraction);
        [DllImport(Library, CallingConvention = Cdecl)] internal static extern int eco_sim_water_port(CoupledWorld ptr, ulong revision, CoupledCoord cell, uint body, uint fraction);
        [DllImport(Library, CallingConvention = Cdecl)] internal static extern int eco_sim_barrier(CoupledWorld ptr, ulong revision, CoupledCoord cell, uint cost);
        [DllImport(Library, CallingConvention = Cdecl)] internal static extern int eco_sim_route(CoupledWorld ptr, ulong revision, uint species, CoupledCoord summer, CoupledCoord winter);
        [DllImport(Library, CallingConvention = Cdecl)] internal static extern int eco_sim_focus(CoupledWorld ptr, ulong revision, CoupledCoord[] points, ulong count, ulong budget);
        [DllImport(Library, CallingConvention = Cdecl)] internal static extern int eco_sim_page_water(CoupledWorld ptr, ulong revision, uint enabled);
        [DllImport(Library, CallingConvention = Cdecl)] internal static extern int eco_sim_page_fauna(CoupledWorld ptr, ulong revision, uint enabled, uint cache);
        [DllImport(Library, CallingConvention = Cdecl)] internal static extern int eco_sim_read_infection(CoupledWorld ptr, ulong revision, CoupledHandle id, uint strain, out uint remaining, out uint immune);
        [DllImport(Library, CallingConvention = Cdecl)] internal static extern int eco_sim_focus_cohorts(CoupledWorld ptr, ulong revision, CoupledCoord[] points, ulong count, uint radius, uint minimum, uint days, uint tolerance, uint workers, out CoupledAudit value);
        [DllImport(Library, CallingConvention = Cdecl)] internal static extern int eco_sim_promote(CoupledWorld ptr, ulong revision);
        [DllImport(Library, EntryPoint = "eco_sim_save", CallingConvention = Cdecl)] internal static extern int SaveSize(CoupledWorld ptr, ulong revision, IntPtr output, ulong capacity, out ulong size);
        [DllImport(Library, EntryPoint = "eco_sim_save", CallingConvention = Cdecl)] internal static extern int SaveBytes(CoupledWorld ptr, ulong revision, [Out] byte[] output, ulong capacity, out ulong size);
        [DllImport(Library, CallingConvention = Cdecl)] internal static extern int eco_sim_save_catalog(CoupledWorld ptr, ulong revision, [MarshalAs(UnmanagedType.LPUTF8Str)] string path, uint paged);
    }
}
