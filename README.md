# More Save Slots

A mod for **The Binding of Isaac: Repentance+** that gives each of the 3 file slots **three save files**: 9 files on one Steam account. **REPENTOGON is not needed.**

- Press **Q / E** on the file select menu to change the file of the selected slot (**LB / RB** on a controller).
- The first file of each slot (**ORIGINAL**) is your normal one, in Steam Cloud if you use it.
- **COPY 2** and **COPY 3** are stored on this PC only, never in Steam Cloud.

Works with the Steam versions **v1.9.7.20** and **v1.9.7.21** on Windows.

## Install

1. Download **`MoreSaveSlotsInstaller.exe`** from the [latest release](https://github.com/maflatv/more-save-slots/releases/latest).
2. Close the game, run the installer, leave your game folder ticked and press **Install / Update**. It backs up your saves first.
3. Start the game from Steam as usual.

To remove it, run the installer again and press **Uninstall**. Uninstalling never deletes saves.

**Manual install:** copy `dinput8.dll` from the release zip next to `isaac-ng.exe`. Delete that file to uninstall. If there is already a `dinput8.dll` there, it belongs to another mod: the two cannot be installed together.

## How to use

On the file select menu, each card has three tabs: **ORIGINAL**, **COPY 2** and **COPY 3**. Select a card and press **Q / E** (or **LB / RB**) to switch its file. The card shows that file's progress, and everything you do with it (play, continue, delete) applies to it only. The choice is remembered for each slot.

A new copy is an empty save: nothing is copied from your original.

## Good to know

- Each file keeps its own unlocks, progress and run in progress.
- **Mod save data is shared** by the three files of a slot.
- COPY 2 and COPY 3 are not backed up by Steam Cloud. Back them up yourself.
- Uninstalling leaves COPY 2 and COPY 3 on your PC. Install again and they are back.
- **After a game update** the mod may not recognise the new version. It then shows a notice, changes nothing and the game runs with your original files until the mod is updated.
- Controller support uses XInput (Xbox controllers, or others through Steam Input). It has not been tested with a physical controller yet: please [report](https://github.com/maflatv/more-save-slots/issues) what you see.
- Online play with the mod installed has not been tested.

## Settings

`more_save_slots.ini`, next to `isaac-ng.exe`:

```ini
[MoreSaveSlots]
Slot1=0      ; file shown by slot 1: 0 = ORIGINAL, 1 = COPY 2, 2 = COPY 3
Slot2=0
Slot3=0
KeyPrev=81   ; Windows virtual-key codes, decimal (81 = Q, 69 = E)
KeyNext=69
```

If something goes wrong, `more_save_slots.log` in the same folder says what the mod did.

## Coming from 1.x (REPENTOGON)

Version 2.0.0 is a different mod: it works **without** REPENTOGON and does not run inside it. If you play with REPENTOGON, stay on [1.0.1](https://github.com/maflatv/more-save-slots/releases/tag/v1.0.1). If you move to 2.0.0 and have files 4-9 from 1.x on this PC, the installer shows **Import my 1.x files…**: tick the ones you want to keep using and they go to COPY 2 / COPY 3 (file 4 → slot 1, COPY 2; 5 → slot 2; 6 → slot 3; 7-9 → COPY 3). Importing is optional: an empty place starts a new file as usual. Achievements, stats and bestiary are copied, not a run left half-way. Nothing is replaced unless you tick it and confirm, a backup is made first, and your 1.x files are not changed. The download contains no save files.

## How it works

`dinput8.dll` is loaded by the game in place of the Windows one and forwards it. The game still sees slots 1-3; the mod only changes the number in the save file names on disk:

| Slot | ORIGINAL | COPY 2 | COPY 3 |
|---|---|---|---|
| 1 | 1 | 4 | 7 |
| 2 | 2 | 5 | 8 |
| 3 | 3 | 6 | 9 |

It does this for `persistentgamedataN`, `gamestateN` and `rerunstateN`, in `Documents\My Games\Binding of Isaac Repentance+`. While a copy is loaded it turns the game's Steam Cloud flag off; `options.ini` always keeps your real setting. It reads no files from and sends nothing to the internet. The tabs are drawn over the game's own menu, with the font read from your installation.

## Build from source

Requirements: Visual Studio Build Tools (MSVC x86, Windows SDK) and, for the installer, ".NET desktop build tools".

```
vanilla\build.bat              builds vanilla\bin\dinput8.dll
vanilla\installer\build.bat    builds vanilla\installer\dist\MoreSaveSlotsInstaller.exe with the DLL embedded
```

The rest of the repository (`src/`, `installer/`, `workshop/`) is the 1.x REPENTOGON plugin.

## Credits

- Made by MaflaTV.
- The Binding of Isaac is by Edmund McMillen and Nicalis. This mod includes none of the game's files.

☕ **Find it useful?** Support me on **[Ko-fi](https://ko-fi.com/maflatv)**. Follow me on [YouTube](https://www.youtube.com/@MaflaTV) · [Twitch](https://www.twitch.tv/maflatv) · [TikTok](https://www.tiktok.com/@maflatv) · [Instagram](https://www.instagram.com/mafla.tv/) · [GitHub](https://github.com/maflatv).

## License

GPL-2.0, see [LICENSE](LICENSE).
