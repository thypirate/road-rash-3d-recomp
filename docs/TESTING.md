# Test runs

An environment variable overrides a launcher option for one run. It does not
change saved settings. Run from the project folder.

| Variable | Values | What it overrides |
|---|---|---|
| `RR3D_60FPS` | `1`, `0` | Smooth Motion |
| `RR3D_WIDESCREEN` | `16:9`, `21:9`, `4:3` | Widescreen |
| `RR3D_MODELS` | `1`, `0` | Distant Models |
| `RR3D_GEOMETRY` | `1`, `0` | Steady Geometry |
| `RR3D_CONTROLS` | `1`, `0` | Analog Controls |

`1` is the option's default, `0` is the original. With a variable set, the game menu cannot change that option.

The unit tests in `tests/` need no disc. Their compile commands are in `CLAUDE.md`, in the section of each option.
