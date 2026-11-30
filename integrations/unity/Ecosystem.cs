using UnityEngine;

namespace Eco.Unity
{
    public sealed class Ecosystem : MonoBehaviour
    {
        [SerializeField] private int width = 64;
        [SerializeField] private int height = 64;
        [SerializeField] private int seed = 1;
        [SerializeField, Min(0.01f)] private float secondsPerDay = 1;
        [SerializeField, Min(1)] private int maxCatchUpDays = 4;

        public World Simulation { get; private set; }
        private double pending;
        public event System.Action<World> DayAdvanced;

        private void Awake() { Simulation = World.Create(width, height, unchecked((ulong)seed)); }

        private void Update()
        {
            if (Simulation == null || Simulation.IsClosed || secondsPerDay <= 0) return;
            pending += Time.deltaTime;
            for (int n = 0; n < maxCatchUpDays && pending >= secondsPerDay; ++n)
            {
                Simulation.Step();
                pending -= secondsPerDay;
                DayAdvanced?.Invoke(Simulation);
                if (Simulation == null || Simulation.IsClosed) break;
            }
        }

        private void OnDestroy() { Simulation?.Dispose(); Simulation = null; }
    }
}
