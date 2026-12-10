"""Extract shipped plant defaults and level tiers for the starter plants.

The desktop registry was produced by an earlier export.  D06 in the data
cross-check found that several numbers disagree with the values shipped in the
OBB (sunflower 24 s / 25 sun vs 32-36 s / 50, peashooter 30 damage vs 20,
potato mine 14 s vs 15 s).  Before changing gameplay the numbers have to be
read from the shipped tables rather than guessed, and the level tier has to be
taken into account: `PlantLevelStats` scales a plant per tier, so a "default"
that ignores the tier is not a contradiction.

This tool reads the composite shell, pulls every object whose class starts with
the plant's props name, the `PlantLevelStats` row that names it, and the power
sheets referenced from `Powers.List` (SunProducer*, PotatoChipDamageLvl*,
TwelveDuplicates, ...).  The output is a JSON document next to the evidence
notes; nothing is written into `content/`.
"""

from __future__ import annotations

import argparse
import json
import pathlib
import sys

HERE = pathlib.Path(__file__).resolve()
ROOT = HERE.parents[2]
sys.path.insert(0, str(ROOT / "docs" / "evidence" / "obb"))

import rton_decode as R  # noqa: E402  (path is added above)

STARTERS = ("SunflowerProps", "PeashooterProps", "WallnutProps", "PotatomineProps")
PLAIN_KEYS = (
    "Cost",
    "Hitpoints",
    "PacketCooldown",
    "StartingCooldown",
    "TimeUntilArmed",
    "SunInterval",
    "Amount",
    "Damage",
    "Actions",
    "Powers",
    "PlantStats",
)


def documents(blob: bytes):
    """Decode every document in the composite shell in file order."""
    for offset, raw in R.find_documents(blob):
        yield offset, R.decode_document(raw)["doc"]


def objects(doc: dict):
    for entry in doc.get("objects") or []:
        if isinstance(entry, dict) and isinstance(entry.get("objclass"), str):
            yield entry


def class_name(entry: dict) -> str:
    return entry["objclass"]


def alias_names(entry: dict) -> list[str]:
    names = []
    for alias in entry.get("aliases") or []:
        if isinstance(alias, bytes):
            names.append(alias.decode("utf-8", "replace"))
        elif isinstance(alias, str):
            names.append(alias)
    return names


def compact(data: dict) -> dict:
    return {k: data[k] for k in PLAIN_KEYS if k in data}


BASE_ALIASES = ("SunflowerDefault", "PeashooterDefault", "WallnutDefault", "PotatomineDefault")


def collect(blob: bytes) -> dict:
    props: dict[str, list[dict]] = {}
    base: dict[str, dict] = {}
    alias_powers: dict[str, dict] = {}
    level_stats: list[dict] = []
    powers: dict[str, dict] = {}
    for offset, doc in documents(blob):
        for entry in objects(doc):
            name = class_name(entry)
            data = entry.get("objdata") or {}
            for alias in alias_names(entry):
                if alias in BASE_ALIASES:
                    base[alias] = {"document": offset, "objclass": name, "objdata": compact(data)}
                elif alias.startswith(("SunProducer", "Shield", "PotatoChipDamage", "PotatoMineDamage",
                                       "TwoDuplicates", "TwelveDuplicates", "Duplicator")):
                    alias_powers[alias] = {"document": offset, "objclass": name, "objdata": R.to_plain(data)}
            if name in STARTERS:
                props.setdefault(name, []).append(
                    {"document": offset, "aliases": alias_names(entry), "objdata": compact(data)}
                )
            elif name == "PlantLevelStats":
                level_stats.append(
                    {
                        "document": offset,
                        "aliases": alias_names(entry),
                        "objdata": {
                            k: data.get(k)
                            for k in ("TypeName", "PlantTier", "LevelCap", "UsesLeveling", "SeedPacketCost",
                                      "FloatStats", "StringStats")
                            if k in data
                        },
                    }
                )
            elif name.startswith(("SunProducer", "PotatoChipDamage", "TwelveDuplicates", "Duplicator")):
                powers[name] = {"document": offset, "objdata": R.to_plain(data)}

    wanted_levels = {}
    for row in level_stats:
        data = row["objdata"]
        type_name = str(data.get("TypeName") or "")
        if type_name.lower() in {"sunflower", "peashooter", "wallnut", "potatomine"}:
            wanted_levels.setdefault(type_name.lower(), []).append(row)

    return {
        "base": base,
        "power_sheets": alias_powers,
        "props": {name: rows for name, rows in props.items()},
        "level_stats": wanted_levels,
        "powers": powers,
    }


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--blob", default=str(ROOT / "docs/evidence/obb/composite-shell.bin"))
    parser.add_argument("--out", default=str(ROOT / "docs/evidence/plant-defaults.json"))
    args = parser.parse_args(argv)

    blob = pathlib.Path(args.blob).read_bytes()
    report = collect(blob)
    report["source"] = {"path": args.blob, "bytes": len(blob)}
    out = pathlib.Path(args.out)
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps(R.to_plain(report), indent=1, default=str), encoding="utf-8")
    print(
        "base={} props={} levels={} powers={} -> {}".format(
            len(report["base"]),
            len(report["props"]),
            sum(len(v) for v in report["level_stats"].values()),
            len(report["powers"]),
            out,
        )
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
