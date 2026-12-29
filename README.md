# hopscii

A 3D platformer that renders as ASCII in the terminal, with random levels. Windows only.

Hop across floating islands, collect coins and reach the glowing gem. Some platforms
move, crumble or launch you upwards, and spiked rollers can be stomped. Before you get
a level, a bot playing by the same physics has to finish it.

## Build

Needs gcc (MinGW-w64) on the PATH and a CPU with AVX2.

```powershell
.\build.cmd
```

This installs `hopscii.exe` in `%USERPROFILE%\.local\bin`. Pass a folder to install it
elsewhere. Close the game first: Windows locks a running `.exe`.

## Play

```
hopscii [--seed N] [--level N] [--demo]
```

| Key | Action |
|---|---|
| WASD / arrows | Move |
| Space | Jump (hold to jump higher) |
| Q / E | Turn the camera |
| R | Retry from the last checkpoint |
| N | New random level |
| P | Pause |
| Esc / Ctrl-C | Quit |

Leave a level untouched for 15 seconds and the bot starts playing. Any key or click
brings your own level back. `--demo` starts that way.

## Develop

- `hopscii --level 10 --selftest 200` generates 200 levels and checks the bot beats each.
- `hopscii --level 3 --seed 21 --shot 120 40 600 [angle]` lets the bot play 600 ticks and
  dumps one frame, one cell per line: character code, text RGB, background RGB. The
  optional angle is 0-5: chase, orbit, side, above, front, trackside.
