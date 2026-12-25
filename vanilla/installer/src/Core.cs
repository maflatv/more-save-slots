// More Save Slots installer - core logic (no UI).
// Copyright (C) 2026 MaflaTV. GPL-2.0, see LICENSE.

using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Reflection;
using System.Text;
using System.Text.RegularExpressions;
using Microsoft.Win32;

namespace MoreSaveSlotsInstaller
{
    /// <summary>A folder that holds isaac-ng.exe.</summary>
    public class GameFolder
    {
        public string Path;
        public string Source;            // "Steam" or "Chosen folder"
        public string ExeStamp;          // PE TimeDateStamp (hex) of isaac-ng.exe
        public string InstalledVersion;  // version of our dinput8.dll, or null
        public bool Foreign;             // there is a dinput8.dll that is not ours
        public bool Supported;

        public override string ToString() => Path;
    }

    public static class Core
    {
        public const string PluginFile = "dinput8.dll";
        public const string ProjectUrl = "https://github.com/maflatv/more-save-slots";
        const string GameFolderName = "The Binding of Isaac Rebirth";

        // ------------------------------------------------------------ embedded payload

        static byte[] _plugin;
        public static byte[] Plugin
        {
            get
            {
                if (_plugin != null) return _plugin;
                using (var s = Assembly.GetExecutingAssembly().GetManifestResourceStream("payload." + PluginFile))
                {
                    if (s == null) return null;
                    var ms = new MemoryStream();
                    s.CopyTo(ms);
                    return _plugin = ms.ToArray();
                }
            }
        }

        /// <summary>Version of the mod bundled in this installer.</summary>
        public static string PayloadVersion => ExportedString(Plugin, "MoreSaveSlotsVersion") ?? "?";

        /// <summary>isaac-ng.exe builds the bundled mod supports.</summary>
        public static string[] PayloadSupported =>
            (ExportedString(Plugin, "MoreSaveSlotsSupportedExe") ?? "").Split(new[] { ',' }, StringSplitOptions.RemoveEmptyEntries);

        // ------------------------------------------------------------ finding the game

        public static List<GameFolder> Detect()
        {
            var found = new List<GameFolder>();
            foreach (var lib in SteamLibraries())
            {
                string dir = System.IO.Path.Combine(lib, "steamapps", "common", GameFolderName);
                if (!IsGameFolder(dir)) continue;
                dir = ProperCase(System.IO.Path.GetFullPath(dir));
                if (!found.Any(f => string.Equals(f.Path, dir, StringComparison.OrdinalIgnoreCase)))
                    found.Add(Inspect(dir, "Steam"));
            }
            return found;
        }

        /// <summary>The path with the real casing of each folder on disk (Steam's libraryfolders.vdf is lowercase).</summary>
        public static string ProperCase(string path)
        {
            if (!Directory.Exists(path)) return path;
            var di = new DirectoryInfo(path);
            if (di.Parent == null) return di.FullName.ToUpperInvariant();
            string parent = ProperCase(di.Parent.FullName);
            var match = new DirectoryInfo(parent).GetDirectories(di.Name).FirstOrDefault();
            return System.IO.Path.Combine(parent, match != null ? match.Name : di.Name);
        }

        public static bool IsGameFolder(string dir) => File.Exists(System.IO.Path.Combine(dir, "isaac-ng.exe"));

        public static GameFolder Inspect(string dir, string source)
        {
            var f = new GameFolder { Path = dir, Source = source };
            f.ExeStamp = ExeStamp(System.IO.Path.Combine(dir, "isaac-ng.exe"));
            f.Supported = f.ExeStamp != null && PayloadSupported.Contains(f.ExeStamp);
            string plugin = System.IO.Path.Combine(dir, PluginFile);
            if (File.Exists(plugin))
            {
                f.InstalledVersion = ExportedStringFromFile(plugin, "MoreSaveSlotsVersion");
                f.Foreign = f.InstalledVersion == null;
            }
            return f;
        }

