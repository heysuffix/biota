using System;
using System.IO;
using UnityEditor;
using UnityEditor.Build.Reporting;
using UnityEditor.SceneManagement;
using UnityEngine;

namespace Eco.Unity.Editor
{
    public static class EcoAcceptanceBuild
    {
        private static string Argument(string name)
        {
            var args = Environment.GetCommandLineArgs();
            int index = Array.IndexOf(args, name);
            if (index < 0 || index+1 >= args.Length) throw new ArgumentException("Missing "+name);
            return Path.GetFullPath(args[index+1]);
        }
        public static void Build()
        {
            try
            {
                string fixture = Argument("-ecoCheckpoint"), output = Argument("-ecoPlayer");
                Directory.CreateDirectory("Assets/Resources");
                File.Copy(fixture, "Assets/Resources/EcoAcceptanceLandscape.bytes", true);
                AssetDatabase.Refresh(ImportAssetOptions.ForceSynchronousImport);
                var scene = EditorSceneManager.NewScene(NewSceneSetup.EmptyScene, NewSceneMode.Single);
                new GameObject("Eco acceptance").AddComponent<EcoAcceptancePlayer>();
                string scenePath = "Assets/EcoAcceptance.unity";
                if (!EditorSceneManager.SaveScene(scene, scenePath)) throw new InvalidOperationException("Scene save failed");
                var options = new BuildPlayerOptions
                {
                    scenes = new[] {scenePath},
                    locationPathName = output,
                    target = EditorUserBuildSettings.activeBuildTarget,
                    options = BuildOptions.None
                };
                var report = BuildPipeline.BuildPlayer(options);
                if (report.summary.result != BuildResult.Succeeded) throw new InvalidOperationException("Unity player build failed");
                EditorApplication.Exit(0);
            }
            catch (Exception error)
            {
                Debug.LogException(error);
                EditorApplication.Exit(1);
            }
        }
    }
}
