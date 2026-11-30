using Godot;

namespace Eco.Godot
{
    public partial class Ecosystem : Node
    {
        [Export] public int Width { get; set; } = 64;
        [Export] public int Height { get; set; } = 64;
        [Export] public long Seed { get; set; } = 1;
        [Export] public double SecondsPerDay { get; set; } = 1;
        [Export] public int MaxCatchUpDays { get; set; } = 4;

        public World Simulation { get; private set; }
        public event System.Action<World> DayAdvanced;
        private double pending;

        public override void _Ready() { Simulation = World.Create(Width, Height, unchecked((ulong)Seed)); }

        public override void _Process(double delta)
        {
            if (Simulation == null || Simulation.IsClosed || SecondsPerDay <= 0) return;
            pending += delta;
            for (int n = 0; n < MaxCatchUpDays && pending >= SecondsPerDay; ++n)
            {
                Simulation.Step();
                pending -= SecondsPerDay;
                DayAdvanced?.Invoke(Simulation);
                if (Simulation == null || Simulation.IsClosed) break;
            }
        }

        public override void _ExitTree() { Simulation?.Dispose(); Simulation = null; }
    }
}
