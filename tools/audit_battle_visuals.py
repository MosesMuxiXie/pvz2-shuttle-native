"""Inventory each battle and capture representative Windows scenes for visual review."""

from __future__ import annotations

import argparse
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
import csv
import itertools
import json
import os
from pathlib import Path
import re
import subprocess

from PIL import Image


ROOT = Path(__file__).resolve().parents[1]
VISUALS = ROOT / "content" / "visuals"
GEN = ROOT / "native" / "generated"
RTID = re.compile(r"RTID\(([^@\s)]+)@([^\s)]+)\)")
NAMESPACES = {"PlantTypes": "plant", "ZombieTypes": "zombie", "GridItemTypes": "grid"}
LANE_ROUTES = {"lane", "conveyor", "vasebreaker"}
ANDROID_FRAMES = {
    "egypt_2": "android-egypt-2.png",
    "egypt_6": "android-egypt-6.png",
    "beach_15": "android-beach-15.png",
}


def read(path):
    return json.loads(path.read_text(encoding="utf-8-sig"))


def plain(value):
    match = RTID.fullmatch(value) if isinstance(value, str) else None
    return match[1] if match else value


def groups(value):
    if isinstance(value, dict):
        for key, item in value.items():
            if key in {"type", "plant", "item"} and isinstance(item, str):
                yield key, item
            else:
                yield from groups(item)
    elif isinstance(value, list):
        for item in value:
            yield from groups(item)


def pc_types(level, mechanics, campaign):
    plants = set(level.get("deck", [])) | set(campaign.get("chosenCards") or [])
    plants.update(plain(x) for key in ("initialPlants", "protectThePlant", "conveyor")
                  for _, x in groups(mechanics.get(key)))
    enemies = {entry["type"] for wave in level.get("waves", []) for entry in wave.get("zombies", [])}
    enemies.update(campaign.get("remainingByZombie", {}))
    for name, rows in (mechanics.get("spawners") or {}).items():
        if name == "jittered" or not isinstance(rows, list):
            continue
        for row in rows:
            spider = row.get("spiderZombieName")
            if spider:
                enemies.add(plain(spider))
            for entry in row.get("zombies") or []:
                name = entry.get("resolvedZombieType")
                raw = entry.get("type", "")
                match = RTID.fullmatch(raw) if isinstance(raw, str) else None
                if name:
                    enemies.add(name)
                elif match and match[2] == "ZombieTypes":
                    enemies.add(match[1])
    grid = {plain(v) for _, v in groups(mechanics.get("initialGridItems"))}
    for action in (mechanics.get("spawners") or {}).get("gravestone", []):
        grid.update(plain(x["type"]) for x in action.get("gravestonePool") or [] if x.get("type"))
    return plants, enemies, grid


def android_types(pack):
    types = {kind: set() for kind in NAMESPACES.values()}
    for match in RTID.finditer(json.dumps(pack, ensure_ascii=False)):
        if match[2] in NAMESPACES:
            types[NAMESPACES[match[2]]].add(match[1])
    for row in pack.get("objects", []):
        kind = {"PlantType": "plant", "ZombieType": "zombie", "GridItemType": "grid"}.get(row.get("objclass"))
        if kind and (name := (row.get("objdata") or {}).get("TypeName")):
            types[kind].add(name)
    return types


def atlas_inventory():
    directory = VISUALS / "reimagined"
    units = {}
    for manifest_name, role in (("portraits.json", "portrait"), ("battle-actors.json", "painted")):
        doc = read(directory / manifest_name)
        grouped = {}
        for key, record in doc["portraits"].items():
            grouped.setdefault(record["sheet"], []).append((key, record["rect"]))
        for sheet, sprites in grouped.items():
            path = directory / doc.get("image", f"portraits-{sheet:02}.png")
            with Image.open(path) as bitmap:
                alpha = bitmap.getchannel("A")
                for key, (x, y, w, h) in sprites:
                    if x >= 0 and y >= 0 and w > 0 and h > 0 and x + w <= bitmap.width and y + h <= bitmap.height:
                        if alpha.crop((x, y, x + w, y + h)).getextrema()[1] > 31:
                            units[key] = role
    dedicated = (
        ("dedicated-units.png", ("plant:akee", "zombie:atlantis", "zombie:atlantis_basic")),
        ("field-journal-actors.png", ("plant:aloes", "plant:applemortar", "zombie:modern_superfanimp")),
    )
    for file, keys in dedicated:
        with Image.open(VISUALS / file) as bitmap:
            bitmap.verify()
        units.update(dict.fromkeys(keys, "dedicated"))
    return units


