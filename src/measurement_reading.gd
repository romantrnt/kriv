extends RefCounted

static func reading(text: String, wall: int, selection_revision: int, reference: String) -> Dictionary:
 var value: Variant = text.strip_edges()
 if value.begins_with("{"):
  var payload: Variant = JSON.parse_string(value)
  if not payload is Dictionary:
   return {}
  value = payload.get("millimetres")
 elif value.ends_with("mm"):
  value = value.trim_suffix("mm").strip_edges()
 if value is String:
  if not value.is_valid_float():
   return {}
  value = value.to_float()
 if not (value is float or value is int) or not is_finite(float(value)) or value < 200 or value > 85000:
  return {}
 return {"metres": float(value) / 1000, "wall": wall, "revision": selection_revision, "reference": reference}

static func applies(reading_value: Dictionary, wall: int, selection_revision: int, reference: String) -> bool:
 return not reading_value.is_empty() and reading_value.wall == wall and reading_value.revision == selection_revision and reading_value.reference == reference
