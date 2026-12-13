# HOZY read-only evidence and limits

This investigation inspected the authorized installed copy without changing it,
launching another user's game, bypassing encryption or reusing game assets.
Raw configurations, archive listings, reference images and REA results remain in
ignored local evidence. They are not application resources or distributable files.
No private apartment or private HOZY reference capture is included here.

Official REA 7.0.0, source 22f3292724fdc3f0011ceadfdda230f961cbdb59, ran in
an isolated Node 24.24.0 environment. Its bounded installation snapshot has evidence
ID ev_e926e89c675f61f9612b61e54f7411e6c212692b2818b09e89c0b204ce5c1c5e.
It reports x64 PE headers and installation metadata, not loaded runtime state.
REA's available desktop inspection did not decode Unreal IoStore/cooked materials.
Official repak 0.2.3 reported a V11 pak with an unencrypted index, 4605 entries,
and Oodle compression. Its ordinary get command read the shipped configuration
without a key. Only two configuration files were read out to ignored local evidence.
The loose staged engine configuration contains only a BOM.

| Value or observation | Actual source | Effect in kriv |
| --- | --- | --- |
| DynamicGlobalIlluminationMethod=1; ReflectionMethod=1 | Shipped DefaultEngine.ini, static | Confirm indirect fill/reflections matter; use Cycles transport, not UE code |
| Lumen.HardwareRayTracing=False; TraceMeshSDFs=1 | Same static config | No claim HOZY requires hardware RT or that this was active at runtime |
| Shadow.Virtual.Enable=0; RayTracing=False | Same | Do not infer virtual/RT shadows from packaging names |
| Bloom=True; AmbientOcclusion=True | Same | Reference observations only; no copied post-process stack |
| AutoExposure=True; Method=0; Bias=1.0; ExtendDefaultLuminanceRange=True | Same | Fixed explicit exposure in kriv, not claimed identical auto exposure |
| MotionBlur=True; AntiAliasingMethod=4 | Same | Not copied into static final stills |
| Shadow quality tiers: MaxResolution 1024/1024/2048, tier 3 MaxCSMResolution 4096 | DefaultScalability.ini, static | Quality overrides exist; selected runtime tier unknown |
| Saturated upholstery in shadow, strong sun patch, tight cloth texture, clustered props | Actual official Steam frame supplied by parent, viewed locally | Separate cool fill/directional sun; original fabric and lampshade variation |
| Per-material roughness, camera FOV/DOF, orbit sensitivity, rotation step, input latency | Not recovered or measured | No numeric parity claim; authored values are labelled as such |

No ordinary running-game input trace was captured. A video without input timestamps
would not establish grab latency. Cooked bytecode is not shader source. The current
room still has less geometric and material detail than HOZY; the new profile is a
candidate, not proof of visual parity.

The final backend source actually used is Cycles
21981b16bd43ffe5012c689155d9c470d7ab811c. Its OIIO output is checked by an actual
float reference render; built-in OCIO ACES display is explicitly selected by kriv,
not assumed from the Blender renderer name. See ../INTERIOR_RENDER.md.

Blender UI metrics were read from the official v4.5.15 tag
5afeabba6097c311e11a3845dadf0f709adadeed: default theme roundness 0.2,
widget radius based on widget unit or control height, node BASIS_RAD 0.2 times
widget unit. kriv's own 20-DIP nominal controls/nodes use 4-DIP corners, scaled by
Qt. No GPL Blender implementation, icon or theme source was copied into kriv.
