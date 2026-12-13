//! Qt adapter to the unmodified CADCraft engine, revision 8273ef22, under MIT.
//! Curves stay analytic/B-spline in Drawing; only display geometry is tessellated.
use cadcraft_engine::{
    doc::{self, Drawing, EntityKind, Space},
    geom::{Spline, Vec2, Vec3},
    render, select, snap,
};
use serde_json::{Value, json};
use std::{
    collections::{HashMap, HashSet},
    ffi::{CString, c_char},
    panic::{AssertUnwindSafe, catch_unwind},
};

const MAX_INPUT: usize = 4 * 1024 * 1024;
fn number(v: &Value) -> Result<f64, String> {
    v.as_f64()
        .filter(|n| n.is_finite() && n.abs() <= 1e6)
        .ok_or_else(|| "Expected a finite number within ±1000000".into())
}
fn point(v: &Value) -> Result<Vec2, String> {
    let a = v
        .as_array()
        .filter(|a| a.len() == 2)
        .ok_or("Expected [x,y]")?;
    // Canonical Plan coordinates are Y-down; CADCraft geometry and text use Y-up.
    Ok(Vec2::new(number(&a[0])?, -number(&a[1])?))
}
fn xyz(p: Vec2) -> Vec3 {
    Vec3::new(p.x, p.y, 0.0)
}
fn scene(v: &Value) -> Result<(Drawing, HashMap<doc::Handle, String>), String> {
    let entities = v
        .as_array()
        .filter(|a| a.len() <= 512)
        .ok_or("Expected at most 512 entities")?;
    let mut d = Drawing::new_metric();
    let mut style = doc::DimStyle::default();
    style.name = "Kriv metres".into();
    style.text_height = 0.012;
    style.arrow_size = 0.008;
    style.ext_offset = 0.004;
    style.ext_extend = 0.008;
    style.text_gap = 0.004;
    style.linear_factor = 1000.0;
    style.decimals = 1;
    style.post = "<> mm".into();
    d.dim_styles.push(style);
    let mut ids = HashSet::new();
    let mut handles = HashMap::new();
    for e in entities {
        let id = e["id"]
            .as_str()
            .filter(|s| !s.is_empty() && s.len() <= 128)
            .ok_or("Expected nonempty id of at most 128 bytes")?;
        if !ids.insert(id) {
            return Err("Duplicate entity id".into());
        }
        let kind = match e["type"].as_str() {
            Some("circle" | "arc") => {
                let center = xyz(point(&e["center"])?);
                let radius = number(&e["radius"])?;
                if !(1e-6..=1e5).contains(&radius) {
                    return Err("Radius must be between 0.000001 and 100000 metres".into());
                }
                if e["type"] == "circle" {
                    EntityKind::Circle(doc::Circle { center, radius })
                } else {
                    let start = number(&e["start"])?;
                    let end = number(&e["end"])?;
                    let sweep = (end - start).rem_euclid(std::f64::consts::TAU);
                    if sweep < 1e-8 || (end - start).abs() >= std::f64::consts::TAU {
                        return Err("Arc must have a nonzero sweep smaller than a full turn".into());
                    }
                    EntityKind::Arc(doc::Arc {
                        center,
                        radius,
                        // Reflection reverses orientation: keep the same canonical arc locus.
                        start: -end,
                        end: -start,
                    })
                }
            }
            Some("spline") => {
                let points = e["control"]
                    .as_array()
                    .filter(|a| (2..=256).contains(&a.len()))
                    .ok_or("Spline needs 2..256 control points")?;
                let control = points.iter().map(point).collect::<Result<Vec<_>, _>>()?;
                let degree = e["degree"]
                    .as_u64()
                    .filter(|d| (1..=11).contains(d) && *d < control.len() as u64)
                    .ok_or("Invalid spline degree")? as usize;
                if control.iter().all(|p| p.dist(control[0]) < 1e-9) {
                    return Err("Degenerate spline".into());
                }
                EntityKind::Spline(Spline::from_control(control, degree))
            }
            Some("dimension") => {
                let a = point(&e["a"])?;
                let b = point(&e["b"])?;
                let at = point(&e["at"])?;
                if a.dist(b) < 1e-6 {
                    return Err("Dimension requires distinct points".into());
                }
                EntityKind::Dimension(doc::Dimension {
                    kind: doc::DimKind::Aligned,
                    defpt: xyz(at),
                    p13: xyz(a),
                    p14: xyz(b),
                    text_mid: xyz((a + b) * 0.5),
                    p15: Vec3::ZERO,
                    p16: Vec3::ZERO,
                    text: String::new(),
                    style: "Kriv metres".into(),
                    measurement: a.dist(b),
                    text_rotation: 0.0,
                    user_text_pos: false,
                    block: None,
                    insertion_point: Vec3::ZERO,
                    overrides: Default::default(),
                    assoc: Vec::new(),
                    marks: Default::default(),
                })
            }
            _ => return Err("Unsupported CADCraft entity type".into()),
        };
        let handle = d
            .add(&Space::Model, Default::default(), kind)
            .map_err(|e| e.to_string())?;
        handles.insert(handle, id.to_owned());
    }
    Ok((d, handles))
}
fn display(drawing: &Drawing) -> Result<render::DisplayList, String> {
    let list = render::build(
        drawing,
        &Space::Model,
        &render::Options {
            // Fixed display tolerance keeps validation and every pointer query on one budget.
            // Engine picking/snaps still use the caller's aperture, independent of this mesh.
            tolerance: 0.00005,
            linetypes: false,
            ..Default::default()
        },
    );
    if list.truncated || list.verts.len() + list.tris.len() > 1_000_000 {
        return Err("CADCraft display budget exceeded".into());
    }
    Ok(list)
}
fn evaluate(input: &[u8]) -> Result<Value, String> {
    if input.len() > MAX_INPUT {
        return Err("CADCraft input exceeds 4 MiB".into());
    }
    let v: Value = serde_json::from_slice(input).map_err(|e| e.to_string())?;
    let (drawing, ids) = scene(&v["entities"])?;
    if v["validate"].as_bool() == Some(true) {
        // Admit scenes against the same budget and tolerance as native canvas refresh.
        display(&drawing)?;
        return Ok(json!({}));
    }
    let cursor = point(&v["cursor"])?;
    let aperture = number(&v["aperture"])?;
    if !(1e-7..=1000.0).contains(&aperture) {
        return Err("Invalid pick aperture".into());
    }
    let list = display(&drawing)?;
    let mut primitives = Vec::new();
    for p in &list.prims {
        let kind = match p.kind {
            render::Kind::Polyline => "line",
            render::Kind::Tris => "triangles",
            _ => continue,
        };
        let points: Vec<_> = list.points(p).iter().map(|p| [p.x, -p.y]).collect();
        if points.iter().flatten().any(|n| !n.is_finite()) {
            return Err("Nonfinite CADCraft display geometry".into());
        }
        primitives.push(json!({"id": ids.get(&p.handle), "kind": kind, "points": points}));
    }
    let picked = select::pick(&drawing, &Space::Model, cursor, aperture)
        .and_then(|h| ids.get(&h))
        .cloned()
        .unwrap_or_default();
    let mut result = json!({"primitives": primitives, "picked": picked});
    if v["snap"].as_bool() == Some(true) {
        let modes =
            snap::mode::END | snap::mode::MID | snap::mode::CEN | snap::mode::QUA | snap::mode::NEA;
        if let Some(hit) = snap::osnap(
            &drawing,
            &Space::Model,
            cursor,
            aperture,
            modes,
            None,
            false,
        ) {
            result["snap"] =
                json!({"point": [hit.point.x, -hit.point.y], "name": hit.name, "mode": hit.mode});
        }
    }
    Ok(result)
}
fn response(input: &[u8]) -> CString {
    let value = match catch_unwind(AssertUnwindSafe(|| evaluate(input))) {
        Ok(Ok(v)) => v,
        Ok(Err(e)) => json!({"error": e}),
        Err(_) => json!({"error": "CADCraft evaluation panicked"}),
    };
    // JSON escapes interior NUL bytes, so this allocation always has one terminating NUL.
    CString::new(value.to_string()).unwrap_or_default()
}
/// # Safety
/// `input` must reference `len` readable bytes; the returned pointer must be freed once.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn kriv_cadcraft_evaluate(input: *const c_char, len: usize) -> *mut c_char {
    if input.is_null() || len > MAX_INPUT {
        return CString::new("{\"error\":\"Invalid CADCraft input buffer\"}")
            .unwrap_or_default()
            .into_raw();
    }
    response(unsafe { std::slice::from_raw_parts(input.cast::<u8>(), len) }).into_raw()
}
/// # Safety
/// `value` is null or an unfreed pointer returned by `kriv_cadcraft_evaluate`.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn kriv_cadcraft_free(value: *mut c_char) {
    if !value.is_null() {
        drop(unsafe { CString::from_raw(value) });
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    fn query(entities: Value, cursor: [f64; 2], aperture: f64) -> Value {
        evaluate(
            json!({"entities": entities, "cursor": cursor, "aperture": aperture, "snap": true})
                .to_string()
                .as_bytes(),
        )
        .unwrap()
    }
    #[test]
    fn circle_analytic_quadrant_and_nearest() {
        let circle = json!([{"id":"c","type":"circle","center":[0,0],"radius":2}]);
        let q = query(circle.clone(), [2.01, 0.01], 0.05);
        assert_eq!(q["picked"], "c");
        assert_eq!(q["snap"]["mode"], snap::mode::QUA);
        assert_eq!(q["snap"]["point"], json!([2.0, 0.0]));
        // With CEN enabled upstream intentionally prefers the centre of the hovered circle.
        let n = query(circle.clone(), [1.45, 1.45], 0.1);
        assert_eq!(n["snap"]["mode"], snap::mode::CEN);
        let (drawing, _) = scene(&circle).unwrap();
        let nearest = snap::osnap(
            &drawing,
            &Space::Model,
            Vec2::new(1.45, 1.45),
            0.1,
            snap::mode::NEA,
            None,
            false,
        )
        .unwrap();
        assert!((nearest.point.len() - 2.0).abs() < 1e-12);
    }
    #[test]
    fn arc_is_clipped_and_endpoint_snaps() {
        let arc = json!([{"id":"a","type":"arc","center":[0,0],"radius":2,"start":0,"end":1.5707963267948966}]);
        assert_eq!(query(arc.clone(), [-2.0, 0.0], 0.05)["picked"], "");
        assert_eq!(
            query(arc.clone(), [2.01, 0.0], 0.05)["snap"]["mode"],
            snap::mode::END
        );
        let rendered = query(arc, [0.0, 0.0], 0.05);
        for p in rendered["primitives"].as_array().unwrap() {
            for xy in p["points"].as_array().unwrap() {
                assert!(xy[0].as_f64().unwrap() >= -1e-10 && xy[1].as_f64().unwrap() >= -1e-10);
            }
        }
    }
    #[test]
    fn dimension_selects_line_not_empty_definition_box() {
        let d = json!([{"id":"d","type":"dimension","a":[0,0],"b":[4,0],"at":[0,1]}]);
        assert_eq!(query(d.clone(), [0.5, 1.0], 0.02)["picked"], "d");
        assert_eq!(query(d, [2.0, 0.5], 0.02)["picked"], "");
    }
    #[test]
    fn plan_boundary_reflects_model_cursor_snap_and_dimension_text() {
        let circle = json!([{"id":"c","type":"circle","center":[1,3],"radius":0.2}]);
        let q = query(circle, [1.001, 3.201], 0.01);
        assert_eq!(q["picked"], "c");
        let p = &q["snap"]["point"];
        assert!((p[0].as_f64().unwrap() - 1.0).abs() < 1e-12);
        assert!((p[1].as_f64().unwrap() - 3.2).abs() < 1e-12);

        let dimension =
            json!([{"id":"d","type":"dimension","a":[0,0.2],"b":[0.2,0.2],"at":[0,0.3]}]);
        let (drawing, _) = scene(&dimension).unwrap();
        let upstream = display(&drawing).unwrap();
        let result = query(dimension, [0.02, 0.3], 0.001);
        assert_eq!(result["picked"], "d");
        // Reflect every real upstream primitive, including glyph outlines/triangles, together.
        // Rendering a font-only transform would leave its picking geometry inconsistent.
        let source: Vec<_> = upstream
            .prims
            .iter()
            .filter(|p| matches!(p.kind, render::Kind::Polyline | render::Kind::Tris))
            .collect();
        let output = result["primitives"].as_array().unwrap();
        assert_eq!(source.len(), output.len());
        assert!(
            source.len() > 4,
            "Dimension text must be present, not just extension lines"
        );
        for (primitive, mapped) in source.iter().zip(output) {
            for (p, xy) in upstream
                .points(primitive)
                .iter()
                .zip(mapped["points"].as_array().unwrap())
            {
                assert_eq!(xy[0].as_f64().unwrap(), p.x);
                assert_eq!(xy[1].as_f64().unwrap(), -p.y);
            }
        }
    }
    #[test]
    fn spline_is_upstream_de_boor_not_control_polygon() {
        let s = json!([{"id":"s","type":"spline","control":[[0,0],[1,2],[2,0]],"degree":2}]);
        assert_eq!(query(s, [1.0, 1.0], 0.02)["picked"], "s");
    }
    #[test]
    fn rejects_unbounded_shapes_duplicate_ids_and_bad_cursor() {
        let c = json!({"id":"c","type":"circle","center":[0,0],"radius":2});
        assert!(scene(&json!([c.clone(), c])).is_err());
        assert!(
            scene(&json!([{"id":"s","type":"spline","control":[[0,0],[1,1]],"degree":99999}]))
                .is_err()
        );
        assert!(
            scene(&json!([{"id":"c","type":"circle","center":[1000001,0],"radius":2}])).is_err()
        );
        assert!(
            scene(&json!([{"id":"a","type":"arc","center":[0,0],"radius":2,"start":0,"end":7}]))
                .is_err()
        );
        assert!(evaluate(br#"{"entities":[],"cursor":[null,0],"aperture":0.01}"#).is_err());
        assert!(evaluate(br#"{"entities":[],"cursor":[0,0],"aperture":-1}"#).is_err());
        assert!(evaluate(&vec![b' '; MAX_INPUT + 1]).is_err());
    }
    #[test]
    fn separate_requests_do_not_retain_previous_geometry() {
        let first = json!([{"id":"c","type":"circle","center":[0,0],"radius":2}]);
        let moved = json!([{"id":"c","type":"circle","center":[10,0],"radius":2}]);
        assert_eq!(query(first, [2.0, 0.0], 0.01)["picked"], "c");
        assert_eq!(query(moved.clone(), [2.0, 0.0], 0.01)["picked"], "");
        assert_eq!(query(moved, [12.0, 0.0], 0.01)["picked"], "c");
    }
    #[test]
    fn validation_rejects_scene_that_exceeds_canvas_display_budget() {
        let entities: Vec<_> = (0..512)
            .map(|i| json!({"id":format!("c{i}"),"type":"circle","center":[0,0],"radius":1000}))
            .collect();
        let request = json!({"entities":entities,"validate":true}).to_string();
        assert_eq!(
            evaluate(request.as_bytes()).unwrap_err(),
            "CADCraft display budget exceeded"
        );
    }
    #[test]
    fn invalid_input_and_owned_ffi_response() {
        for input in [
            b"not-json".as_slice(),
            br#"{"entities":[{"id":"c","type":"circle","center":[0,0],"radius":-2}]}"#,
        ] {
            let s = response(input);
            assert!(serde_json::from_slice::<Value>(s.as_bytes()).unwrap()["error"].is_string());
        }
        let bytes = br#"{"entities":[],"validate":true}"#;
        unsafe {
            let ptr = kriv_cadcraft_evaluate(bytes.as_ptr().cast(), bytes.len());
            assert_eq!(std::ffi::CStr::from_ptr(ptr).to_str().unwrap(), "{}");
            kriv_cadcraft_free(ptr);
            kriv_cadcraft_free(std::ptr::null_mut());
            let ptr = kriv_cadcraft_evaluate(std::ptr::null(), 10);
            assert!(
                std::ffi::CStr::from_ptr(ptr)
                    .to_str()
                    .unwrap()
                    .contains("error")
            );
            kriv_cadcraft_free(ptr);
        }
        assert!(
            scene(&json!([{"id":"d","type":"dimension","a":[0,0],"b":[0,0],"at":[0,1]}])).is_err()
        );
        assert!(
            scene(&json!([{"id":"s","type":"spline","control":[[0,0],[0,0]],"degree":1}])).is_err()
        );
        assert!(
            scene(&json!([{"id":"a","type":"arc","center":[0,0],"radius":1,"start":0,"end":0}]))
                .is_err()
        );
    }
}
