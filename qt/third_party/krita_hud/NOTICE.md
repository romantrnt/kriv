# Krita circular HUD button

The two `kis_round_hud_button` files are copied unchanged from Krita commit
`5bb9beeeebf9bda4abf61a1c982dd4bea9fc4128`, `libs/ui/widgets/`.
Copyright 2016 Dmitry Kazakov. Both files explicitly carry GPL-2.0-or-later.

SHA256 cpp: a3d6a43d0170461dcd3288cf32d0a87ba680c5e2d8dd1cd226f55b02b5bfd795
SHA256 h: 21adbf81860723526f0d05187f1e3681d011b6a8856495075786e4862bce6df7

`kis_global.h` is a new narrow Qt compatibility helper for their sole dependency
`kisDistance`; it does not import Krita runtime. The real component paints the
radial swatches and provides circular pointer hit testing and hover feedback.
The surrounding kriv palette and brush controls are separate kriv code.

The bundled COPYING is GPL version 3, an allowed later version for these files.
Linking this GPL component makes distribution of the combined experimental
executable subject to GPL-3.0-or-later obligations, including corresponding
source and notices. Original kriv source files retain their existing license.
This isolated branch is a local integration candidate; it does not change the
public release license or authorize publishing a binary. A release integrator
must explicitly resolve distribution and source-delivery obligations.
