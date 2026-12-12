// More Save Slots installer - optional import of the player's own 1.x files (4-9).
// Copyright (C) 2026 MaflaTV. GPL-2.0, see LICENSE.
//
// Nothing here ships save data. The only input is what 1.x (REPENTOGON) left on this PC:
//   <saves>\Repentogon\rgon_persistentgamedata4..9.dat   (ISAACNGSAVE09R)
// and the output is the file 2.0.0 reads for the same number:
//   <saves>\persistentgamedata4..9.dat                    (ISAACNGSAVE10R)
// The originals are only read.

using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;

namespace MoreSaveSlotsInstaller
{
    /// <summary>A parsed persistentgamedata file.</summary>
    public class SaveData
    {
        class Block { public int Type, Size, Count; public byte[] Data; }

        const string Header09 = "ISAACNGSAVE09R  ";
        const string Header10 = "ISAACNGSAVE10R  ";
        // Entries per block 1..10 in the current game (v1.9.7.19 and later); block 11 is the bestiary.
        static readonly int[] Entries = { 0, 642, 523, 14, 733, 7, 104, 46, 27, 2, 81 };
        static readonly int[] ElementSize = { 0, 1, 4, 4, 1, 1, 1, 1, 4, 4, 1 };
        const int Bestiary = 11, ExtraBlock = 12, ExtraEntries = 37;

        string header;
        byte[] field10, trailer;
        readonly List<Block> blocks = new List<Block>();

        public int Achievements => blocks[0].Data.Skip(1).Count(b => b != 0);

        public static SaveData Parse(byte[] d)
        {
            Exception Bad() => new InvalidDataException("Not a readable Repentance+ save file.");
            if (d == null || d.Length < 0x20) throw Bad();
            var s = new SaveData { header = Encoding.ASCII.GetString(d, 0, 16) };
            if (s.header != Header09 && s.header != Header10) throw Bad();
            int end = d.Length - 4;
            if (BitConverter.ToUInt32(d, end) != Checksum(d, 16, end)) throw new InvalidDataException("The save file is damaged (wrong checksum).");
            s.field10 = Slice(d, 16, 4);
            int at = 0x14;
            for (int type = 1; end - at > 4; type++)
            {
                if (at + 12 > end) throw Bad();
                int t = BitConverter.ToInt32(d, at), size = BitConverter.ToInt32(d, at + 4), count = BitConverter.ToInt32(d, at + 8);
                if (t != type || count < 0 || count > 100000 || size < 0) throw Bad();
                long len;
                if (type == Bestiary)
                {
                    long p = at + 12;
                    for (int i = 0; i < count; i++)
                    {
                        if (p + 8 > end) throw Bad();
                        p += 8 + BitConverter.ToInt32(d, (int)p + 4) * 2L;
                    }
                    len = p - (at + 12);
                }
                else if (type < ElementSize.Length) len = count * (long)ElementSize[type];
                else len = size;
                if (len < 0 || at + 12 + len > end - 4) throw Bad();
                s.blocks.Add(new Block { Type = type, Size = size, Count = count, Data = Slice(d, at + 12, (int)len) });
                at += 12 + (int)len;
            }
            if (s.blocks.Count < Bestiary || end - at != 4) throw Bad();
            s.trailer = Slice(d, at, 4);
            return s;
        }

        /// <summary>The same progress in the current format: what is new in it stays at zero.</summary>
        public byte[] ToCurrent()
        {
            var ms = new MemoryStream();
            var w = new BinaryWriter(ms);
            w.Write(Encoding.ASCII.GetBytes(Header10));
            w.Write(field10);
            void Put(int type, int size, int count, byte[] data) { w.Write(type); w.Write(size); w.Write(count); w.Write(data); }
            foreach (var b in blocks)
            {
                if (b.Type >= Bestiary) { Put(b.Type, b.Size, b.Count, b.Data); continue; }
                int target = Entries[b.Type];
                if (b.Count > target) throw new InvalidDataException("This save file comes from a newer game version than this installer knows.");
                if (b.Count == target) { Put(b.Type, b.Size, b.Count, b.Data); continue; }
                var data = new byte[target * ElementSize[b.Type]];
                Array.Copy(b.Data, data, b.Data.Length);
                // The size field is not always the byte length: keep its ratio to the entry count.
                int ratio = b.Count > 0 ? b.Size / b.Count : ElementSize[b.Type];
                Put(b.Type, target * ratio, target, data);
            }
            if (blocks.All(b => b.Type != ExtraBlock)) Put(ExtraBlock, ExtraEntries, ExtraEntries, new byte[ExtraEntries]);
            w.Write(trailer);
            w.Flush();
            var body = ms.ToArray();
            w.Write(Checksum(body, 16, body.Length));
            w.Flush();
            return ms.ToArray();
        }

