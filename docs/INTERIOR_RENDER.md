# Interior rendering candidate

The Planner and the other workspaces use one prepared scene and one final
backend: standalone Cycles. Interior lighting is an opt-in presentation in the
shading popover. Standard presentation remains available. It does not replace
geometry, wall layers, object materials or lighting graphs.

## Ordinary route

Open a room, choose 3D View, then View > Place camera. On the plan click a point
inside the room, then the direction to look. Points within solid walls are
rejected. Esc cancels without a document edit. The camera starts at 1250 mm.
Inside Frame selection changes the gaze, keeping the camera position fixed;
deselecting does not move it. The inside view keeps the physical walls visible.
Fit room returns to the external CAD orbit. Orbit gestures turn the inside
camera; pan and wheel translate it subject to room/wall endpoint checks.
These checks are not a continuous swept camera or furniture collision solver.

Choose Daylight, Overcast or Evening in the shading popover or Properties >
Lighting. In 3D this switches to Rendered shading to preview the light in
the viewport. Compare with Rendered (Alt+3 by default) returns to the previous
shading. Editing lighting in Plan keeps the 2D view. Window light adds controls
for exposure, daylight and lamps. None of these previews starts a final render.

In 3D Planner, click a lamp to select it. Alt-click to switch it without
changing your selection or camera; the Item switch does the same. In Material
Preview, Planner adds local lamps to the studio rig. Free keeps a neutral
studio preview. Rendered shows the room lighting in either mode. Wireframe
and Solid are not lighting previews.

Use Render image to choose a PNG path and render. Samples, threads and
optical controls are under Advanced. This is the same final renderer in
Planner, Shading and CAD.

Advanced exposes vertical field of view, eye height, focus distance and f-stop.
Focus target uses the selected object's centre, or the view target. Focus is in
metres internally (millimetres in the UI). With the defined 24 mm vertical sensor,
`focal length = 0.012 / tan(vertical FOV / 2)` and
`aperturesize = focal length / (2 * f-stop)`, in metres. Zero aperture disables
DOF. A 50 mm lens at f/2.8 therefore exports an 8.929 mm aperture radius.
In 3D choose **View → Save camera view**, then save the document. One bookmark
holds the framing, field of view, focus and aperture. Saving over it or removing
it supports Undo. Use **View → Recall camera view** from Plan or 3D after opening
the file. Navigation alone never changes the bookmark. A wall edit can make an
inside view inaccessible. Recalling it then leaves the current camera in place.

## Imported lamps in the viewport

A version 1 library can specify a luminous patch on a shade separately from
the source that lights the room. For example, a neutral bulb behind a warm
shade can have this entry in `behavior.emitters`:

```json
{
  "position": [0.5, 0.69, 0.5],
  "color": "#FFFFFF",
  "intensity": 1.8,
  "diffuser": {
    "material": "Lacquer",
    "materialOccurrence": 0,
    "color": "#FF521F",
    "strength": 0.85
  }
}
```

- `color` uses sRGB `#RRGGBB`; the light is evaluated in linear space.
  The shade inherits the source colour if its own colour is omitted.
- `material` matches the GLB material name exactly. Optional
  `materialOccurrence` counts contiguous runs of that name in the imported
  root from zero. Adjacent triangles in one material slot form a single run.
  Omit the index to match all runs. The example leaves a pedestal in a later
  run of the same lacquer unlit apart from reflected light.
- To isolate part of a single run, add both `"min": [0, 0.57, 0]` and
  `"max": [1, 1, 1]` inside `diffuser`. These local XYZ bounds use the same
  unit box as `position`, with Y increasing from the base. Each minimum must
  be less than the corresponding maximum. The bounds and run filter combine.
- `strength` ranges from 0 to 4, default 1. The patch is active only while
  the lamp is on. A missing patch or unmatched material leaves the original
  surface alone; the light still illuminates the room. No tint is inferred
  from furniture paint.

The patch is a real-time material effect, not another point light. It does
not change geometry, add lights to a scene export or bake emissive textures.
The viewport still shades nearby objects with at most eight local sources.
An imported lamp's behaviour is embedded in the project: replace an older
instance from the updated library to pick up a changed catalogue profile.

## Saved scene lighting

In **Properties → Lighting**, click the stack next to **Preset**. Choose
**Save current** to keep a named lighting setup for other rooms. **Export**
writes a local lighting-only JSON. Use **Import** or drop it onto the list.
Selecting or importing a setup does not change the room. **Apply** recalls
the time of day, look and active Window light controls in one undoable edit
without switching views. To see the result in 3D, choose Rendered.

