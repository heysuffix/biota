using System;
using System.IO;
using UnityEditor;
using UnityEditor.AssetImporters;
using UnityEngine;

namespace Eco.Unity.Editor
{
    [ScriptedImporter(2, "eco")]
    public sealed class LandscapeCheckpointImporter : ScriptedImporter
    {
        private static ulong ReadLE(byte[] data, int offset, int size)
        {
            ulong value = 0;
            for (int i = 0; i < size; ++i) value |= (ulong)data[offset + i] << (8 * i);
            return value;
        }

        private static void Validate(byte[] data)
        {
            if (data.Length < 24 || System.Text.Encoding.ASCII.GetString(data, 0, 8) != "ECOFRAME" ||
                ReadLE(data, 8, 2) != 1 || (ReadLE(data, 10, 2) != 1 && ReadLE(data, 10, 2) != 2) ||
                ReadLE(data, 12, 8) != (ulong)(data.Length - 24))
                throw new InvalidDataException("Expected a framed landscape or coupled checkpoint");
            uint crc = uint.MaxValue;
            for (int i = 24; i < data.Length; ++i)
            {
                crc ^= data[i];
                for (int bit = 0; bit < 8; ++bit)
                    crc = (crc >> 1) ^ ((crc & 1) == 0 ? 0u : 0x82f63b78u);
            }
            if (~crc != ReadLE(data, 20, 4)) throw new InvalidDataException("Checkpoint checksum mismatch");
        }

        public override void OnImportAsset(AssetImportContext ctx)
        {
            try
            {
                using var stream = File.OpenRead(ctx.assetPath);
                if (stream.Length < 24 || stream.Length > 256L * 1024 * 1024 + 24)
                    throw new InvalidDataException("Checkpoint size limit");
                var bytes = new byte[(int)stream.Length];
                int read = 0;
                while (read < bytes.Length)
                {
                    int n = stream.Read(bytes, read, bytes.Length - read);
                    if (n == 0) throw new EndOfStreamException();
                    read += n;
                }
                if (stream.ReadByte() != -1) throw new InvalidDataException("Checkpoint changed while reading");
                Validate(bytes);
                var asset = ScriptableObject.CreateInstance<LandscapeCheckpointAsset>();
                asset.SetCheckpoint(bytes);
                ctx.AddObjectToAsset("Landscape", asset);
                ctx.SetMainObject(asset);
            }
            catch (Exception error)
            {
                ctx.LogImportError(error.Message);
            }
        }

        [MenuItem("Assets/Eco/Verify native continuation", true)]
        private static bool CanVerify() => Selection.activeObject is LandscapeCheckpointAsset;

        [MenuItem("Assets/Eco/Verify native continuation")]
        private static void Verify()
        {
            var asset = (LandscapeCheckpointAsset)Selection.activeObject;
            if (asset.Kind == 1)
            {
                using var a = LandscapeWorld.Load(asset.CopyBytes());
                using var b = LandscapeWorld.Load(a.Save());
                a.Step(1); b.Step(4);
                VerifyBytes(a.Save(), b.Save());
                Debug.Log("Eco landscape continuation passed at day " + a.Info().Day, asset);
            }
            else if (asset.Kind == 2)
            {
                using var a = CoupledWorld.Load(asset.CopyBytes());
                using var b = CoupledWorld.Load(a.Save());
                a.Step(1); b.Step(4);
                VerifyBytes(a.Save(), b.Save());
                Debug.Log("Eco coupled continuation passed at day " + a.Info().Day, asset);
            }
            else throw new InvalidOperationException("Unsupported checkpoint kind");
        }
        private static void VerifyBytes(byte[] left, byte[] right)
        {
            if (left.Length != right.Length) throw new InvalidOperationException("Native checkpoint size mismatch");
            for (int i = 0; i < left.Length; ++i)
                if (left[i] != right[i]) throw new InvalidOperationException("Native checkpoint differs at byte " + i);
        }
    }
}
