using System;
using System.Runtime.InteropServices;
using Microsoft.Win32.SafeHandles;

namespace Eco
{
    public enum Stratum : uint { Ground, Shrub, Understory, Canopy }
    public enum Diet : uint { Herbivore, Carnivore, Omnivore }

    [StructLayout(LayoutKind.Sequential)]
    public struct Configuration
    {
        public int Width, Height;
        public ulong Seed;
        public uint DaysPerYear, AnimalLimit;
        public double Rainfall, Evaporation, FireChance;
    }

    [StructLayout(LayoutKind.Sequential)]
    public struct BiomeDefinition
    {
        public double TemperatureOffset, RainfallMultiplier, EvaporationMultiplier;
        public double Fertility, MovementCost, FireSusceptibility;
    }

    [StructLayout(LayoutKind.Sequential)]
    public struct Hydrology
    {
        public double Precipitation, Evaporation, Overflow, Infiltration, PlantUptake, Drinking, FireLoss;
    }

    [StructLayout(LayoutKind.Sequential)]
    public struct PlantDefinition
    {
        public double Growth, WaterNeed, SeedChance, MaxBiomass;
        public double MinTemperature, MaxTemperature, CompetitiveStrength;
        public double ShadeTolerance, Opacity, Flammability, SeedDormancy;
        public double PollinatorDependence, SeasonalGrowth, RootDepth;
        public Stratum Layer;
    }

    [StructLayout(LayoutKind.Sequential)]
    public struct AnimalDefinition
    {
        public double Metabolism, Thirst, FoodGain, ReproductionChance, AttackChance, PreferredTemperature;
        public double Pollination, Sociability, Migration, Susceptibility, Recovery;
        public Diet Diet;
        public uint PreferredBiome, Maturity, Lifespan, BrowseMask;
    }

    [StructLayout(LayoutKind.Sequential)]
    public struct Stand
    {
        public uint Species, SeedSpecies;
        public double Biomass, Seeds, Light;
    }

    [StructLayout(LayoutKind.Sequential)]
    public struct RegionStatistics
    {
        public ulong Day;
        public double Ground, Shrub, Understory, Canopy;
        public double Water, Nutrients, Litter, Snow, Groundwater, Organic, PlantDiversity;
        public uint Burning, Infected, Animals;
    }

    [StructLayout(LayoutKind.Sequential)]
    public struct Cell
    {
        public double Elevation, Water, Nutrients, Snow, Groundwater, Organic;
        public double Ground, Shrub, Understory, Canopy;
        public uint GroundSpecies, ShrubSpecies, UnderstorySpecies, CanopySpecies, Fire, Biome;
    }

    [StructLayout(LayoutKind.Sequential)]
    public struct Animal
    {
        public ulong Id;
        public uint Species;
        public int X, Y;
        public uint Age;
        public double Energy, Hydration, Infection, Immunity;
    }

    [StructLayout(LayoutKind.Sequential)]
    public struct Event
    {
        public ulong Subject, Other;
        public int X, Y;
        public uint Kind;
    }

    public sealed class World : SafeHandleZeroOrMinusOneIsInvalid
    {
        private World(IntPtr ptr) : base(true) { SetHandle(ptr); }
        protected override bool ReleaseHandle() { Native.eco_destroy(handle); return true; }

        private static void Check(int status)
        {
            if (status != 0)
                throw new InvalidOperationException(Marshal.PtrToStringAnsi(Native.eco_error()) ?? "Eco native failure");
        }

        private static void CheckVersion()
        {
            if (Native.eco_abi_version() != 1) throw new NotSupportedException("Incompatible Eco native library");
            try
            {
                if (Native.eco_api_revision() < 2) throw new NotSupportedException("Eco native revision 2 is required");
            }
            catch (EntryPointNotFoundException e)
            {
                throw new NotSupportedException("Eco native revision 2 is required", e);
            }
        }