Neutral leaves the receiving room's inactive window settings alone. Lighting
presets never replace the room's **Save copy** slot, lighting graph, fixtures
or camera. If **Look** shows **Interior lighting** without any window controls,
choose **Neutral** or **Window light** before saving a preset. Full Photo
profiles belong in **F12 → Render presets**.

## Photo presets

Press **F12**, choose the time and lighting style and open **Advanced** for
size, samples, ceiling, grain reduction and optics. **Render presets → Save
current** creates a named copy without changing the room. **Export** writes a
local JSON file. Use **Import** or drop a single JSON onto the preset list.
Neither action applies it. A duplicate name gets a suffix.

**Apply** changes project lighting in one undoable edit and recalls the saved
Photo controls. It does not replace the lighting graph, move the camera or
change the output path, temporary folder or CPU allocation. Version 2 includes
**Interior ceiling** and **Reduce grain**. These are final-image settings,
not live preview effects. Version 1 files leave both switches as they are;
a lighting-only file also leaves the lens, samples and dimensions alone.

## Lighting and display

The original standard preset parameters and corrected standard PNG transfer are
preserved. Interior presets add a cool environment fill, an independent backdrop,
a narrow daylight sun, broader local light sources and original subtle procedural
fabric/lampshade variation. User-assigned material textures override that variation.
These are authored kriv parameters, not recovered HOZY material values.
The interactive OpenGL view remains an approximation of the final Cycles lighting.

Interior output is float scene-linear EXR. OpenImageIO reads the unchanged float
pixels; OpenColorIO applies a documented display/view once:

- Built-in config: `studio-config-v2.2.0_aces-v1.3_ocio-v2.4`
- Source: `Linear Rec.709 (sRGB)`
- Display: `sRGB - Display`
- View: `ACES 1.0 - SDR Video`, with explicit +1 EV before the transform

This is not Blender AgX. The standard path still applies its existing single
linear-to-sRGB conversion. The calibration exports one real Cycles EXR and derives
both views from exactly those float samples. At 0.18 linear the observed 8-bit
values are sRGB 118, ACES at 0 EV 91, and the interior profile at +1 EV 140.
No extra gamma is applied after the OCIO display transform.

## Reproduce

Build with Qt 6, OCCT, OpenColorIO and OpenImageIO. The native test routes are
`--test-photo-camera DIR`, `--verify-interior DIR`, `--verify-object-nodes DIR`,
`--verify-light-nodes DIR` and the existing wall-layer/native regressions.
Use a new output directory and a private display/profile. Interior QA uses only
the canonical public demo and an added synthetic partition; it exercises real
menus, plan clicks, physical light clicks, Undo, save/reopen, CPU output and focus.
`KRIV_INTERIOR_QUICK=1` reduces render resolution/samples for iteration, not quality
claims. Final acceptance must use the packaged binary without that flag.

For the native on/off comparison without a final render, run
`KRIV_PLANNER_FIXTURE_QA=1 kriv-qt --verify-workspace DIR` with the default
demo and a clean profile. This writes an original test GLB and compares
the shade, pedestal and tabletop in the same live camera view.

### Light distribution

Select a fixture in Properties. **Original light** uses the catalogue emitters.
**Spot down**, **Spot up** and **Spot forward** use a 70° cone. Forward follows
local +Z, facing into the room when mounted on a wall. **Ember diffuser** gives
just this instance an orange-red, omnidirectional light. Resetting to Original
light preserves the source data. These choices are stored on the item and undo
independently of the finish. An opaque red surface does not select a red bulb.

For a shaped shade, place the emitter inside its opening. In each
`behavior.emitters[]` add both `"direction":[0,-1,0]` (local axes, nonzero)
and `"coneDegrees":70` (full angle between 4° and 170°). Without the pair the
source remains a point light. The live view applies the cone to direct illumination
for up to eight active sources. It does not ray trace arbitrary housings or infer
the opening from a mesh. Cycles uses the actual shade geometry and native spot
light. The glTF export uses KHR_lights_punctual. The viewport uses the angular
falloff of [Cycles spot lights](https://github.com/blender/cycles/blob/21981b16bd43ffe5012c689155d9c470d7ab811c/src/kernel/light/spot.h)
(Blender Foundation, Apache-2.0).
