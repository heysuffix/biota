using System;
using System.IO;
using System.Runtime.InteropServices;
using Eco;

internal static class Program
{
    private static void Require(bool ok, string message)
    {
        if (!ok) throw new InvalidOperationException(message);
    }

    public static int Main(string[] args)
    {
        if (args.Length < 1 || args.Length > 2) throw new ArgumentException("Pass the native library path and optional landscape checkpoint");
        var path = Path.GetFullPath(args[0]);
        NativeLibrary.SetDllImportResolver(typeof(World).Assembly, (name, _, _) =>
            name == "eco_native" ? NativeLibrary.Load(path) : IntPtr.Zero);

        Require(Marshal.SizeOf<Cell>() == 104, "cell ABI");
        Require(Marshal.SizeOf<Animal>() == 56, "animal ABI");
        Require(Marshal.SizeOf<PlantDefinition>() == 120, "plant ABI");
        Require(Marshal.SizeOf<AnimalDefinition>() == 112, "animal definition ABI");
        Require(Marshal.SizeOf<Event>() == 32, "event ABI");
        Require(Marshal.SizeOf<Configuration>() == 48, "configuration ABI");
        Require(Marshal.SizeOf<Stand>() == 32, "stand ABI");
        Require(Marshal.SizeOf<RegionStatistics>() == 112, "region ABI");
        Require(Marshal.SizeOf<Hydrology>() == 56, "hydrology ABI");
        Require(Marshal.SizeOf<BiomeDefinition>() == 48, "biome ABI");

        var config = World.DefaultConfiguration();
        config.Width = 7; config.Height = 5; config.Seed = 23;
        config.Rainfall = 0; config.Evaporation = 0; config.FireChance = 0;
        using var world = World.Create(config);
        var plant = World.DefaultPlant();
        plant.Layer = Stratum.Canopy;
        var tree = world.AddPlant(plant);
        world.Plant(0, 0, tree, 0.8);
        Require(world.ReadCells(0, 0, 2, 2)[0].CanopySpecies == tree, "batch read");
        Require(world.ReadStand(0,0,Stratum.Canopy).Species == tree, "stand");
        Require(world.ReadRegion(0,0,6,4).Canopy == 0.8, "regional biomass");
        var definition = World.DefaultAnimal();
        definition.Migration = 1; definition.Metabolism = 0; definition.Thirst = 0;
        var species = world.AddAnimal(definition);
        for (int y = 0; y < 4; ++y) world.SetBarrier(3, y, 1);
        var id = world.Spawn(0, 0, species);
        Require(world.ReadPopulation(0,0,6,4,species)==1, "regional population");
        world.SetMigrationRoute(species, 6, 0, 0, 0);
        world.Step(14);
        var animal = world.ReadAnimal(0);
        Require(animal.Id == id && animal.X == 6 && animal.Y == 0, "native migration");
        using var restored = World.Load(world.Save());
        Require(restored.Dimensions.Day == 14 && restored.ReadAnimal(0).Id == id, "managed restore");
        restored.Step();
        world.Step();
        Require(Convert.ToBase64String(restored.Save()) == Convert.ToBase64String(world.Save()), "deterministic continuation");
        Require(Marshal.SizeOf<LandscapeInfo>() == 48, "landscape info ABI");
        Require(Marshal.SizeOf<LandscapeCell>() == 112, "landscape cell ABI");
        Require(Marshal.SizeOf<CoupledInfo>() == 96, "coupled info ABI");
        Require(Marshal.SizeOf<CoupledAnimal>() == 96, "coupled animal ABI");
        Require(Marshal.SizeOf<CoupledIndividual>() == 104, "coupled individual ABI");
        Require(Marshal.SizeOf<CoupledSpecies>() == 96, "coupled species ABI");
        Require(Marshal.SizeOf<CoupledWater>() == 120, "coupled water ABI");
        Require(Marshal.SizeOf<CoupledFlux>() == 192, "coupled flux ABI");
        if (args.Length == 2)
        {
            using var landscape = LandscapeWorld.Load(File.ReadAllBytes(args[1]));
            using var copy = LandscapeWorld.Load(landscape.Save());
            var before = landscape.Info();
            Require(landscape.ReadCells(before.Revision, 0, 16).Length > 0, "landscape page");
            landscape.Step(1); copy.Step(4);
            Require(Convert.ToBase64String(landscape.Save()) == Convert.ToBase64String(copy.Save()), "landscape continuation");
            using var coupled = CoupledWorld.FromLand(File.ReadAllBytes(args[1]), 32);
            var s = CoupledWorld.DefaultSpecies(); s.Id = 1; s.Breeding = 0;
            coupled.Register(s);
            var cell = landscape.ReadCells(landscape.Info().Revision, 0, 1)[0];
            var a = CoupledWorld.DefaultAnimal(); a.Species = 1; a.X = (long)cell.X * 1024; a.Y = (long)cell.Y * 1024; a.Carbon = 100; a.Nitrogen = 10; a.Energy = 100;
            var animalId = coupled.Spawn(a);
            Require(coupled.ReadAnimal(coupled.Revision(), animalId).Species == 1, "coupled handle");
            Require(coupled.ReadCells(coupled.Revision(), new[] {new CoupledCoord(cell.X, cell.Y)})[0].HasValue, "coupled coordinate");
            using var second = CoupledWorld.Load(coupled.Save());
            coupled.Step(1); second.Step(4);
            Require(coupled.Digest() == second.Digest(), "coupled continuation");
        }
        Console.WriteLine("Managed native smoke test passed");
        return 0;
    }
}
