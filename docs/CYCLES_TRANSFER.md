# Standalone PNG display transfer

For the standard profile the pinned standalone Cycles runtime used by this workbench writes scene-linear
Combined values to an 8-bit PNG while the PNG metadata declares sRGB. A real
emissive reference at linear 0.18 produced RGB 46,46,46; correctly encoded sRGB is
approximately 118,118,118. This explains the overly dark saved image without
changing any scene light, material, aperture or exposure.

The native render reader now normalises the image once, on its worker thread,
from linear-sRGB primaries to the sRGB display transfer using Qt colour-space
conversion. Both the preview and the atomically saved destination use this same
normalised image. The renderer's temporary raw PNG is not copied to the user
output. Existing cancellation, overwrite and retry handling remains in place.

`KRIV_CYCLES_PNG_ENCODING` declares the runtime's output contract:

- `linear` (default): the verified pinned runtime described above.
- `srgb`: use this for a different runtime that already encodes sRGB; skip the
  conversion rather than applying gamma twice.

Other values fail explicitly before rendering. The PNG metadata alone cannot
choose between these contracts because the affected runtime tags linear bytes
as sRGB. An external runtime should be calibrated with the provided test.

CTest `cycles-display-transfer` checks black/white/alpha, no double conversion,
and an actual CPU-rendered emissive reference. It exports a constant radiance
reference independent of lighting, launches standalone Cycles without DISPLAY
or WAYLAND_DISPLAY, and checks the declared raw value and corrected saved PNG.
The change uses no new image library or copied renderer code.

The interior profile requests a scene-linear EXR instead. OpenImageIO reads the
declared colour channels. OpenColorIO applies one stop of exposure and the ACES
1.0 SDR Video view for sRGB via the built-in studio configuration. Both profiles
save the same display image shown in the dialog. The interactive raster preview
and the CPU path tracer use different light and shadow calculations.