        /// <summary>Game version for the builds we know, else the raw build stamp.</summary>
        public static string VersionName(string stamp) =>
            stamp == "6B2C6AB9" ? "v1.9.7.21" : stamp == "6B0775BF" ? "v1.9.7.20" : stamp == "6AFE6324" ? "v1.9.7.19" : stamp ?? "?";

        static string ExeStamp(string exe)
        {
            try
            {
                using (var r = new BinaryReader(File.Open(exe, FileMode.Open, FileAccess.Read, FileShare.ReadWrite)))
                {
                    r.BaseStream.Position = 0x3C;
                    r.BaseStream.Position = r.ReadInt32();
                    if (r.ReadUInt32() != 0x4550) return null;
                    r.BaseStream.Position += 4;
                    return r.ReadUInt32().ToString("X8");
                }
            }
            catch { return null; }
        }

        static string SteamFolder()
        {
            foreach (var (hive, key, value) in new[]
            {
                (Registry.CurrentUser, @"Software\Valve\Steam", "SteamPath"),
                (Registry.LocalMachine, @"SOFTWARE\WOW6432Node\Valve\Steam", "InstallPath"),
                (Registry.LocalMachine, @"SOFTWARE\Valve\Steam", "InstallPath"),
            })
            {
                try
                {
                    using (var k = hive.OpenSubKey(key))
                    {
                        var p = k?.GetValue(value) as string;
                        if (!string.IsNullOrEmpty(p) && Directory.Exists(p)) return System.IO.Path.GetFullPath(p);
                    }
                }
                catch { /* no Steam or no access */ }
            }
            return null;
        }

        static IEnumerable<string> SteamLibraries()
        {
            var libs = new List<string>();
            string steam = SteamFolder();
            if (steam == null) return libs;
            libs.Add(steam);
            try
            {
                string vdf = File.ReadAllText(System.IO.Path.Combine(steam, "steamapps", "libraryfolders.vdf"));
                foreach (Match m in Regex.Matches(vdf, "\"path\"\\s*\"([^\"]+)\""))
                    libs.Add(m.Groups[1].Value.Replace("\\\\", "\\"));
            }
            catch { /* single library */ }
            return libs.Distinct(StringComparer.OrdinalIgnoreCase);
        }

        // ------------------------------------------------------------ install / uninstall

        public static bool GameRunning() => Process.GetProcessesByName("isaac-ng").Length > 0;

        static string Documents => Environment.GetFolderPath(Environment.SpecialFolder.MyDocuments);

        /// <summary>
        /// Copies the save files (local folder and Steam Cloud mirror) to Documents\My Games\More Save Slots backups.
        /// Only reads the originals. Returns the backup folder, or null if there was nothing to copy.
        /// </summary>
        public static string BackupSaves()
        {
            string root = System.IO.Path.Combine(Documents, "My Games", "More Save Slots backups", DateTime.Now.ToString("yyyyMMdd-HHmmss"));
            int copied = 0;
            void CopyDats(string from, string to)
            {
                if (!Directory.Exists(from)) return;
                foreach (var file in Directory.GetFiles(from, "*.dat"))
                {
                    Directory.CreateDirectory(to);
                    File.Copy(file, System.IO.Path.Combine(to, System.IO.Path.GetFileName(file)), true);
                    copied++;
                }
            }
            // The game uses <user profile>\Documents, even when Windows redirects "Documents" to OneDrive.
            CopyDats(SaveImport.DefaultFolder, System.IO.Path.Combine(root, "local"));
            CopyDats(System.IO.Path.Combine(SaveImport.DefaultFolder, "Repentogon"), System.IO.Path.Combine(root, "local", "Repentogon"));
            string steam = SteamFolder();
            string users = steam == null ? null : System.IO.Path.Combine(steam, "userdata");
            if (users != null && Directory.Exists(users))
                foreach (var user in Directory.GetDirectories(users))
                    CopyDats(System.IO.Path.Combine(user, "250900", "remote"), System.IO.Path.Combine(root, "cloud-" + System.IO.Path.GetFileName(user)));
            return copied > 0 ? root : null;
        }

