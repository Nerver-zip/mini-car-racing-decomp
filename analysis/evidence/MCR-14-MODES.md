---
title: "MCR-14 mode, roster and difficulty contract"
summary: "Existing original frontend captures and pinned executable references for Versus and Fun mode setup, roster limits and the current difficulty lead."
category: evidence
status: current
tags:
  - opponents
  - frontend
  - difficulty
  - evidence
---

# MCR-14 mode, roster and difficulty contract

## Provenance

- Canonical executable SHA-256 `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af` and DAT SHA-256 `0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.
- Existing normal-menu Original captures are reported in [frontend multiplayer routes](FRONTEND-MULTIPLAYER-ROUTES.md) and [local players](FRONTEND-LOCAL-PLAYERS.md). Runs r5–r12 (`20261127T214622Z-1441173` through `20261127T220832Z-1498874`) cover Versus/Fun setup and one- or two-human continuation. Local-player runs 1–3 (`20261128T204356Z-2770748` through `20261128T210148Z-2802693`) cover one to four selected local drivers. Their historical screenshot directories are no longer present.
- The canonical mounted executable and DAT were re-hashed on 2026-12-12. The isolated Wine runner smoke command `bash analysis/scripts/run-mcr03-wine.sh --smoke-only /mnt/asphalt` passed at `analysis/raw/runtime-traces/mcr03/followup/20261212T153420Z-3060948`. The new interactive runs below used the pinned executable/DAT and preserved QA shim SHA-256 `c2e5b13da3dbd7179c7563fd1234f8040272dbb647f20d1900dabb376c1cf8e7`; their profile manifests report restoration.
- Static instruction references below are VAs from `objdump -d -M intel /mnt/asphalt/AsphaltDuell.exe`; RVA is VA minus image base `0x400000`.
- The [frontend route evidence](FRONTEND-MULTIPLAYER-ROUTES.md) records that clicking the Versus Money slider at `x=386` selects 11,000. The normal default remains 10,000 when the slider is untouched. Existing capture plans that recorded `x=386` with `expected_money=10000` are retained as captured; that expectation is a plan-label error and does not change the raw runs. New scenario plans record 11,000; the strict repeat of the registered 7-CPU plan retains its original declaration and records the correction here.

## Observed in existing Original menu captures

| Mode | Options and defaults | Roster evidence | Difficulty |
| --- | --- | --- | --- |
| Versus | `Easy`, `Medium`, `Hard`; 4 laps; 10,000 credits. The `Computer` slider defaults to 7 with one local driver and 6 with two. The four-local-driver capture shows 4 computers. A slider click at its left edge yielded 0. | Multiplayer setup presents four local-player slots. The tested route accepted one, two and four distinct local drivers, then opened a vehicle selector for each local driver in sequence. The single-local-driver path continued to the course selector. | Options are visible. Easy and Hard were clicked in the earlier capture; Medium was the displayed default. No matched race comparisons by level were performed in those frontend runs. |
| Deathmatch | Score or minutes limit, default Score/10; 10,000 credits. | Local multiplayer route was observed with one and two human drivers. No computer slider appears on this Fun options screen. | No difficulty control observed. |
| Capture the Flag | Same Fun options screen and limits as Deathmatch. | Local multiplayer route was observed with two human drivers. No computer slider appears on this Fun options screen. | No difficulty control observed. |
| Keep the Flag | Same Fun options screen and limits as Deathmatch. | This mode is selectable from the same Fun options list. The menu captures do not establish a CPU roster path. | No difficulty control observed. |

## Original race observations

| Scenario | Original runner IDs | Observed result |
| --- | --- | --- |
| Versus Easy, one human + one CPU, model 0, course 0, seed 10000 | `20261212T134908Z-2996336` / `20261212T135340Z-3001339` | 4,000-update trace, difficulty 0 and CPU health 40. V4–V6 use P0 masks 5 over [360,438), 1 over [438,540), otherwise zero. |
| Versus Medium, one human + one CPU, model 0, course 0, seed 10000 | `20261212T140249Z-3009969` / `20261212T141047Z-3017868` | 4,000-update trace; session difficulty `+0x16e0=1`, controller `+0x21c=1`, both cars health 60. |
| Versus Hard, one human + one CPU, model 0, course 0, seed 10000 | `20261212T140656Z-3013962` / `20261212T141721Z-3023248` | 4,000-update trace; session difficulty `+0x16e0=2`, controller `+0x21c=2`, both cars health 60. |
| Versus Easy, one human + seven CPUs, model 0, course 0, seed 10000 | `20261212T142852Z-3033857`, repeat `20261212T155606Z-3079394` | Eight-car roster and seven CPU controller streams over 400 updates. All five declared data channels are byte-identical; the repeat changes only its provenance marker and race screenshot timing (44 to 15 seconds after start). The preserved plan's `x=386` money declaration is corrected above; raw plans are unchanged. Comparison: `analysis/raw/mcr14/max-roster-repeat-comparison.json`. |
| Versus Easy holdout, one human + one CPU, model 0, course 4, seed 10000 | `20261212T154502Z-3069236`, repeat `20261212T154842Z-3072388` | 4,000-update window. `commands.bin`, `controller.bin`, `fun_oracle.bin`, `fun_oracle_rng.bin` and `telemetry.bin` are byte-identical on strict repeat. The trace has 4,002 CPU decisions (1,002 refreshes, 3,000 holds), two health decreases, and no ammo use. Comparison: `analysis/raw/mcr14/course4-repeat-comparison.json`. |

Versus uses the 35 standard courses (0–34). Native checks cover all three levels on each. All observed difficulty selections apply to the session. The [setup evidence](MCR-14-SETUP.md) distinguishes model, paint and purchases.

The original Fun course selector exposes 11 tracks, numbered 0–10. Existing route evidence identifies mode IDs 7, 8 and 9 for the three Fun modes. The normal frontend does not expose Championship as a Fun mode option.

## Static findings

### Versus controls and difficulty values

- At RVA `0x4d800`, Versus options initialization creates radio controls `0x4de`, `0x4df`, `0x4e0` at VA `0x44d80a` and sets radio `0x4df` at `0x44d80a..0x44d83f`. The existing Original capture identifies these as Easy, Medium and Hard, respectively, and shows Medium selected by default.
- At RVA `0x4dae0`, the handler subtracts `0x4de` from the selected radio ID at VA `0x44daf9..0x44db06`. Its jump table at VA `0x44dd28` and byte map at `0x44dd48` maps IDs `0x4de/0x4df/0x4e0` to integers `0/1/2`. The selected integer is stored in the options object at `[object+0x14]` by `0x44db3e..0x44db4e`.
- Versus options initialization reads the local-player count from `[object+0x18]` and stores `8 - count` at `[object+0x1c]` (`0x44d895..0x44d8a3`). This matches the observed default of 7, 6 and 4 computer slots for 1, 2 and 4 local drivers. The frontend route report records slider values at both defaults and the tested zero endpoint. The exact upper and lower drag bounds were not established beyond these observations.
- The race initializer at RVA `0x21f10` copies the setup descriptor dword at `+0x36c` into session field `+0x16e0` (`0x421f66..0x421f6c`). Time Trial setup at RVA `0x22290` sets that field to 1, and Fun setup at RVA `0x229f0` also sets it to 1. The current Easy course-0 oracle evidence records this session field as 0.
- At RVA `0x2003f`, session construction loads `+0x16e0` and tests it (`0x42003f..0x420047`). If it is zero and the participant flag has bit `0x2`, the routine sets ECX to `-1`; otherwise it clears ECX. At VA `0x420053`, the `xor ecx,ecx` clears ECX on the nonzero-field branch before `0x42005f` adds it to the setup argument passed to RVA `0xd440`. The adjustment is therefore `-1` only for a zero field and a participant with bit `0x2`; values 1 and 2 do **not** add their value to the setup argument. The Easy course-0 Original trace records CPU health 40, while the Medium (`+0x16e0=1`) and Hard (`+0x16e0=2`) traces record CPU health 60. Those captures confirm the branch's observed setup effect; they do not establish every consumer of the difficulty field.
- The one-human/one-CPU, model-0, course-0 Medium and Hard captures are `20261212T140249Z-3009969` and `20261212T140656Z-3013962` (seed 10000, 4000 updates). Their controller traces record difficulty selector `+0x21c` as 1 and 2, respectively. The observed controller values include `+0x110=3.0/+0x12c=2.0` for Medium and `+0x110=4.8/+0x12c=2.8` for Hard. These are Original observations; they are not a claim that every decision or parameter matches the native controller.
- In the per-tick coordinator at RVA `0x201b0`, a loop over participant index `i` tests byte `session+0x2af9c+4*i` with mask `0x2` and calls the controller at RVA `0x3870` with that participant's state at `0x420238..0x420255`. The controller applies the participant's latched command to the shared control routine at RVA `0xd2b0` (`0x403870..0x403899`). The controller body has no reference to the difficulty field. The [controller specification](MCR-14-CPU.md#driving-specification) describes the refresh and hold paths.

### Fun modes and CPU eligibility

- The original Fun options capture exposes Deathmatch, Capture the Flag and Keep the Flag, plus score/minutes limits and money. It has no CPU-count or difficulty control.
- Versus selections 7, 8 and 9 all dispatch to `FUN_004229f0` at VA `0x4229f0` from `FUN_0041ac40` (call site `0x41af69`; inventory call graph). This constructor sets mode field `+0x16d8=2` and `+0x16e0=1`, reads the participant count from `[descriptor]`, and loops through `0x6c`-byte rows (`0x422a3c..0x422abb`). For each row it writes `0` to the participant flag at `[session+0x2af9c+4*i]`; when the row's first dword is not `-1`, it marks the row active and ORs in bit `0x1` (`0x422a6f..0x422a9a`). It does not set bit `0x2`, which the Versus coordinator tests before calling the CPU controller (`0x420238..0x420255`). Thus this normal Fun descriptor construction creates human-controlled rows and no CPU-controlled rows across all three selectors.
- Existing fully validated Original Fun oracle captures cover Deathmatch sessions with two active participants (`n1a`, run `20261212T035642Z-2701513`) and three active participants (`n3-busya`, run `20261212T113732Z-2888943`; `n4-fulla`, run `20261212T122013Z-2929913`), each for 640 coordinator ticks. The Fun oracle schema does not export the participant flag dwords, so the CPU-bit conclusion comes from the descriptor-construction instructions above. Capture the other Fun variants only if their descriptor path changes.
- **Current conclusion:** CPU opponents are eligible in normal Versus setup. The observed normal Fun setup path constructs only human participants for Deathmatch, Capture the Flag and Keep the Flag, so Fun CPU opponent rows are not applicable to that path. This is scoped to the normal frontend constructor; it makes no claim about externally fabricated descriptors or other hidden entry points.

## Mode matrix status

| Contract item | Current result | Remaining evidence |
| --- | --- | --- |
| Versus difficulty menu labels/default | Observed in original menu captures; IDs and value mapping are statically corroborated. Medium/Hard one-CPU traces record values 1/2 at controller `+0x21c`. | See [decision and firing comparisons](MCR-14-CPU.md#parity-matrix-v2). |
| Versus computer roster | Defaults 7/6/4 for 1/2/4 humans and the eight-participant bound are observed or statically corroborated. Both the 7-CPU strict repeat and course-4 Easy holdout repeat pass. | One and seven computers have independent Original runs. Counts two through six have native coverage. |
| Difficulty consumers | Easy, Medium and Hard controller initialization traces are recorded, including distinct profile fields and the Easy-only `-1` participant adjustment. | Other difficulty consumers and decision timing remain separate questions; these captures do not establish full controller equivalence. |
| Fun CPU eligibility | Normal setup at VA `0x4229f0` marks each active participant with flag bit `0x1` and does not set the CPU bit `0x2`; all three Fun selectors share this constructor. Existing Deathmatch oracle runs cover 2- and 3-participant rosters. | No unresolved CPU eligibility question for the normal constructor. Other entry paths are out of scope. |
| Fun variants | Deathmatch, Capture the Flag and Keep the Flag share the observed options template and descriptor constructor. | No variant-specific CPU setup branch was found in the shared constructor. |
| Championship boundary | No Championship CPU implementation is part of this note. | Future milestone only, per `GOAL.md`. |

## Reproduction references

The historical menu route commands and run IDs are listed in [frontend multiplayer routes](FRONTEND-MULTIPLAYER-ROUTES.md#provenance-and-method). That note records the isolated runner, language, profile restoration and capture coordinates. For a new canonical run, first require the isolated headless smoke to pass, then use `analysis/scripts/run-mcr03-wine.sh --drive /mnt/asphalt` with a unique capture directory under ignored `analysis/raw/`. Preserve the prior profile and use the default headless runner mode.

This note records the original mode contract and initialization evidence; it does not by itself establish full controller parity. Use each decision comparison for its documented inputs, tick window and limits.
