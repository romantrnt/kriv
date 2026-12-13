# Textured furniture and room exchange

## Use a textured model

1. Open or draw a room, then choose **File → Import furniture GLB**. Choose the bundled `woven-chair.glb` or a self-contained glTF 2.0 binary. Select a mesh root and confirm the scale. Placement checks the room and existing objects, and the dialog identifies material fallbacks.
2. Choose **Material Preview** from the viewport shading controls to see the textile under the studio light. Choose **Rendered** for scene lighting. In 3D select the visible chair and drag it with the left button. Use Undo or the Item transform fields for exact positions.
3. Save as `.kriv` and reopen. The original GLB, including supported textures, stays embedded in the room. Export via **File → Export Blender scene** and use Blender's built-in glTF importer. Built-in parquet uses the same repeating image and UVs in the editor and exported GLB. The material colour stays with the room, and each renderer applies its own lighting. Select Material Preview or Rendered in Blender to see the textured materials.

## Edit the material in Item properties

Select an imported or catalog item and open **Properties → Item → Material**. Enter a hex **Colour multiplier** and press Enter. White (`#ffffff`) keeps the source colours. The multiplier is entered in sRGB and applied in linear light to every surface's original colour and texture. Set **Roughness** to 0–1. **Original** keeps the individual values from the model or catalog. An active lamp's emitter follows its light settings.

Edits affect the selected instance and share the document's Undo and Redo history. **Reset material** clears both edits in one step. Save and reopen the .kriv to retain the overlay and original asset. Blender export applies the effective material to each matching primitive and preserves the mapped images. UVs, geometry, placement and embedded source bytes stay intact.

## Interchange scope

- Import static indexed or unindexed triangle geometry, nested static transforms, material slots, vertex colours and UV0. UVs can be floating-point or normalized unsigned 8- or 16-bit coordinates. The colour path combines the material's linear base colour factor, vertex colour and sRGB base-colour image.
- Embedded PNG and JPEG can come from a GLB buffer view or a base64 image URI. External image and buffer paths are rejected. Textures support the standard wrap and filter flags. Supported images up to 4096 pixels per side are decoded with a total limit of 16,777,216 pixels per GLB. The GLB must fit the editor's existing 20 MB import limit.
- Materials with missing UV0, unsupported image formats, alternate UV sets or texture transforms fall back to their base colour factor. Unassigned materials use neutral grey. Alpha is simplified to opaque for imported furniture. Roughness and metallic scalars travel to Blender. The native preview uses an approximate shading model. Normal maps, channel textures, emissive maps, alpha rendering, advanced glTF material extensions, animation and compressed mesh input are outside this workflow.
- The room's parquet takes its tile orientation and scale from world coordinates. It is exported as an embedded PNG with floor UVs. Camera, lights, and room geometry continue through the existing exporter. GLB provides scene exchange. Keep the `.kriv` file for room measurements, original assets, CAD features and constraints.

The included chair and weave are synthetic, generated in Blender with [the fixture script](../tools/qa/make_material_chair.py). The archived guide includes the chair itself. The procedure takes no source room or external textures.
