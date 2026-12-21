# SPDX-License-Identifier: MIT
# SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

"""Prints a widget blueprint's tree from the exporter's JSON (tools/exporter --json): each widget with its slot (anchors,
offsets, alignment, auto size, z order), and what it draws (brush texture and size, text and font, visibility).
usage: widget_tree.py WB_X.json"""
import json, sys

def ref(value):
    if isinstance(value, dict) and "ObjectName" in value:
        return value["ObjectName"].split("'")[1] if "'" in value["ObjectName"] else value["ObjectName"]
    return value

def main(path):
    exports = json.load(open(path, encoding="utf-8"))
    def find(value):
        # A reference's ObjectPath ends in the export's index in this package ("/Game/.../WB_X.12").
        if not isinstance(value, dict) or "ObjectPath" not in value:
            return None
        tail = value["ObjectPath"].rsplit(".", 1)[-1]
        return exports[int(tail)] if tail.isdigit() and int(tail) < len(exports) else None
    tree = next(e for e in exports if e["Type"] == "WidgetTree" and "WidgetBlueprintGeneratedClass" in str(e.get("Outer")))
    root = find(tree["Properties"]["RootWidget"])

    def describe(widget):
        p = widget.get("Properties", {})
        bits = []
        for key in ("Visibility", "RenderOpacity", "ColorAndOpacity", "Text", "Font", "Justification", "AutoWrapText",
                    "WrapTextAt", "Brush", "WidgetStyle", "MinDesiredWidth", "WidthOverride", "HeightOverride",
                    "RenderTransform", "Padding", "bIsVariable"):
            if key in p:
                v = p[key]
                if key == "Text" and isinstance(v, dict):
                    v = {k: v.get(k) for k in ("Namespace", "Key", "SourceString", "CultureInvariantString", "TableId") if v.get(k) is not None} or v
                if key == "Font" and isinstance(v, dict):
                    v = {"font": ref(v.get("FontObject")), "typeface": v.get("TypefaceFontName"), "size": v.get("Size"),
                         "outline": (v.get("OutlineSettings") or {}).get("OutlineSize"), "material": ref(v.get("FontMaterial"))}
                if key == "Brush" and isinstance(v, dict):
                    v = {"image": ref(v.get("ResourceObject")), "size": v.get("ImageSize"), "draw": v.get("DrawAs"),
                         "margin": v.get("Margin"), "tint": (v.get("TintColor") or {}).get("SpecifiedColor")}
                bits.append(f"{key}={json.dumps(v, ensure_ascii=False)}")
        return " ".join(bits)

    def slot_text(widget):
        slot = find(widget.get("Properties", {}).get("Slot"))
        if not slot:
            return ""
        sp = slot.get("Properties", {})
        keep = {k: sp[k] for k in sp if k not in ("Parent", "Content")}
        return f"[{slot['Type']} {json.dumps(keep, ensure_ascii=False)}]"

    def walk(widget, depth):
        if widget is None:
            return
        print("  " * depth + f"{widget['Type']} {widget['Name']} {slot_text(widget)} {describe(widget)}")
        p = widget.get("Properties", {})
        children = []
        for s in p.get("Slots", []) or []:
            slot = find(s)
            if slot:
                children.append(find(slot.get("Properties", {}).get("Content")))
        if "Content" in p and not p.get("Slots"):
            children.append(find(p["Content"]))
        for c in children:
            walk(c, depth + 1)

    walk(root, 0)

if __name__ == "__main__":
    main(sys.argv[1])