def inventory(args):
    maps = {"plant": {}, "zombie": {}}
    with (GEN / "id_mapping.csv").open(encoding="utf-8-sig", newline="") as handle:
        for entry in csv.DictReader(handle):
            if entry["side"] in maps and entry["client_id"] and entry["pack_type"]:
                maps[entry["side"]][entry["client_id"]] = entry["pack_type"]
    art = read(VISUALS / "battle-art.json")
    portraits = atlas_inventory()
    mechanics = read(GEN / "level_mechanics.json")["levels"]
    campaign = {entry["level"]: entry for entry in read(args.campaign)["levels"]}
    levels = {entry["level"]: entry for entry in read(args.android_reference)["levels"]}
    if len(levels) != 1809 or levels.keys() != campaign.keys():
        raise ValueError("Android and Windows inventories must cover the same 1,809 levels")
    rows = []
    for name, ref in levels.items():
        current = read(ROOT / "content" / "levels" / f"{name}.json")
        world = ref["world"]
        types = pc_types(current, mechanics.get(name, {}), campaign[name])
        planned = {kind: sorted(values) for kind, values in zip(("plant", "zombie", "grid"), types, strict=True)}
        source = ref["android"]
        original = android_types(read(args.obb / source["package"]))
        difference = sorted(original["zombie"] - {maps["zombie"].get(z, z) for z in planned["zombie"]})
        matched_art = {
            f"{kind}:{item}": portraits.get(f"{kind}:{item}", "stand-in")
            for kind in ("plant", "zombie") for item in planned[kind]
        }
        route = campaign[name]["route"]
        rows.append({
            "level": name, "world": world, "index": current["index"], "route": route,
            "rows": campaign[name].get("rows"), "cols": campaign[name].get("cols"),
            "androidStage": source["stage"], "androidDay": source["levelNumber"],
            "androidPackage": source["package"], "androidTypes": {k: sorted(v) for k, v in original.items()},
            "androidMowers": [m for m in source["modules"] if "mower" in m.lower()],
            "windowsArt": art["worlds"][world], "windowsPlanned": planned,
            "windowsPortraitSources": matched_art, "androidZombieDeclarationsOutsidePlan": difference,
            "androidBattleFrame": ANDROID_FRAMES.get(name, ""),
        })
    return sorted(rows, key=lambda row: (row["world"], row["index"]))