        static byte[] Slice(byte[] d, int at, int length)
        {
            var r = new byte[length];
            Array.Copy(d, at, r, 0, length);
            return r;
        }

        // The game's own CRC table (not the standard CRC-32 one), from isaac-save-edit-script (MIT, jamesthejellyfish).
        static readonly uint[] Table =
        {
            0x00000000, 0x09073096, 0x120E612C, 0x1B0951BA, 0xFF6DC419, 0xF66AF48F, 0xED63A535, 0xE46495A3,
            0xFEDB8832, 0xF7DCB8A4, 0xECD5E91E, 0xE5D2D988, 0x01B64C2B, 0x08B17CBD, 0x13B82D07, 0x1ABF1D91,
            0xFDB71064, 0xF4B020F2, 0xEFB97148, 0xE6BE41DE, 0x02DAD47D, 0x0BDDE4EB, 0x10D4B551, 0x19D385C7,
            0x036C9856, 0x0A6BA8C0, 0x1162F97A, 0x1865C9EC, 0xFC015C4F, 0xF5066CD9, 0xEE0F3D63, 0xE7080DF5,
            0xFB6E20C8, 0xF269105E, 0xE96041E4, 0xE0677172, 0x0403E4D1, 0x0D04D447, 0x160D85FD, 0x1F0AB56B,
            0x05B5A8FA, 0x0CB2986C, 0x17BBC9D6, 0x1EBCF940, 0xFAD86CE3, 0xF3DF5C75, 0xE8D60DCF, 0xE1D13D59,
            0x06D930AC, 0x0FDE003A, 0x14D75180, 0x1DD06116, 0xF9B4F4B5, 0xF0B3C423, 0xEBBA9599, 0xE2BDA50F,
            0xF802B89E, 0xF1058808, 0xEA0CD9B2, 0xE30BE924, 0x076F7C87, 0x0E684C11, 0x15611DAB, 0x1C662D3D,
            0xF6DC4190, 0xFFDB7106, 0xE4D220BC, 0xEDD5102A, 0x09B18589, 0x00B6B51F, 0x1BBFE4A5, 0x12B8D433,
            0x0807C9A2, 0x0100F934, 0x1A09A88E, 0x130E9818, 0xF76A0DBB, 0xFE6D3D2D, 0xE5646C97, 0xEC635C01,
            0x0B6B51F4, 0x026C6162, 0x196530D8, 0x1062004E, 0xF40695ED, 0xFD01A57B, 0xE608F4C1, 0xEF0FC457,
            0xF5B0D9C6, 0xFCB7E950, 0xE7BEB8EA, 0xEEB9887C, 0x0ADD1DDF, 0x03DA2D49, 0x18D37CF3, 0x11D44C65,
            0x0DB26158, 0x04B551CE, 0x1FBC0074, 0x16BB30E2, 0xF2DFA541, 0xFBD895D7, 0xE0D1C46D, 0xE9D6F4FB,
            0xF369E96A, 0xFA6ED9FC, 0xE1678846, 0xE860B8D0, 0x0C042D73, 0x05031DE5, 0x1E0A4C5F, 0x170D7CC9,
            0xF005713C, 0xF90241AA, 0xE20B1010, 0xEB0C2086, 0x0F68B525, 0x066F85B3, 0x1D66D409, 0x1461E49F,
            0x0EDEF90E, 0x07D9C998, 0x1CD09822, 0x15D7A8B4, 0xF1B33D17, 0xF8B40D81, 0xE3BD5C3B, 0xEABA6CAD,
            0xEDB88320, 0xE4BFB3B6, 0xFFB6E20C, 0xF6B1D29A, 0x12D54739, 0x1BD277AF, 0x00DB2615, 0x09DC1683,
            0x13630B12, 0x1A643B84, 0x016D6A3E, 0x086A5AA8, 0xEC0ECF0B, 0xE509FF9D, 0xFE00AE27, 0xF7079EB1,
            0x100F9344, 0x1908A3D2, 0x0201F268, 0x0B06C2FE, 0xEF62575D, 0xE66567CB, 0xFD6C3671, 0xF46B06E7,
            0xEED41B76, 0xE7D32BE0, 0xFCDA7A5A, 0xF5DD4ACC, 0x11B9DF6F, 0x18BEEFF9, 0x03B7BE43, 0x0AB08ED5,
            0x16D6A3E8, 0x1FD1937E, 0x04D8C2C4, 0x0DDFF252, 0xE9BB67F1, 0xE0BC5767, 0xFBB506DD, 0xF2B2364B,
            0xE80D2BDA, 0xE10A1B4C, 0xFA034AF6, 0xF3047A60, 0x1760EFC3, 0x1E67DF55, 0x056E8EEF, 0x0C69BE79,
            0xEB61B38C, 0xE266831A, 0xF96FD2A0, 0xF068E236, 0x140C7795, 0x1D0B4703, 0x060216B9, 0x0F05262F,
            0x15BA3BBE, 0x1CBD0B28, 0x07B45A92, 0x0EB36A04, 0xEAD7FFA7, 0xE3D0CF31, 0xF8D99E8B, 0xF1DEAE1D,
            0x1B64C2B0, 0x1263F226, 0x096AA39C, 0x006D930A, 0xE40906A9, 0xED0E363F, 0xF6076785, 0xFF005713,
            0xE5BF4A82, 0xECB87A14, 0xF7B12BAE, 0xFEB61B38, 0x1AD28E9B, 0x13D5BE0D, 0x08DCEFB7, 0x01DBDF21,
            0xE6D3D2D4, 0xEFD4E242, 0xF4DDB3F8, 0xFDDA836E, 0x19BE16CD, 0x10B9265B, 0x0BB077E1, 0x02B74777,
            0x18085AE6, 0x110F6A70, 0x0A063BCA, 0x03010B5C, 0xE7659EFF, 0xEE62AE69, 0xF56BFFD3, 0xFC6CCF45,
            0xE00AE278, 0xE90DD2EE, 0xF2048354, 0xFB03B3C2, 0x1F672661, 0x166016F7, 0x0D69474D, 0x046E77DB,
            0x1ED16A4A, 0x17D65ADC, 0x0CDF0B66, 0x05D83BF0, 0xE1BCAE53, 0xE8BB9EC5, 0xF3B2CF7F, 0xFAB5FFE9,
            0x1DBDF21C, 0x14BAC28A, 0x0FB39330, 0x06B4A3A6, 0xE2D03605, 0xEBD70693, 0xF0DE5729, 0xF9D967BF,
            0xE3667A2E, 0xEA614AB8, 0xF1681B02, 0xF86F2B94, 0x1C0BBE37, 0x150C8EA1, 0x0E05DF1B, 0x0702EF8D,
        };

