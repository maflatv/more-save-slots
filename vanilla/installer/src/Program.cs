// More Save Slots installer - entry point.
// Copyright (C) 2026 MaflaTV. GPL-2.0, see LICENSE.

using System;
using System.Linq;
using System.Runtime.InteropServices;
using System.Windows.Forms;

namespace MoreSaveSlotsInstaller
{
    static class Program
    {
        [DllImport("kernel32.dll")] static extern bool AttachConsole(int pid);

        [STAThread]
        static int Main(string[] args)
        {
            if (args.Length > 0) return Cli(args);
            Application.EnableVisualStyles();
            Application.SetCompatibleTextRenderingDefault(false);
            Application.Run(new MainForm());
            return 0;
        }

        // Command line (also used for automated tests):
        //   --list                 detected game folders
        //   --status <folder>      game build / mod version of one folder
        //   --install <folder>     back up the saves, then install or update the mod in that folder
        //   --uninstall <folder>   remove the mod from that folder (saves are never touched)
        //   --import-list [saves]  1.x files found and where they would go
        //   --import <4,5,...> [saves] [--replace]   bring those 1.x files over; --replace allows overwriting progress
        static int Cli(string[] args)
        {
            AttachConsole(-1);
            Console.WriteLine();
            Console.WriteLine($"More Save Slots installer - mod {Core.PayloadVersion} (game builds {string.Join(", ", Core.PayloadSupported)})");
            try
            {
                switch (args[0])
                {
                    case "--list":
                        foreach (var f in Core.Detect()) Print(f);
                        return 0;
                    case "--import-list":
                        foreach (var s in SaveImport.Find(args.Length > 1 ? args[1] : SaveImport.DefaultFolder))
                            Console.WriteLine($"{s.Number} | {s.Place} | 1.x {s.SourceAchievements?.ToString() ?? "unreadable"} | " +
                                $"now {(s.TargetExists ? s.TargetAchievements?.ToString() ?? "unreadable" : "empty")}");
                        return 0;
                    case "--import":
                        return Import(args.Skip(1).ToList());
                    case "--status":
                    case "--install":
                    case "--uninstall":
                        if (args.Length < 2) throw new ArgumentException("Missing folder.");
                        string dir = System.IO.Path.GetFullPath(args[1]).TrimEnd('\\');
                        if (!Core.IsGameFolder(dir)) throw new InvalidOperationException("isaac-ng.exe was not found in " + dir);
                        var folder = Core.Inspect(dir, "Command line");
                        if (args[0] == "--install")
                        {
                            Console.WriteLine("Save backup: " + (Core.Install(folder) ?? "nothing to back up"));
                            Console.WriteLine("Installed.");
                        }
                        else if (args[0] == "--uninstall")
                        {
                            Core.Uninstall(folder);
                            Console.WriteLine("Uninstalled.");
                        }
                        Print(Core.Inspect(dir, "Command line"));
                        return 0;
                    default:
                        throw new ArgumentException("Unknown option " + args[0]);
                }
            }
            catch (Exception e)
            {
                Console.WriteLine("Error: " + e.Message);
                return 1;
            }
        }

        static int Import(System.Collections.Generic.List<string> args)
        {
            bool replace = args.Remove("--replace");
            if (args.Count < 1) throw new ArgumentException("Missing file numbers.");
            var numbers = args[0].Split(',').Select(int.Parse).ToList();
            string saves = args.Count > 1 ? args[1] : SaveImport.DefaultFolder;
            var found = SaveImport.Find(saves);
            var chosen = numbers.Select(n => found.FirstOrDefault(s => s.Number == n)
                ?? throw new InvalidOperationException("There is no 1.x file " + n + " in " + saves)).ToList();
            var busy = chosen.FirstOrDefault(s => s.TargetInUse);
            if (busy != null && !replace) throw new InvalidOperationException(busy.Place + " already has a file. Add --replace to overwrite it.");
            // A backup of the real saves; a folder given by hand (tests) keeps its own copies.
            if (args.Count > 1)
                foreach (var s in chosen.Where(s => s.TargetExists)) System.IO.File.Copy(s.Target, s.Target + ".bak", true);
            else
                Console.WriteLine("Save backup: " + (Core.BackupSaves() ?? "nothing to back up"));
            foreach (var s in chosen)
            {
                SaveImport.Import(s);
                Console.WriteLine($"Imported file {s.Number} -> {s.Place}");
            }
            return 0;
        }

        static void Print(GameFolder f) =>
            Console.WriteLine($"{f.Path} | {f.Source} | build {f.ExeStamp ?? "?"} | {(f.Supported ? "supported" : "NOT supported")} | " +
                $"mod {(f.Foreign ? "another dinput8.dll" : f.InstalledVersion ?? "not installed")}");
    }
}