        /// <summary>Backs up the saves, then writes the mod. Returns the backup folder (null if there were no saves).</summary>
        public static string Install(GameFolder f)
        {
            if (GameRunning()) throw new InvalidOperationException("Close The Binding of Isaac before installing.");
            if (!IsGameFolder(f.Path)) throw new InvalidOperationException("isaac-ng.exe was not found in " + f.Path);
            if (Plugin == null) throw new InvalidOperationException("This installer has no mod inside (broken download).");
            var now = Inspect(f.Path, f.Source);
            if (!now.Supported) throw new InvalidOperationException("This game version is not supported by this release.");
            if (now.Foreign) throw new InvalidOperationException("There is already a dinput8.dll from another mod in that folder. It was not replaced.");
            string backup = BackupSaves();
            File.WriteAllBytes(System.IO.Path.Combine(f.Path, PluginFile), Plugin);
            return backup;
        }

        /// <summary>Removes the mod. Save files and the mod's settings are never touched.</summary>
        public static void Uninstall(GameFolder f)
        {
            if (GameRunning()) throw new InvalidOperationException("Close The Binding of Isaac before uninstalling.");
            var now = Inspect(f.Path, f.Source);
            if (now.InstalledVersion != null) File.Delete(System.IO.Path.Combine(f.Path, PluginFile));
        }

        // ------------------------------------------------------------ PE export reader

        static string ExportedStringFromFile(string path, string symbol)
        {
            try { return ExportedString(File.ReadAllBytes(path), symbol); } catch { return null; }
        }

        /// <summary>
        /// Reads an exported `const char* symbol` from a 32-bit DLL image on disk without loading it:
        /// export table -> RVA of the pointer -> pointer value (VA at the preferred base) -> string.
        /// </summary>
        public static string ExportedString(byte[] img, string symbol)
        {
            if (img == null || img.Length < 0x40) return null;
            int pe = BitConverter.ToInt32(img, 0x3C);
            if (pe <= 0 || pe + 24 > img.Length || BitConverter.ToUInt32(img, pe) != 0x4550) return null;
            int sections = BitConverter.ToUInt16(img, pe + 6);
            int optSize = BitConverter.ToUInt16(img, pe + 20);
            int opt = pe + 24;
            if (BitConverter.ToUInt16(img, opt) != 0x10B) return null;  // PE32 only (the game is 32-bit)
            uint imageBase = BitConverter.ToUInt32(img, opt + 28);
            uint exportRva = BitConverter.ToUInt32(img, opt + 96);
            int secTable = opt + optSize;

            int Off(uint rva)
            {
                for (int i = 0; i < sections; i++)
                {
                    int s = secTable + i * 40;
                    uint va = BitConverter.ToUInt32(img, s + 12);
                    uint size = Math.Max(BitConverter.ToUInt32(img, s + 8), BitConverter.ToUInt32(img, s + 16));
                    if (rva >= va && rva < va + size) return (int)(rva - va + BitConverter.ToUInt32(img, s + 20));
                }
                return -1;
            }
            string CStr(int off)
            {
                if (off < 0) return null;
                int end = off;
                while (end < img.Length && img[end] != 0) end++;
                return Encoding.ASCII.GetString(img, off, end - off);
            }

            int exp = Off(exportRva);
            if (exportRva == 0 || exp < 0) return null;
            int count = BitConverter.ToInt32(img, exp + 24);
            int funcs = Off(BitConverter.ToUInt32(img, exp + 28));
            int names = Off(BitConverter.ToUInt32(img, exp + 32));
            int ords = Off(BitConverter.ToUInt32(img, exp + 36));
            for (int i = 0; i < count; i++)
            {
                if (CStr(Off(BitConverter.ToUInt32(img, names + i * 4))) != symbol) continue;
                int ord = BitConverter.ToUInt16(img, ords + i * 2);
                uint varRva = BitConverter.ToUInt32(img, funcs + ord * 4);
                int varOff = Off(varRva);
                if (varOff < 0) return null;
                uint va = BitConverter.ToUInt32(img, varOff);
                return CStr(Off(va - imageBase));
            }
            return null;
        }
    }
}