        static uint Checksum(byte[] data, int start, int end)
        {
            uint c = ~0xFEDCBA76u;
            for (int i = start; i < end; i++) c = Table[(c ^ data[i]) & 0xFF] ^ (c >> 8);
            return ~c;
        }
    }

    /// <summary>One 1.x file found on this PC and the place it would go to.</summary>
    public class ImportSlot
    {
        public int Number;              // 4..9
        public string Source, Target;
        public int? SourceAchievements; // null: unreadable
        public bool TargetExists;
        public int? TargetAchievements;

        /// <summary>Where 2.0.0 shows this number: "Slot 1, COPY 2".</summary>
        public string Place => $"Slot {(Number - 1) % 3 + 1}, COPY {(Number - 1) / 3 + 1}";

        /// <summary>There is something at the target that importing would replace.</summary>
        public bool TargetInUse => TargetExists && TargetAchievements != 0;

        /// <summary>Safe to tick by default: there is progress to bring and nothing to lose.</summary>
        public bool Suggested => SourceAchievements > 0 && !TargetInUse;
    }

    public static class SaveImport
    {
        /// <summary>The game's save folder. It uses the user profile even when "Documents" is redirected to OneDrive.</summary>
        public static string DefaultFolder => Path.Combine(
            Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), "Documents", "My Games", "Binding of Isaac Repentance+");

        public static List<ImportSlot> Find(string saves)
        {
            var found = new List<ImportSlot>();
            for (int n = 4; n <= 9; n++)
            {
                string source = Path.Combine(saves, "Repentogon", $"rgon_persistentgamedata{n}.dat");
                if (!File.Exists(source)) continue;
                string target = Path.Combine(saves, $"persistentgamedata{n}.dat");
                var slot = new ImportSlot { Number = n, Source = source, Target = target, TargetExists = File.Exists(target) };
                slot.SourceAchievements = Count(source);
                if (slot.TargetExists) slot.TargetAchievements = Count(target);
                found.Add(slot);
            }
            return found;
        }

        static int? Count(string file)
        {
            try { return SaveData.Parse(File.ReadAllBytes(file)).Achievements; }
            catch { return null; }
        }

        /// <summary>Writes one 1.x file to its 2.0.0 place. The caller makes the backup first.</summary>
        public static void Import(ImportSlot slot)
        {
            if (Core.GameRunning()) throw new InvalidOperationException("Close The Binding of Isaac before importing.");
            var bytes = SaveData.Parse(File.ReadAllBytes(slot.Source)).ToCurrent();
            SaveData.Parse(bytes);  // never write something we could not read back
            string tmp = slot.Target + ".tmp";
            File.WriteAllBytes(tmp, bytes);
            if (File.Exists(slot.Target)) File.Replace(tmp, slot.Target, null);
            else File.Move(tmp, slot.Target);
        }
    }
}
