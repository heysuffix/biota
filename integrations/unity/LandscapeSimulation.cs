using UnityEngine;

namespace Eco.Unity
{
    public sealed class LandscapeSimulation : MonoBehaviour
    {
        [SerializeField] private TextAsset checkpoint;
        [SerializeField] private LandscapeCheckpointAsset importedCheckpoint;
        [SerializeField, Min(0.01f)] private float secondsPerDay = 1;
        [SerializeField, Range(1, 64)] private int workers = 1;
        [SerializeField, Range(1, 32)] private int maxCatchUpDays = 4;
        public LandscapeWorld Simulation { get; private set; }
        public event System.Action<LandscapeInfo> DayAdvanced;
        private double pending;

        private void Awake()
        {
            if (checkpoint == null && importedCheckpoint == null) { enabled = false; return; }
            if (importedCheckpoint != null && importedCheckpoint.Kind != 1)
                throw new System.InvalidOperationException("LandscapeSimulation requires a landscape checkpoint");
            Simulation = LandscapeWorld.Load(importedCheckpoint != null ? importedCheckpoint.CopyBytes() : checkpoint.bytes);
        }

        private void Update()
        {
            if (Simulation == null || Simulation.IsClosed || secondsPerDay <= 0) return;
            pending += Time.deltaTime;
            for (int n = 0; n < maxCatchUpDays && pending >= secondsPerDay; ++n)
            {
                Simulation.Step((uint)workers);
                pending -= secondsPerDay;
                DayAdvanced?.Invoke(Simulation.Info());
                if (Simulation == null || Simulation.IsClosed) break;
            }
        }

        private void OnDestroy() { Simulation?.Dispose(); Simulation = null; }
    }
}
