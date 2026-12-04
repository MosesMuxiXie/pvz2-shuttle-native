"""Resolve per-wave food declarations and level purchase flags for the desktop battle."""

import argparse
import json
from pathlib import Path

from mechanics import DEFAULT_LEVELS, DEFAULT_OBB, ROOT, Package, index_packages, load_client_levels, load_package

OUT = ROOT / "native" / "generated" / "plantfood_levels.json"


def quantity(value):
    if isinstance(value, str):
        value = value.strip()
        if value.isdecimal():
            return int(value)
    return int(value) if type(value) in (int, float) and value > 0 else 0


def build(levels_dir: Path, obb_dir: Path) -> dict:
    index = index_packages(obb_dir)
    levels = {}
    unresolved = 0
    counts = {"additionalLevels": 0, "dynamicLevels": 0, "suppressedLevels": 0, "runtimeLevels": 0}
    for level in load_client_levels(levels_dir):
        paths = index.get(level.package, [])
        if len(paths) != 1 or not (doc := load_package(paths[0])):
            continue
        package = Package(paths[0], doc)
        mapped_waves = package.wave_map()
        per_wave = {}
        has_additional = False
        has_dynamic = False
        suppress = False
        for i, obj in enumerate(package.objects):
            row = package.objdata(i)
            if obj.get("objclass") == "LevelDefinition":
                suppress |= row.get("SuppressPlantfoodPurchase") is True or row.get("SuppresPlantfoodPurchase") is True
            extra = quantity(row.get("AdditionalPlantfood"))
            variants = row.get("DynamicPlantfood")
            normal = quantity(variants[0]) if isinstance(variants, list) and variants else 0
            if not extra and not normal:
                continue
            wave = mapped_waves.get(package.alias(i))
            if not wave:
                unresolved += 1
                continue
            has_additional |= extra > 0
            has_dynamic |= normal > 0
            # Both commonly describe the same packet. The local normal difficulty uses
            # the greater count, so overlapping declarations do not double the supply.
            value = min(8, max(extra, normal))
            per_wave[wave] = min(8, per_wave.get(wave, 0) + value)
        if suppress or per_wave:
            levels[level.level_id] = {"source": paths[0].name, "suppressPurchase": suppress,
                                     "waves": [[wave, per_wave[wave]] for wave in sorted(per_wave)]}
            counts["additionalLevels"] += has_additional
            counts["dynamicLevels"] += has_dynamic
            counts["suppressedLevels"] += suppress
            counts["runtimeLevels"] += bool(per_wave)
    return {"format": 1, "counts": counts, "unresolvedPositiveRows": unresolved, "levels": levels}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--levels", type=Path, default=DEFAULT_LEVELS)
    parser.add_argument("--obb", type=Path, default=DEFAULT_OBB)
    parser.add_argument("--out", type=Path, default=OUT)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    table = build(args.levels, args.obb)
    blob = (json.dumps(table, ensure_ascii=False, separators=(",", ":"), sort_keys=True) + "\n").encode()
    if args.check:
        if not args.out.is_file() or args.out.read_bytes() != blob:
            print(f"stale plant food level table: {args.out}")
            return 2
    else:
        args.out.parent.mkdir(parents=True, exist_ok=True)
        args.out.write_bytes(blob)
    print(table["counts"], "unresolvedPositiveRows", table["unresolvedPositiveRows"])
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
