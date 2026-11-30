using Godot;

namespace Eco.Godot
{
    public partial class LandscapeSimulation : Node
    {
        [Export(PropertyHint.File, "*.eco")] public string Checkpoint { get; set; } = "";
        [Export(PropertyHint.Range, "0.01,60,0.01")] public double SecondsPerDay { get; set; } = 1;
        [Export(PropertyHint.Range, "1,64,1")] public int Workers { get; set; } = 1;
        [Export(PropertyHint.Range, "1,32,1")] public int MaxCatchUpDays { get; set; } = 4;
        public LandscapeWorld Simulation { get; private set; }
        public event System.Action<LandscapeInfo> DayAdvanced;
        private double pending;

        public override void _Ready()
        {
            using var file = FileAccess.Open(Checkpoint, FileAccess.ModeFlags.Read);
            if (file == null) throw new System.InvalidOperationException("Cannot open landscape checkpoint");
            ulong size = file.GetLength();
            if (size < 24 || size > 256UL * 1024 * 1024 + 24)
                throw new System.ArgumentException("Checkpoint size limit");
            Simulation = LandscapeWorld.Load(file.GetBuffer((long)size));
        }

        public override void _Process(double delta)
        {
            if (Simulation == null || Simulation.IsClosed || SecondsPerDay <= 0) return;
            pending += delta;
            for (int n = 0; n < MaxCatchUpDays && pending >= SecondsPerDay; ++n)
            {
                Simulation.Step((uint)Workers);
                pending -= SecondsPerDay;
                DayAdvanced?.Invoke(Simulation.Info());
                if (Simulation == null || Simulation.IsClosed) break;
            }
        }

        public override void _ExitTree() { Simulation?.Dispose(); Simulation = null; }
    }
}
