# Artifact contract

`content/native/artifacts.json` says which files the native client loads and what
bytes they contain. It is the answer to the seventh review's first class of
defect: a contract that carries an identity nobody checks is not a contract.

## Shape

```json
{
  "schema": 1,
  "hash_scope": "whole-file",
  "count": 1831,
  "roles": { "plants": 1, "levels": 1809, "decoder": 1 },
  "files": [
    { "path": "content/plants.json", "role": "plants", "size": 93267, "sha256": "…64 hex…" }
  ]
}
```

- `hash_scope` is always `whole-file`. A digest over a parse window, a slot or a
  screenshot cannot stand in for the file a build consumes.
- `count` must equal `files.length`; a table that trims rows without saying so is
  rejected.
- Paths are POSIX-relative to the repository root, never absolute, and never
  contain `..`.
- `role` names the consumer: `plants`, `zombies`, `almanac`, `worlds`,
  `worldmap`, `fusions`, `garden`, `minigames`, `news`, `shop`, `stars`, `levels`
  (one row per level file), the `content/native/*` contracts, and `decoder` for
  `docs/evidence/obb/rton_decode.py`.

## Regenerating

```
python tools/obb/artifacts.py --root . --out content/native/artifacts.json
python tools/obb/artifacts.py --root . --check
```

`--check` is what CI and reviewers run; it rebuilds the table from the tree and
compares it row for row, so a stale inventory fails instead of describing a file
that no longer exists.

## What refuses

`native/tests/artifact_test.cpp` re-hashes every row in C++ (SHA-256 implemented
in the test, no external command). It fails when a row:

- records another digest, another size, or another role;
- names a file that is missing, absolute, or outside the repository;
- pins a digest that is not 64 characters;
- is missing for a required role, so a build cannot silently lose the decoder or
  a whole `levels` tree;
- disagrees with `count`.

Six negative fixtures live in the test: wrong digest, escaping path, missing file,
wrong size, wrong count, and — on the Python side — a missing role and an edited
file. They exist so the reader cannot regress into “trust the table it just read”.

## Scope

This inventory covers files in this repository. It does not re-hash the reference
OBB, the APK or an installed device: those identities are pinned in
`content/native/entrypoints.json` (per-slot digests) and
`content/native/source_manifest.json` (sun cadence provenance), and they stay
development assumptions until the reference device is online again.
