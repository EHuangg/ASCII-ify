# ASCII Filter

An early Windows prototype for a real-time external ASCII display filter.

Current architecture:

- Select the monitor that contains the current foreground window at startup.
- Capture that monitor with DXGI Desktop Duplication.
- Convert the captured image into colored ASCII on the GPU.
- Present the result in a fullscreen, click-through overlay window.

This first version intentionally focuses on the block-to-colored-ASCII pipeline rather than text readability.

## Build

```powershell
cmake -S . -B build
cmake --build build --config Release
```

## Run

```powershell
.\build\Release\ASCIIFilter.exe
```

The app opens a fullscreen overlay on the selected monitor and attempts to exclude its own window from capture to avoid feedback recursion.

Hotkeys:

- `Ctrl+Shift+.` toggles the overlay visibility on and off.
- `Ctrl+Shift+,` toggles the center crosshair on and off.
- `Ctrl+Shift+Q` quits the app.

If the hotkeys do not respond in a game, you can stop the running filter from a second terminal with:

```powershell
.\build\Release\ASCIIFilter.exe --stop
```

## Notes

- The prototype avoids hooks, DLL injection, and process tampering.
- Compatibility with protected content, exclusive fullscreen paths, and anti-cheat environments remains best-effort.
- The current ASCII pass preserves color by tinting each glyph with the average RGB value of its source cell.
