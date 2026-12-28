# RYDM by waytoojayy

**Make ordinary sounds hit differently.**

RYDM is a creative sound-shaping VST3 for Windows. Its controls use musical language rather than engineering terminology.

## V1 control concept

- **BOUNCE** — transient emphasis / front-edge impact.
- **SAUCE** — sustain and body.
- **CHILLI** — harmonic drive and edge.
- **GROOVE** — envelope response time / feel.
- **JUICE** — parallel density.
- **LEVEL** — output trim.
- **MIX** — dry/wet blend (secondary control).

The product is presented as a creative sound-enhancement instrument, not marketed by its underlying DSP category.

## Build

RYDM uses iPlug2 (zlib-licensed framework) and CMake. Only the VST3 format is built.

Windows build is automated through GitHub Actions. The workflow builds the VST3, packages it into a per-user Windows installer, and uploads the installer EXE as a workflow artifact.

## Installation

The installer places `RYDM.vst3` in:

`%LOCALAPPDATA%\Programs\Common\VST3\RYDM.vst3`

Then rescan plugins in the DAW.

## Status

Early development. Audio DSP, UI, host validation, and installer packaging are being implemented and tested.
