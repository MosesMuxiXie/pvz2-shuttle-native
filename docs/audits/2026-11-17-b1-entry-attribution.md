# B1: runtime entry attribution for the first sample

**Question.** The clone enters a battle the UI titles `你的房子 - 第 5 天`. Does that runtime entry bind to `frontyard_5` / document 2040 / `PACKAGES/LEVELS/YOURHOUSE5.RTON`?

## What the runtime shows

- Reference capture `build/reference/20261117T032038Z-p05-battle-yourhouse-day5-c6d91e5e` (`screen.png` sha256 `c8260795a969db4ccb29c3a20311a8263c3461bbff654adf862dea89af20da12`), mod build `PvZ 2: SHUTTLE v26.10.1`, core `Build:460.10`, package `com.ea.game.pvz2_shu` 460.
- Visible: the title above the lawn, the graveyard tile set (tombstones), five lanes, **five** mowers, five seed packets (`peashooter 100`, `sunflower 50`, `wallnut 50`, `potatomine 25`, `cabbagepult 100`), one wave progress bar.
- The manifest's hand-written `mowers: 6` is wrong; the pixels show five. Round 14 corrected this, and this note is measured from the image, not from the context field.


## Corrections this document had to absorb (round 15)

- The fifth packet is **cabbagepult (卷心菜投手) at 100 sun**. The first version of this note called it iceberg lettuce; round 15 identified the card and revoked that reading. Nothing in the native deck may gain iceberg lettuce on the strength of the old mistake.
- The Egypt map and seed-select frames are a **different scene**, not this one. Peashooter costs 75 there against 100 here, and no entry, archive, level or override evidence ties the two, so the two must never be quoted as one flow.
- The identity verdict below is unchanged and is the reason the compared record now says `entry_identity: unverified` rather than `match`.

## What the log proves, and what it does not

- `app-1868.log` contains exactly two asset-table loads: `LoadPackageForTableFromRTONFile_tutorial4` and `LoadPackageForTableFromRTONFile_draper_1794397581`.
- No line names the level table, the level package, or `YOURHOUSE5`. The build never logs the level it loads.

## Static candidate chain

| Step | Value |
| --- | --- |
| entry id | `frontyard_5` |
| document | `2040` |
| package | `pkg_2040` |
| archive path | `PACKAGES/LEVELS/YOURHOUSE5.RTON` |
| slot digest | `655a9794e139f7481e534a11162faab320610def188c882a0f4e8926d07921a8` |
| payload digest | `c1f0e7152db7e44097d703f7df0ae6f2ae888a00d7a53df830a41edb2b70bb44` |
| title | `Your House - Chapter 1 - Day 5` |

## Navigation chain measured this round (corrects the round-13 claim)

Round 13 recorded "no world map, no seed chooser", and round 14 correctly refused that claim because no continuous capture existed. Re-launching the clone produced the chain, captured frame by frame under `build/audit/recon/`:

1. `home_entry.png` — mod launcher with the notice centre and a `检测更新 / 正在检测更新，请稍候…` toast: the build performs an update check on launch.
2. `entry_g5.png`, `entry_g8.png` — after `开始游戏`: a hub scene (floating house island, `欢迎你，时空旅行者！`, keys 0 / diamonds 0 / coins 5680).
3. `hub_after_tap.png` — tapping the house shows the daisy loading screen.
4. `battle_entry_k2.png` — the world map: floating islands with numbered level nodes (3, 4, 5 visible), locked plate nodes, currency HUD. **The build does have a level map.**
5. `map_node5_b.png` — tapping the node opens the almanac/collection screen (`向日葵 / 为你提供额外阳光 / 0 20`, plant grid with locks and coin/diamond prices, `一起摇滚吧！`).

So the navigation exists and is richer than the first capture suggested: launcher -> hub -> map -> level -> battle. The first capture landed directly in a battle because that session was already past the map. Any statement that this build has no map or no plant collection is now refuted by the frames above.


