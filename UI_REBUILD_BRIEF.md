# RYDM — Product and UI Rebuild Brief

## Product intent

RYDM by waytoojayy is a professional audio-dynamics VST3 effect for music production. Its core purpose is to shape transient energy and the decay/release of sounds without introducing clicks, pops, unwanted pumping, or unrelated frequency-band movement.

The visual editor is intentionally being removed from the current codebase. This is a clean separation, not a reduction of audio functionality. The audio engine and all host parameters must remain functional and automatable while a new editor is designed and implemented independently.

## Audio behaviour that must be preserved

- Individual Track mode: one shared SAUCE, BOUNCE and TAIL control set, with frequency targeting LOW, MID, HIGH or ALL; retain the existing saturation control.
- Full Track mode: independent LOW, MID and HIGH processing sections. Each band has its own SAUCE, BOUNCE and TAIL values and its own Sharp / Medium / Slow response selections.
- SAUCE shapes transient level.
- BOUNCE controls tail duration. Zero remains neutral; negative values tighten/shorten; positive values lengthen.
- TAIL shapes the release contour. It is not a second Bounce control.
- Sharp / Medium / Slow selections remain distinct response-time/contour choices.
- Stereo detection is linked within each band. Detector and tail state are independent between bands.
- A transient in one band must not change the dynamics state of another band.
- New transients must not produce audible discontinuities. Keep regression tests for retrigger clicks and band isolation.
- Preserve host parameter names, IDs, ranges, automation/state compatibility unless a deliberate migration is designed and tested.

## Visual direction for the future editor

Use a restrained, premium, dark cinematic instrument/effect aesthetic. The established visual reference is a close-up neon guitar in a dark room, with a matte/stoic background rather than a loud or glossy hero image. Glass surfaces should be clear and controlled, with subtle chromatic displacement/refraction concentrated around edges. The background must remain visible and must not compete with the controls.

Do not invent decorative elements that obscure function. Use deliberate hierarchy, consistent spacing, legible typography, readable labels, meaningful control grouping, restrained highlights, realistic depth and subtle shadows. Every visual element must support operation or brand identity.

### Confirmed RYDM visual specification

- Overall: dark cinematic, matte black/charcoal, restrained burnt-orange accents, premium and stoic. Preserve generous negative space; empty space is intentional.
- Composition: asymmetrical/editorial, with varied element sizes. The waveform reactor is integrated into the composition rather than forced into the centre.
- Branding: RYDM logo at top-left in Unbounded; "by waytoojayy" at top-right in Indie Flower, with "by" smaller than "waytoojayy". Knob names and labels use Montserrat.
- Hierarchy: RYDM logo first, creator signature second, control labels third. Visually, the waveform reactor is first, knobs second, all other elements third.
- Background: almost entirely matte black/charcoal; any gradients or atmospheric lighting are barely perceptible.
- Glass: selectively mix clear and smoked glass. Use noticeable, uneven/wavy refraction rather than smooth generic edge blur. A subtle liquid-glass ripple spreads and fades only when the cursor approaches/interacts; glass remains still otherwise. Background blur is limited to the area behind glass elements. Add subtle chromatic aberration around glass edges and extremely faint ambient reflections around panel edges; no obvious light spill.
- Shadows: tight contact shadows, not floating drop shadows.
- Burnt-orange glow: adaptive—faint at idle, stronger during interaction/audio activity. Knobs have no idle glow; when hovered/adjusted, the orange indicator brightens and a thin orange activity ring appears.
- Knobs: matte black, sculpted 3D treatment, smooth faces with subtle edge micro-texture, realistic contact shadows, burnt-orange indicator. Parameter value appears above a knob only while it is being adjusted, then disappears.
- Reactor: frameless, floating directly over the background. One shared display with overlapping input/output waveforms: input muted grey, processed output burnt orange. Use glowing outline waveforms. It must show continuous real-time signal movement and distinct transient peaks with actual tail decay. During silence, show only a gentle breathing idle glow, not fabricated audio activity.
- Reactor width adapts between modes. Keep negative space around it.
- Individual Track: large, spacious controls with room for the reactor.
- Full Track: three vertical LOW / MID / HIGH columns; each band has its own SAUCE, BOUNCE and TAIL plus its response sub-options.
- Mode switching: smooth, restrained transition between distinct layouts; transitions should be subtle and responsive.
- These visual requirements do not authorize substituting simulated waveform data for actual audio. Use a safe audio-to-UI bridge; never block the audio thread.

