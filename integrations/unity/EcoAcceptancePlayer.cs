using System;
using UnityEngine;

namespace Eco.Unity
{
    // Used only by the generated acceptance project, never attached automatically.
    public sealed class EcoAcceptancePlayer : MonoBehaviour
    {
        private void Start()
        {
            try
            {
                var asset = Resources.Load<TextAsset>("EcoAcceptanceLandscape");
                if (asset == null) throw new InvalidOperationException("Missing acceptance fixture");
                using var a = LandscapeWorld.Load(asset.bytes);
                using var b = LandscapeWorld.Load(a.Save());
                a.Step(1); b.Step(4);
                Equal(a.Save(), b.Save());
                using var c = CoupledWorld.FromLand(asset.bytes, 32);
                var species = CoupledWorld.DefaultSpecies(); species.Id=1; species.Breeding=0;
                c.Register(species);
                var cell = a.ReadCells(a.Info().Revision, 0, 1)[0];
                var animal = CoupledWorld.DefaultAnimal(); animal.Species=1; animal.X=(long)cell.X*1024; animal.Y=(long)cell.Y*1024;
                animal.Carbon=100; animal.Nitrogen=10; animal.Energy=200;
                c.Spawn(animal);
                using var d = CoupledWorld.Load(c.Save());
                c.Step(1); d.Step(4);
                Equal(c.Save(), d.Save());
                Debug.Log("ECO_PLAYER_ACCEPTANCE_PASS");
                Application.Quit(0);
            }
            catch (Exception error)
            {
                Debug.LogException(error);
                Application.Quit(1);
            }
        }
        private static void Equal(byte[] a, byte[] b)
        {
            if (a.Length != b.Length) throw new InvalidOperationException("Checkpoint length mismatch");
            for (int i=0; i<a.Length; ++i)
                if (a[i] != b[i]) throw new InvalidOperationException("Checkpoint mismatch at byte "+i);
        }
    }
}
