using UnityEngine;

namespace Eco.Unity
{
    public sealed class CoupledSimulation : MonoBehaviour
    {
        [SerializeField] private TextAsset residentCheckpoint;
        [SerializeField] private LandscapeCheckpointAsset importedCheckpoint;
        [SerializeField, Min(1)] private int populationCapacity = 4096;
        public CoupledWorld Simulation { get; private set; }

        private void Awake()
        {
            if (residentCheckpoint != null) Simulation = CoupledWorld.Load(residentCheckpoint.bytes);
            else if (importedCheckpoint != null)
                Simulation = importedCheckpoint.Kind == 2 ? CoupledWorld.Load(importedCheckpoint.CopyBytes()) : CoupledWorld.FromLand(importedCheckpoint.CopyBytes(), (ulong)populationCapacity);
            else enabled = false;
        }

        // Host chooses its own ecological clock. Never tie full world ticks to rendering FPS.
        public void AdvanceDay(int workers = 1) { if (Simulation != null) Simulation.Step((uint)workers); }
        private void OnDestroy() { Simulation?.Dispose(); Simulation = null; }
    }
}
