# Using furniture metadata

The v1 kriv.asset-library manifest accepts an optional behavior on a GLB row. Old rows stay ordinary imported meshes. Names, translated categories and file names never imply a light. If the row contains a SHA-256, kriv compares it with the model bytes when preparing the selection. The saved object keeps catalogId, its own UUID, the asset hash and root index, dimensions, transform and the descriptor. No library path or executable hook is required to use the placed model offline.

A surface lamp can use the following descriptor.

```json
{
  "type": "light",
  "mount": "surface",
  "defaultOn": false,
  "anchorSource": "estimated",
  "emitters": [
    { "position": [0.5, 0.78, 0.5], "intensity": 1.5, "color": "#ffe4b3" }
  ]
}
```

Each position is a fraction of the local bounding box along X, Y and Z. The emitter follows resize and rotation. Use floor, surface, wall or ceiling for mount. A light may use placement instead of mount. When both fields are present they must agree. Use a visible wall face in 3D Planner for wall lights. Ceiling mounting is a hint, not a ceiling constraint. Set anchorSource to material or estimated. There are one to eight emitters per item. Intensity is relative, between 0 and 100. The Rendered view has eight local sources across the entire scene. Cycles and GLB use the full list. Older project-level motion lights keep their original binding. Their world coordinates are converted to local coordinates on the first move. The legacy 128-motion limit is separate from per-instance descriptors.

For a plain imported mesh use Attach light in Item. Click to select the light and drag to place it. Switch power with Alt-click in 3D Planner or with the Item switch. The colour control for manually added lights is in kelvin. Detaching a light leaves the mesh and finish intact.

A textile variant can use the following descriptor.

```json
{
  "type": "textile",
  "state": "flat",
  "placement": "floor",
  "familyId": "linen-example",
  "turn": 0
}
```

Use flat on the floor or wall, rolled or folded on the floor. The turn metadata (0 or 90) describes the authored GLB. It is never applied a second time. Hang on wall and Lay on floor reorient the same flat mesh, retaining its UVs and identity. A floor textile is not a solid support. Variants of the same family are grouped within one library. Choose a mesh in the library, then use Replace selected textile to update just that instance or Place to create another one. Replacement keeps its identity, user scaling and finish. Only the chosen asset is required at reopen. Selecting a different authored mesh requires the source library to be available.

For an upright framed print use `"behavior": {"type":"decor","placement":"wall"}`. A descriptor containing just `"placement":"wall"` is also accepted. Author the mesh upright with local +Z facing out from its back, Y up. Drop on a visible wall face in 3D Planner. A flat textile uses its separate textile descriptor. For imported geometry without metadata, use Hang on wall in Properties. The stored placement is a transform, not a parametric dependency on future wall edits.

Only public test meshes are used by the checks. The woven-chair fixture used for schema tests is a transform and UV probe, not an example of a realistic lamp or rug.