## First runtime level identity measured from the log (round 15, batch B1)

Rules from the round-15 plan that this section follows: a displayed title is not an identity, and a
screenshot alone never binds an entry. The binding below comes from the build's own log line.

- `build/audit/recon/logcat_flow15.txt`, device clock `2026-11-17 18:18:05`:
  `Trace:LoadPackageForTableFromRTONFile_egypt5.rton startTime=Tue Nov 17 18:18:05 ...`
- The same second the game also reports the CDN probe for
  `/storage/emulated/0/Android/data/com.ea.game.pvz2_shu/files/No_Backup/CDN.26.10/packages/levels/egypt5.`
  — the runtime asked for the level package by that name before loading the table.
- `content/native/entrypoints.json` has exactly one row whose archive basename is `EGYPT5.RTON`:
  id `egypt_6`, document `617`, `PACKAGES/LEVELS/EGYPT5.RTON`, payload
  `1aeb8193f441a46ee72a9537264998ab839fa0f82638e6edcc3a74c4c4f445ac`.

So the runtime table name `egypt5.rton` binds to entry `egypt_6` / document 617 by exact archive
basename. Note the naming offset: the table file says `egypt5`, the entry id says `egypt_6`; an id
must never be derived from a file name by subtracting one.

Native facts for that entry (`--battle-facts content egypt_6`): `initial_sun 350`, deck
`sunflower 50 / peashooter 100 / wallnut 50 / bloomerang 150`, 5x9, approximations
`["railcart","requirements:unresolved","wave_manager"]`.

**Difference this exposes.** The seed chooser for the same scene shows peashooter at **75** and offers
cabbagepult at 100, potatomine at 25, but egypt_6's own deck says peashooter 100 and bloomerang 150.
A seed chooser lists the player's plant economy, not the level's deck, so this is an economy
difference between the mod build and our content tables — it is a difference to record, not an
identity failure. It also confirms that the round-14 Egypt frame (peashooter 75) and the Your House
battle frame (peashooter 100) are two different scenes, exactly as the round-15 audit said.

**What this does not prove.** That the Your House day-5 battle is `frontyard_5` / document 2040. No
log line in this session names `YOURHOUSE5`, and the session that produced the battle screenshot has
rolled out of logcat. Its identity stays `unverified`.

## The start control is still unidentified

Filling five seed slots (peashooter 75, sunflower 50, wallnut 50, potatomine 25, cabbagepult 100) and
tapping the purple `一起摇滚吧！` button does nothing; `KEYCODE_BACK` is ignored on that screen; the
round button at top right instead loads `gamemodeselectionscreen.rton` and `UI_AlmanacButton`
(18:18:22), i.e. it opens a mode/almanac page. Frames: `build/reference/level-start-15/`,
`build/audit/recon/pick_4cards.png`, `pick_start2.png`, `start_try_three.png`. So the level can be
chosen and its table loaded, but the actual battle start still needs a control that has not been
found; every burst captured after those taps is the same chooser frame.

## What is still missing for B1

- A capture that starts **before** the level loads and continues through battle, pause, result and restart, with a manifest per step.
- The first battle frame, to measure the initial sun instead of inferring it.

## Verdict

**Behavioural match, identity unproven.** The candidate explains every visible feature (day number, graveyard set, five lanes, five mowers, the four shared packet costs), and the only other `frontyard` entry naming day 5 is `frontyard_67` (`YOURHOUSE50.RTON`, document 2041), which does not fit. But the runtime never names the document it loaded, so `doc2040` is a well-supported candidate, not an observed runtime ID.

Do not use this capture to sign off a native level: it can justify "same level by behaviour", never "same entry by identity". The settlement path is a runtime line that names the loaded level package, or a distinctive per-entry value (this entry's 310 initial sun) measured on the first battle frame.
