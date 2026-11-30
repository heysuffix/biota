using Godot;

namespace Eco.Godot
{
    public partial class CoupledSimulation : Node
    {
        [Export(PropertyHint.File, "*.eco")] public string Checkpoint { get; set; } = "";
        [Export] public bool FromLandscape { get; set; }
        [Export(PropertyHint.Range, "1,1000000,1")] public int PopulationCapacity { get; set; } = 4096;
        public CoupledWorld Simulation { get; private set; }

        public override void _Ready()
        {
            using var file = FileAccess.Open(Checkpoint, FileAccess.ModeFlags.Read);
            if (file == null || file.GetLength() < 24 || file.GetLength() > 256UL * 1024 * 1024 + 24)
                throw new System.InvalidOperationException("Invalid coupled checkpoint");
            var bytes = file.GetBuffer((long)file.GetLength());
            Simulation = FromLandscape ? CoupledWorld.FromLand(bytes, (ulong)PopulationCapacity) : CoupledWorld.Load(bytes);
        }

        public void AdvanceDay(int workers = 1) { Simulation?.Step((uint)workers); }
        public override void _ExitTree() { Simulation?.Dispose(); Simulation = null; }
    }
}
