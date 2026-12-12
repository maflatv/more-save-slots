// More Save Slots installer - "Import 1.x files" window.
// Copyright (C) 2026 MaflaTV. GPL-2.0, see LICENSE.

using System;
using System.Collections.Generic;
using System.Drawing;
using System.Linq;
using System.Windows.Forms;

namespace MoreSaveSlotsInstaller
{
    public class ImportForm : Form
    {
        readonly ListView list = new ListView();
        readonly Button import = new Button();

        public ImportForm()
        {
            Text = "Import your 1.x files";
            Font = new Font("Segoe UI", 9f);
            ClientSize = new Size(640, 330);
            FormBorderStyle = FormBorderStyle.FixedDialog;
            MaximizeBox = MinimizeBox = false;
            ShowInTaskbar = false;
            StartPosition = FormStartPosition.CenterParent;

            var intro = new Label
            {
                Text =
                    "These are the files 4-9 you made with More Save Slots 1.x (REPENTOGON) on this PC.\r\n" +
                    "Tick the ones you want to keep using. Leave a file unticked to start a new one in that place.\r\n" +
                    "Achievements, stats and bestiary are copied; a run left half-way is not. Your 1.x files are not changed.",
                Location = new Point(14, 12),
                Size = new Size(612, 52),
            };

            list.View = View.Details;
            list.CheckBoxes = true;
            list.FullRowSelect = true;
            list.HeaderStyle = ColumnHeaderStyle.Nonclickable;
            list.Location = new Point(16, 72);
            list.Size = new Size(608, 200);
            list.Columns.Add("1.x file", 80);
            list.Columns.Add("Goes to", 130);
            list.Columns.Add("Your 1.x progress", 150);
            list.Columns.Add("That place now", 225);
            list.ItemChecked += (s, e) => UpdateButtons();

            import.Text = "Import";
            import.Size = new Size(100, 32);
            import.Location = new Point(416, 284);
            import.Click += (s, e) => Run();
            var close = new Button { Text = "Close", Size = new Size(100, 32), Location = new Point(524, 284), DialogResult = DialogResult.Cancel };
            CancelButton = close;

            Controls.AddRange(new Control[] { intro, list, import, close });
            Reload();
        }

        static string Progress(int? achievements) => achievements == null ? "unreadable" : achievements + " achievements";

        void Reload()
        {
            list.BeginUpdate();
            list.Items.Clear();
            foreach (var slot in SaveImport.Find(SaveImport.DefaultFolder))
            {
                string now = !slot.TargetExists ? "Empty"
                    : Progress(slot.TargetAchievements) + (slot.TargetInUse ? " (would be replaced)" : "");
                var item = new ListViewItem(new[] { "File " + slot.Number, slot.Place, Progress(slot.SourceAchievements), now }) { Tag = slot };
                if (slot.SourceAchievements == null) item.ForeColor = Color.Gray;
                item.Checked = slot.Suggested;
                list.Items.Add(item);
            }
            list.EndUpdate();
            UpdateButtons();
        }

        List<ImportSlot> Chosen() => list.CheckedItems.Cast<ListViewItem>()
            .Select(i => (ImportSlot)i.Tag).Where(s => s.SourceAchievements != null).ToList();

        void UpdateButtons() => import.Enabled = Chosen().Count > 0;

        void Run()
        {
            var chosen = Chosen();
            var replaced = chosen.Where(s => s.TargetInUse).ToList();
            if (replaced.Count > 0 && MessageBox.Show(this,
                    "This replaces the file you have now in:\r\n" + string.Join("\r\n", replaced.Select(s => s.Place)) +
                    "\r\n\r\nA backup is made first. Continue?",
                    Text, MessageBoxButtons.YesNo, MessageBoxIcon.Warning, MessageBoxDefaultButton.Button2) != DialogResult.Yes)
                return;

            var done = new List<string>();
            var failed = new List<string>();
            string backup = null;
            try
            {
                if (Core.GameRunning()) throw new InvalidOperationException("Close The Binding of Isaac before importing.");
                backup = Core.BackupSaves();
                foreach (var slot in chosen)
                {
                    try
                    {
                        SaveImport.Import(slot);
                        done.Add($"File {slot.Number} -> {slot.Place}");
                    }
                    catch (Exception e) { failed.Add($"File {slot.Number}: {e.Message}"); }
                }
            }
            catch (Exception e) { failed.Add(e.Message); }

            string msg = done.Count > 0 ? "Imported:\r\n" + string.Join("\r\n", done) : "";
            if (failed.Count > 0) msg += "\r\n\r\nFailed:\r\n" + string.Join("\r\n", failed);
            if (backup != null) msg += "\r\n\r\nBackup of your saves:\r\n" + backup;
            MessageBox.Show(this, msg.Trim(), Text, MessageBoxButtons.OK, failed.Count > 0 ? MessageBoxIcon.Warning : MessageBoxIcon.Information);
            Reload();
        }
    }
}
