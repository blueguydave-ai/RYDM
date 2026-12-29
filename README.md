# RYDM by waytoojayy

**Make ordinary sounds hit differently.**

RYDM is a Windows VST3 sound-shaping effect with two processing modes.

## Track modes

### Individual Track
One shared SAUCE, BOUNCE and TAIL control set, with a LOW / MID / HIGH / ALL frequency selector. Each control has SHARP / MEDIUM / SLOW response options.

### Full Track
Independent LOW, MID and HIGH processing. Each band has its own SAUCE, BOUNCE and TAIL values, and each of those controls has its own SHARP / MEDIUM / SLOW response selector. Detection is stereo-linked inside each band; the three bands maintain independent detector and release states.

## Controls
- **SAUCE** — transient level / attack emphasis.
- **BOUNCE** — release duration and amount.
- **TAIL** — release contour.
- **SHARP / MEDIUM / SLOW** — response profiles for each control.
- **SATURATION** — harmonic drive.

Full Track's band-specific parameters are individually exposed to the host for automation and editing.

## Build
RYDM uses iPlug2 and CMake. The GitHub Actions workflow runs DSP regression tests, compiles the Windows VST3, stages the bundle, and packages a Windows installer.

## Installation
The installer places RYDM.vst3 under the system VST3 directory:

C:\\Program Files\\Common Files\\VST3\\RYDM.vst3

After installation, rescan VST3 plugins in the DAW.