        public static World Create(int width, int height, ulong seed)
        {
            CheckVersion();
            Check(Native.eco_create(width, height, seed, out var ptr));
            return new World(ptr);
        }

        public static Configuration DefaultConfiguration()
        {
            Check(Native.eco_default_config(out var value));
            return value;
        }

        public static World Create(Configuration config)
        {
            CheckVersion();
            Check(Native.eco_create_config(ref config, out var ptr));
            return new World(ptr);
        }

        public static BiomeDefinition DefaultBiome()
        {
            Check(Native.eco_default_biome(out var value));
            return value;
        }

        public uint AddBiome(BiomeDefinition value)
        {
            Check(Native.eco_add_biome(this, ref value, out var id));
            return id;
        }

        public void SetBiome(int x, int y, uint biome) => Check(Native.eco_set_biome(this,x,y,biome));
        public void SetPredation(uint predator,uint prey,double suitability) => Check(Native.eco_set_predation(this,predator,prey,suitability));
        public void SetMigrationRoute(uint species,int summerX,int summerY,int winterX,int winterY) =>
            Check(Native.eco_set_migration_route(this,species,summerX,summerY,winterX,winterY));
        public void ClearMigrationRoute(uint species) => Check(Native.eco_clear_migration_route(this,species));
        public (int Width,int Height,ulong Day) Dimensions
        {
            get { Check(Native.eco_dimensions(this,out var width,out var height,out var day)); return (width,height,day); }
        }
        public void SetBarrier(int x,int y,double cost) => Check(Native.eco_set_barrier(this,x,y,cost));
        public void Seed(int x,int y,uint species,double quantity) => Check(Native.eco_seed_at(this,x,y,species,quantity));
        public void Infect(ulong id,double severity) => Check(Native.eco_infect(this,id,severity));
        public void Remove(ulong id) => Check(Native.eco_remove(this,id));
        public void Extinguish(int x,int y) => Check(Native.eco_extinguish(this,x,y));
        public double Harvest(int x,int y,Stratum layer,double amount)
        {
            Check(Native.eco_harvest(this,x,y,layer,amount,out var taken));
            return taken;
        }
        public Hydrology ReadHydrology()
        {
            Check(Native.eco_read_hydrology(this,out var value));
            return value;
        }

        public static PlantDefinition DefaultPlant()
        {
            Check(Native.eco_default_plant(out var value));
            return value;
        }

        public static AnimalDefinition DefaultAnimal()
        {
            Check(Native.eco_default_animal(out var value));
            return value;
        }

        public uint AddPlant(PlantDefinition value)
        {
            Check(Native.eco_add_plant(this, ref value, out var id));
            return id;
        }

        public uint AddAnimal(AnimalDefinition value)
        {
            Check(Native.eco_add_animal(this, ref value, out var id));
            return id;
        }

        public void Terrain(int x, int y, double elevation, double water, double nutrients) =>
            Check(Native.eco_terrain(this, x, y, elevation, water, nutrients));

        public void Soil(int x, int y, double permeability, double groundwater, double organic) =>
            Check(Native.eco_soil(this, x, y, permeability, groundwater, organic));

        public void Plant(int x, int y, uint species, double biomass) =>
            Check(Native.eco_plant_at(this, x, y, species, biomass));

        public ulong Spawn(int x, int y, uint species)
        {
            Check(Native.eco_spawn(this, x, y, species, out var id));
            return id;
        }

        public void Weather(double rain, double evaporation, double temperature) =>
            Check(Native.eco_weather(this, rain, evaporation, temperature));

        public void Ignite(int x, int y) => Check(Native.eco_ignite(this, x, y));
        public void Step(uint days = 1) => Check(Native.eco_step(this, days));

        public Cell ReadCell(int x, int y)
        {
            Check(Native.eco_read_cell(this, x, y, out var value));
            return value;
        }