## Required code ownership and module map for the future UI

The editor must be rebuilt as separate modules so a developer can identify and change a visual feature without hunting through DSP code.

| Module (proposed) | Owns | Changes should be made here |
|---|---|---|
| `RYDMEditor.cpp/.h` | Editor creation, control attachment, screen composition, mode-dependent visibility and layout orchestration | Which elements exist, their grouping, and when they appear |
| `RYDMLayout.h` | Coordinates, dimensions, alignment, margins, responsive/scaling rules and layout constants | Element position, size, spacing and arrangement |
| `RYDMTheme.h` | Font families/sizes/weights, text colours, panel colours, borders, radii, accent colours and shared style tokens | Typography, palette and global visual style |
| `RYDMControls.cpp/.h` | Custom knob, switch, meter, tab and other reusable control drawing/interaction | Knob appearance, pointer, value arc, hover/active states and control-specific effects |
| `RYDMAssets.cpp/.h` | Image loading, resource IDs, asset validation, caching and fallback behaviour | Background image, knob PNGs, icons, textures and asset replacement |
| `RYDMCompositing.cpp/.h` | Layer ordering, opacity, blur behind glass, uneven refraction, cursor-triggered ripple, chromatic edge effects, reflections, blend modes and clipping | Glass appearance, transparency and visual layering |\n| `RYDMReactor.cpp/.h` | Input/output waveform capture bridge and custom waveform rendering | Actual signal display, transient peaks, release tails, idle breathing and waveform styling |
| `RYDMDSP.h` | Audio algorithms and DSP state only | Audio response and signal processing; never visual styling |
| `RYDM.cpp` | Plugin parameters and audio processing | Parameter definitions and ProcessBlock; keep editor drawing out of this file |

These are proposed boundaries for the UI implementation, not files that currently exist. Add a dedicated `RYDMReactor.cpp/.h` module for the audio-reactive waveform control and its UI-thread rendering. Do not create a monolithic editor file that mixes layout, image loading, typography, custom drawing and DSP.

## Line-specific change guidance required during development

For every requested visual or functional adjustment, explain:
1. The exact file and class/function responsible.
2. The exact line range or unique code block to locate (line numbers must be checked against the current commit; do not guess).
3. The exact property/value to change and the replacement value or code.
4. What that change affects visually or behaviourally.
5. Whether it affects other controls, scaling, host automation, DSP, CPU use or resource loading.
6. How to verify the result and what regression test/build is required.

Examples:
- "Move the LOW column 12 px left" → identify the LOW column's layout constant in `RYDMLayout.h`; do not edit DSP.
- "Change the label font" → identify the label typography token in `RYDMTheme.h`; do not change individual labels unless an exception is intended.
- "Add a soft shadow behind the glass panel" → identify the panel layer in `RYDMCompositing.cpp`; specify blur radius, opacity, offset and clipping.
- "Replace the background" → identify the asset declaration/loading path in `RYDMAssets.cpp/.h`, specify supported format, dimensions, resource registration and fallback.
- "Change the knob pointer" → identify the knob renderer and pointer asset/transform in `RYDMControls.cpp/.h`.
- "Change how Bounce sounds" → identify the relevant parameter/DSP path in `RYDM.cpp` and `RYDMDSP.h`; do not edit the editor.

Always inspect the current source before giving line numbers. If the line has moved, provide the current line range, not an obsolete one. Prefer named constants and design tokens over scattered magic numbers.

## Engineering constraints

- Keep DSP and editor dependencies one-way: the editor may display/control parameters, but DSP must not depend on editor classes or graphics resources.
- The plugin must remain usable in a host even if a visual asset is missing. Asset failures must not crash audio processing.
- Avoid expensive image effects in the real-time audio thread. All visual work belongs on the UI thread.
- Keep host automation and state serialization independent of control layout.
- Add focused tests for DSP behaviour and verify Windows VST3 compilation after changes.
- Do not report a successful build unless CI passes for the exact commit being delivered.

## Current clean-slate status

The custom editor code and Windows image-resource registration are being removed. The background and knob image files may remain in the repository as visual reference assets, but they are not compiled or loaded by the current no-editor build. The next UI phase should start from the modular boundaries above.
