# Repository maintenance

The published v0.4.2-alpha download uses Godot. The Qt candidate lives in `qt/` and shares the version 1 room format and synthetic demo with the earlier implementation. The Godot checks in `check.yml` and the Qt package exercise in `qt.yml` cover separate entry points. Qt CI builds and tests an extracted Linux archive. Its workflow does not create tags or releases.

[Qt packaging workflow](../.github/workflows/qt.yml) · [Godot checks](../.github/workflows/check.yml)

The public repository remains `romantrnt/kriv`. Keep the existing history, tags and release downloads. After the Qt candidate is independently accepted, apply the following GitHub settings:

- Set the About description to “Draw measured rooms, place furniture, check clearances, and render interiors on Linux.”
- Set topics such as `floor-plan`, `interior-design`, `qt`, `opengl`, `gltf` and `linux`.
- Change the default branch or required checks only after the candidate is merged and both Actions jobs pass on the merged commit.
- Publish the accepted Qt archive and checksums using a new version tag. Keep v0.4.2-alpha and its existing assets available from Releases.
- Use an actual readable application screenshot for social preview if needed. The source repository already contains the application mark and review screenshots.

The reference pass looked at the release and build entry points in [metuxa](https://github.com/romantrnt/metuxa), the released-versus-local support notes in [wwatcher](https://github.com/romantrnt/wwatcher), and the screen-first install path in [zipsearch](https://github.com/romantrnt/zipsearch). kriv uses an original mark and its own application captures.


The asset audit checked both static references and the catalog's dynamic icon lookup. The archived Godot screenshots and mascot remain in the release guide. The three unused Godot command/hover/pressed textures and their import sidecars are gone from the candidate checkout. The published tag still contains its original files.
