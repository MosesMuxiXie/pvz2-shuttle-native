from pathlib import Path


def launcher_page():
    source = Path(__file__).resolve().parent / "launcher"
    page = (source / "index.html").read_text(encoding="utf-8")
    for marker, name in (("/* MODEL */", "model.js"), ("/* APP */", "app.js")):
        script = (source / name).read_text(encoding="utf-8")
        if page.count(marker) != 1 or "</script" in script.lower():
            raise ValueError(f"Invalid launcher script insertion: {name}")
        page = page.replace(marker, script)
    return page
