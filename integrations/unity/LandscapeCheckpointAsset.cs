using System;
using UnityEngine;

namespace Eco.Unity
{
    public sealed class LandscapeCheckpointAsset : ScriptableObject
    {
        [SerializeField, HideInInspector] private byte[] checkpoint = Array.Empty<byte>();
        public int ByteCount => checkpoint.Length;
        public int Kind => checkpoint.Length >= 12 ? checkpoint[10] | (checkpoint[11] << 8) : 0;

        public byte[] CopyBytes() => (byte[])checkpoint.Clone();

        public void SetCheckpoint(byte[] data)
        {
            if (data == null || data.Length < 24 || data.Length > 256 * 1024 * 1024 + 24)
                throw new ArgumentException("Checkpoint length limit", nameof(data));
            checkpoint = (byte[])data.Clone();
        }
    }
}
