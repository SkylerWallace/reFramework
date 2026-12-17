"""Render the searchable metadata catalog. Image previews stay local."""
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def render(data, sheet=""):
    template = Path(__file__).with_name("IconBrowser.template.html").read_text(encoding="utf-8")
    return template.replace("/*CATALOG*/[]", json.dumps(data)).replace("/*SHEET*/", sheet)


if __name__ == "__main__":
    docs = ROOT / "docs"
    data = json.loads((docs / "NativeIcons.json").read_text(encoding="utf-8"))
    (docs / "IconBrowser.html").write_text(render(data), encoding="utf-8")