        public Cell[] ReadCells(int x,int y,int width,int height)
        {
            if (width <= 0 || height <= 0) throw new ArgumentOutOfRangeException();
            var cells = new Cell[checked(width * height)];
            Check(Native.eco_read_cells(this,x,y,width,height,cells,(ulong)cells.LongLength));
            return cells;
        }

        public Stand ReadStand(int x,int y,Stratum layer)
        {
            Check(Native.eco_read_stand(this,x,y,layer,out var result));
            return result;
        }

        public RegionStatistics ReadRegion(int minX,int minY,int maxX,int maxY)
        {
            Check(Native.eco_read_region(this,minX,minY,maxX,maxY,out var result));
            return result;
        }

        public uint ReadPopulation(int minX,int minY,int maxX,int maxY,uint species)
        {
            Check(Native.eco_read_population(this,minX,minY,maxX,maxY,species,out var result));
            return result;
        }

        public uint AnimalCount
        {
            get { Check(Native.eco_animal_count(this, out var count)); return count; }
        }

        public Animal ReadAnimal(uint index)
        {
            Check(Native.eco_read_animal(this, index, out var value));
            return value;
        }

        public uint EventCount
        {
            get { Check(Native.eco_event_count(this, out var count)); return count; }
        }

        public Event ReadEvent(uint index)
        {
            Check(Native.eco_read_event(this, index, out var value));
            return value;
        }

        public byte[] Save()
        {
            Check(Native.eco_save(this, IntPtr.Zero, 0, out var size));
            if (size > int.MaxValue) throw new InvalidOperationException("Save exceeds managed array capacity");
            var bytes = new byte[(int)size];
            var pin = GCHandle.Alloc(bytes, GCHandleType.Pinned);
            try { Check(Native.eco_save(this, pin.AddrOfPinnedObject(), size, out _)); }
            finally { pin.Free(); }
            return bytes;
        }

        public static World Load(byte[] bytes)
        {
            if (bytes == null) throw new ArgumentNullException(nameof(bytes));
            CheckVersion();
            Check(Native.eco_load(bytes, (ulong)bytes.LongLength, out var ptr));
            return new World(ptr);
        }

