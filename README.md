# FPS Booster

FPS Booster raises the built-in frame rate cap in **Call of Duty: Infinite Warfare** on PC and lets you change it while you play.

It removes a limit rather than making the game run faster: you will only see higher frame rates if your hardware can render them.

> [!TIP]
> **For the smoothest result, pair FPS Booster with your graphics driver's frame generation:**
>
> - **NVIDIA (RTX 40 and 50 series):** turn on **Smooth Motion** for the game in the NVIDIA App.
> - **AMD (Radeon RX 6000 series and newer):** turn on **AMD Fluid Motion Frames** in AMD Software: Adrenalin Edition.
>
> Both can roughly double the frame rate you see. Set the cap to a frame rate your GPU can hold steadily, such as 60 to 120, and turn off V-Sync in the game. Generated frames add a little input delay and can cause small visual artifacts, so turn the feature off if you notice either.

> [!WARNING]
> FPS Booster changes a value in the running game's memory. This may break the game's terms of service or trigger anti-cheat. Use it offline, and at your own risk.

## Features

- **In-game slider:** press `Ctrl+Tab` to set the cap from 30 to 300 FPS, or Unlimited (1000).
- **Stays applied:** the cap is restored when the game resets it between modes.
- **Remembers your choice** between sessions.
- **Checks before it writes:** if the game's memory doesn't look as expected, nothing is changed.
- **System tray icon** with a Quit option.
- **Diagnostic log** that records changes, errors and the game's exit code.

It doesn't modify game files, use the network or add itself to startup.

## Requirements

- 64-bit Windows 10 or 11
- Call of Duty: Infinite Warfare, version 1.2 (tested with the Steam release)
- The game set to windowed or borderless mode, so the slider can appear over it

## Usage

1. Download `FPS-Booster.exe` from this repository's Releases page and put it in a folder of its own.
2. Run it. An icon appears in the system tray, possibly under hidden icons.
3. Start the game and load a mode. The cap isn't applied at the main menu, because the game hasn't loaded the setting yet.
4. Press `Ctrl+Tab` to open the slider, and `Esc` to close it and save.

The cap starts at Unlimited. If your frame rate jumps around, choose a cap your GPU can hold steadily.

To exit, click the tray icon and choose **Quit**. The game keeps the current cap until it changes mode or restarts.

## Files

Both are created next to the program:

| File | Purpose |
|---|---|
| `FPS-Booster.ini` | Your saved cap |
| `FPS-Booster.log` | Activity and errors; a new file is started at 1 MB |

To uninstall, quit the program and delete its folder.

## Troubleshooting

| Problem | What to try |
|---|---|
| `Ctrl+Tab` does nothing | Switch the game from fullscreen to borderless. Check the log in case another program is using the shortcut. |
| The log says `Nothing written: unexpected data` | Your game version is probably different and isn't supported. |
| The log says `error 5` | The game has higher privileges. Run FPS Booster as administrator. |
| The frame rate is still limited | Check V-Sync, the graphics driver's frame rate limit and any overlay limits. |
| Antivirus or SmartScreen warns about it | The program is unsigned and edits another program's memory, which can trigger warnings. You can review the source and build it yourself. |

When reporting a problem, include `FPS-Booster.log`.

## Building from source

Install the [Visual Studio Build Tools](https://visualstudio.microsoft.com/downloads/) with the **Desktop development with C++** workload. Then open **x64 Native Tools Command Prompt for VS** in this folder and run:

```bat
rc FPS-Booster.rc
cl /O2 /MT /EHsc /utf-8 /DNDEBUG /D_CRT_SECURE_NO_WARNINGS Source.cpp FPS-Booster.res /Fe:FPS-Booster.exe /link /SUBSYSTEM:WINDOWS user32.lib gdi32.lib comctl32.lib shell32.lib
```

## Credits

Based on [iw-fps-unlocker](https://gitlab.com/TacoCake/iw-fps-unlocker) by TacoCake, which found the frame rate setting and the original method for changing it.

## License

Licensed under the GNU Affero General Public License v3.0. See [LICENSE](LICENSE). If you distribute a modified version, you must make its source available under the same license.

FPS Booster is an unofficial project. It is not affiliated with or endorsed by Activision or Infinity Ward. Call of Duty is a trademark of Activision Publishing, Inc.
