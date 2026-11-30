using System;
using System.Linq;
using Godot;
using Eco.Godot;

public partial class Acceptance : Node
{
    public override void _Ready()
    {
        try
        {
            var landscape = new LandscapeSimulation { Checkpoint = "res://scenario.eco" };
            var coupled = new CoupledSimulation { Checkpoint = "res://scenario.eco", FromLandscape = true };
            var ecosystem = new Ecosystem { Width = 4, Height = 4 };
            AddChild(landscape);
            AddChild(coupled);
            AddChild(ecosystem);

            using var landscapeCopy = Eco.LandscapeWorld.Load(landscape.Simulation.Save());
            landscape.Simulation.Step(1);
            landscapeCopy.Step(4);
            Require(landscape.Simulation.Info().Day == 1 &&
                    landscape.Simulation.Save().SequenceEqual(landscapeCopy.Save()), "landscape continuation");

            using var coupledCopy = Eco.CoupledWorld.Load(coupled.Simulation.Save());
            coupled.AdvanceDay(1);
            coupledCopy.Step(4);
            Require(coupled.Simulation.Info().Day == 1 &&
                    coupled.Simulation.Save().SequenceEqual(coupledCopy.Save()), "coupled continuation");

            ecosystem.Simulation.Step();
            Require(ecosystem.Simulation.Dimensions == (4, 4, 1UL), "ecosystem tick");
            RemoveChild(landscape);
            RemoveChild(coupled);
            RemoveChild(ecosystem);
            Require(landscape.Simulation == null && coupled.Simulation == null &&
                    ecosystem.Simulation == null, "native handle cleanup");
            landscape.Free();
            coupled.Free();
            ecosystem.Free();

            GD.Print("ECO_GODOT_MANAGED_ACCEPTANCE_PASS");
            GetTree().Quit();
        }
        catch (Exception error)
        {
            GD.PushError(error.ToString());
            GetTree().Quit(1);
        }
    }

    private static void Require(bool condition, string operation)
    {
        if (!condition)
            throw new InvalidOperationException(operation + " failed");
    }
}
