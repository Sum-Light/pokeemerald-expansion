# Host Debug Controls

These controls are available only in the SDL2 desktop host.

| Command | Keyboard |
| --- | --- |
| Toggle player collision | `F1` |
| Enter `mapgroup mapnum` warp mode | `F2` |

The window title shows the no-clip state. On Windows, press `F2`, switch to the
launching console, enter the two decimal numbers, and press Enter. Console input
runs on a separate thread, so the SDL game loop remains responsive. The reader
collects partial console reads until the line ends, and the game rejects group or
map numbers outside the generated map table before starting the warp.

`F1` bypasses both map-grid collision and object-event collision. These controls
are host-only and do not alter save data or the GBA input path.