def capture(args, level, route, output, seconds=1, script=None):
    if route not in LANE_ROUTES:
        output = output.with_suffix(".bmp")
        command = [args.exe, "--arcade-preview", ROOT / "content", level, output, "--assets", args.assets]
    else:
        command = [args.exe, "--play-script", ROOT / "content", level, "--pack", GEN / "content.pack",
                   "--boards", GEN / "board_sizes.json", "--assets", args.assets, "--seconds", str(seconds),
                   "--variants", "--snapshot", output]
        if script is not None:
            command += ["--script", script]
    environment = dict(os.environ, SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy")
    result = subprocess.run(command, cwd=ROOT, env=environment, capture_output=True, text=True,
                            encoding="utf-8", errors="replace", timeout=65)
    if result.returncode:
        raise RuntimeError(f"{level}: {result.stderr.strip()}")
    with Image.open(output) as bitmap:
        if bitmap.size != (1280, 720):
            raise ValueError(f"{level}: unexpected snapshot dimensions {bitmap.size}")
        bitmap.verify()
    with Image.open(output) as bitmap:
        if len(bitmap.convert("RGB").resize((128, 72)).getcolors(9216) or []) < 250:
            raise ValueError(f"{level}: snapshot is missing its board detail")
    return {**json.loads(result.stdout), "relativeSnapshot": output.relative_to(args.out).as_posix()}


def board_group(row):
    return row["world"], row["route"], row["rows"], row["cols"]


def write_outputs(args, rows, frames):
    fields = (
        "世界", "Windows关卡", "入口", "行", "列", "安卓场景", "安卓关卡号", "安卓关卡包", "安卓手推车模块",
        "安卓声明植物", "安卓声明敌人", "安卓声明格物", "Windows地表", "Windows底景文件", "Windows推车",
        "Windows所列植物美术", "Windows所列敌人美术", "Windows格物", "安卓声明超出PC计划的敌人",
        "本关安卓实战图", "本关Windows实战图", "Windows同世界同入口同尺寸样本", "核验范围",
    )
    by_world = {}
    by_board = {}
    for row in rows:
        if row["level"] in frames:
            by_world.setdefault(row["world"], frames[row["level"]]["relativeSnapshot"])
            by_board.setdefault(board_group(row), frames[row["level"]]["relativeSnapshot"])
    output = args.out / "逐关美术对照.csv"
    with output.open("w", newline="", encoding="utf-8-sig") as handle:
        writer = csv.writer(handle)
        writer.writerow(fields)
        for row in rows:
            packs = row["androidTypes"]
            style = row["windowsArt"]
            sources = row["windowsPortraitSources"]
            frame = frames.get(row["level"], {}).get("relativeSnapshot", "")
            evidence = row["androidBattleFrame"]
            paired = "有同关画面，动作时点与模式另核" if evidence and frame else "安卓为配置对照"
            writer.writerow([
                row["world"], row["level"], row["route"], row["rows"], row["cols"], row["androidStage"],
                row["androidDay"], row["androidPackage"], " / ".join(row["androidMowers"]),
                " / ".join(packs["plant"]), " / ".join(packs["zombie"]), " / ".join(packs["grid"]),
                style["terrain"], style.get("plate", "battle-terrain.png"), style.get("sweeper", "garden"),
                " / ".join(f"{k[6:]}={v}" for k, v in sources.items() if k.startswith("plant:")),
                " / ".join(f"{k[7:]}={v}" for k, v in sources.items() if k.startswith("zombie:")),
                " / ".join(row["windowsPlanned"]["grid"]),
                " / ".join(row["androidZombieDeclarationsOutsidePlan"]),
                evidence, frame, by_board.get(board_group(row), ""), paired,
            ])
    (args.out / "windows-frames.json").write_text(json.dumps(frames, ensure_ascii=False, indent=2) + "\n",
                                                  encoding="utf-8")
    print(json.dumps({
        "levels": len(rows), "worlds": len(by_world), "windowsBoardGroups": len(by_board),
        "windowsFrames": len(frames),
        "androidFrames": sum(bool(row["androidBattleFrame"]) for row in rows),
        "routes": Counter(row["route"] for row in rows),
        "levelsWithStandIns": sum("stand-in" in row["windowsPortraitSources"].values() for row in rows),
    }, ensure_ascii=False))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", type=Path, required=True)
    parser.add_argument("--assets", type=Path, required=True)
    parser.add_argument("--android-reference", type=Path, required=True)
    parser.add_argument("--campaign", type=Path, required=True)
    parser.add_argument("--obb", type=Path, required=True)
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--egypt-script", type=Path, required=True)
    args = parser.parse_args()
    args.out = args.out.resolve()
    args.out.mkdir(parents=True, exist_ok=True)
    args.exe = args.exe.resolve()
    args.assets = args.assets.resolve()
    rows = inventory(args)
    by_level = {row["level"]: row for row in rows}
    representative = {}
    for world, group in itertools.groupby(rows, key=lambda r: r["world"]):
        members = list(group)
        representative[world] = next((row for row in members if row["route"] == "lane"), members[0])["level"]
    boards = {}
    for row in rows:
        boards.setdefault(board_group(row), row["level"])
    samples = set(representative.values()) | set(boards.values()) | ANDROID_FRAMES.keys()
    frames_dir = args.out / "windows"
    frames_dir.mkdir(exist_ok=True)
    with ThreadPoolExecutor(max_workers=4) as pool:
        futures = {}
        for key in sorted(samples):
            seconds = {"egypt_2": 13.2, "egypt_6": 20}.get(key, 1)
            route = by_level[key]["route"]
            script = args.egypt_script.resolve() if key == "egypt_2" else None
            futures[key] = pool.submit(capture, args, key, route, frames_dir / f"{key}.png", seconds, script)
        frames = {key: future.result() for key, future in futures.items()}
    write_outputs(args, rows, frames)


if __name__ == "__main__":
    main()