        private static class Native
        {
            private const string Library = "eco_native";
            private const CallingConvention Convention = CallingConvention.Cdecl;
            [DllImport(Library, CallingConvention = Convention)] internal static extern uint eco_abi_version();
            [DllImport(Library, CallingConvention = Convention)] internal static extern uint eco_api_revision();
            [DllImport(Library, CallingConvention = Convention)] internal static extern int eco_read_stand(World w,int x,int y,Stratum layer,out Stand result);
            [DllImport(Library, CallingConvention = Convention)] internal static extern int eco_read_region(World w,int minX,int minY,int maxX,int maxY,out RegionStatistics result);
            [DllImport(Library, CallingConvention = Convention)] internal static extern int eco_read_population(World w,int minX,int minY,int maxX,int maxY,uint species,out uint result);
            [DllImport(Library, CallingConvention = Convention)] internal static extern IntPtr eco_error();
            [DllImport(Library, CallingConvention = Convention)] internal static extern int eco_create(int width, int height, ulong seed, out IntPtr ptr);
            [DllImport(Library, CallingConvention = Convention)] internal static extern int eco_default_config(out Configuration value);
            [DllImport(Library, CallingConvention = Convention)] internal static extern int eco_create_config(ref Configuration value,out IntPtr ptr);
            [DllImport(Library, CallingConvention = Convention)] internal static extern int eco_default_biome(out BiomeDefinition value);
            [DllImport(Library, CallingConvention = Convention)] internal static extern int eco_add_biome(World w,ref BiomeDefinition value,out uint id);
            [DllImport(Library, CallingConvention = Convention)] internal static extern int eco_set_biome(World w,int x,int y,uint biome);
            [DllImport(Library, CallingConvention = Convention)] internal static extern int eco_set_predation(World w,uint predator,uint prey,double suitability);
            [DllImport(Library, CallingConvention = Convention)] internal static extern int eco_set_migration_route(World w,uint species,int sx,int sy,int wx,int wy);
            [DllImport(Library, CallingConvention = Convention)] internal static extern int eco_clear_migration_route(World w,uint species);
            [DllImport(Library, CallingConvention = Convention)] internal static extern int eco_dimensions(World w,out int width,out int height,out ulong day);
            [DllImport(Library, CallingConvention = Convention)] internal static extern int eco_set_barrier(World w,int x,int y,double cost);
            [DllImport(Library, CallingConvention = Convention)] internal static extern int eco_seed_at(World w,int x,int y,uint species,double quantity);
            [DllImport(Library, CallingConvention = Convention)] internal static extern int eco_infect(World w,ulong id,double severity);
            [DllImport(Library, CallingConvention = Convention)] internal static extern int eco_remove(World w,ulong id);
            [DllImport(Library, CallingConvention = Convention)] internal static extern int eco_extinguish(World w,int x,int y);
            [DllImport(Library, CallingConvention = Convention)] internal static extern int eco_harvest(World w,int x,int y,Stratum layer,double amount,out double taken);
            [DllImport(Library, CallingConvention = Convention)] internal static extern int eco_read_hydrology(World w,out Hydrology value);
            [DllImport(Library, CallingConvention = Convention)] internal static extern int eco_read_cells(World w,int x,int y,int width,int height,[Out] Cell[] cells,ulong capacity);
            [DllImport(Library, CallingConvention = Convention)] internal static extern void eco_destroy(IntPtr ptr);
            [DllImport(Library, CallingConvention = Convention)] internal static extern int eco_default_plant(out PlantDefinition value);
            [DllImport(Library, CallingConvention = Convention)] internal static extern int eco_default_animal(out AnimalDefinition value);
            [DllImport(Library, CallingConvention = Convention)] internal static extern int eco_add_plant(World w, ref PlantDefinition value, out uint id);
            [DllImport(Library, CallingConvention = Convention)] internal static extern int eco_add_animal(World w, ref AnimalDefinition value, out uint id);
            [DllImport(Library, CallingConvention = Convention)] internal static extern int eco_terrain(World w,int x,int y,double z,double water,double nutrients);
            [DllImport(Library, CallingConvention = Convention)] internal static extern int eco_soil(World w,int x,int y,double permeability,double groundwater,double organic);
            [DllImport(Library, CallingConvention = Convention)] internal static extern int eco_plant_at(World w,int x,int y,uint species,double biomass);
            [DllImport(Library, CallingConvention = Convention)] internal static extern int eco_spawn(World w,int x,int y,uint species,out ulong id);
            [DllImport(Library, CallingConvention = Convention)] internal static extern int eco_weather(World w,double rain,double evaporation,double temperature);
            [DllImport(Library, CallingConvention = Convention)] internal static extern int eco_ignite(World w,int x,int y);
            [DllImport(Library, CallingConvention = Convention)] internal static extern int eco_step(World w,uint days);
            [DllImport(Library, CallingConvention = Convention)] internal static extern int eco_read_cell(World w,int x,int y,out Cell value);
            [DllImport(Library, CallingConvention = Convention)] internal static extern int eco_animal_count(World w,out uint count);
            [DllImport(Library, CallingConvention = Convention)] internal static extern int eco_read_animal(World w,uint index,out Animal value);
            [DllImport(Library, CallingConvention = Convention)] internal static extern int eco_event_count(World w,out uint count);
            [DllImport(Library, CallingConvention = Convention)] internal static extern int eco_read_event(World w,uint index,out Event value);
            [DllImport(Library, CallingConvention = Convention)] internal static extern int eco_save(World w,IntPtr buffer,ulong capacity,out ulong size);
            [DllImport(Library, CallingConvention = Convention)] internal static extern int eco_load([In] byte[] buffer,ulong size,out IntPtr ptr);
        }
    }
}
