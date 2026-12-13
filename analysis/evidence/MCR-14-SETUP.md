---
title: "MCR-14 CPU roster, equipment, and controller initialization"
summary: "Pinned x86 evidence for Versus CPU profile selection, car and budget purchases, controller setup, difficulty adjustments, and captured initialization values."
category: evidence
status: current
tags:
  - MCR-14
  - cpu
  - controller
  - reverse-engineering
---

# MCR-14 CPU controller initialization and profile parameters

- Investigation date: 2026-12-12
- Exact game edition: hash-pinned Asphalt Duell build
- Executable SHA-256: `75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`
- Tools: GNU `objdump` over the local pinned PE32; Python 3 for static table and capture inspection; C++20 compiler for the asset-free regression
- Relevant RVAs: `FUN_00403490` (`0x3490`), `FUN_00403530` (`0x3530`), `FUN_00421f10` (`0x21f10`), `FUN_0041fce0` call site `0x20088`, `FUN_0044f060` (`0x4f060`), coordinator caller `FUN_004201b0` (`0x201b0`)
- Classification: controller field writes and profile bytes observed statically; one Easy course-0 initialized parameter block observed in a local CPU1 trace; profile-to-course mapping beyond that trace is unverified

## Question

Recover the parameter portion of native CPU-controller initialization before the controller's update routine at RVA `0x3870`. Establish the difficulty constants and identify where the initialized profile and difficulty values come from. This note does not reconstruct CPU decisions.

## Observations

### Initialization call chain and data source

At RVA `0x21f10`, `FUN_00421f10` walks 0x6c-byte participant descriptors. It takes a per-row value from `[descriptor + 0x0c]` (`0x421fa2`, `0x421fd4`), the shared difficulty selector from `[descriptor + 0x36c]` (`0x421fda`), and passes both to `FUN_00403490` at `0x421ff7`. The interval argument at that call is the literal 30 (`0x421fe8`). This is the setup source: the profile is a participant descriptor field, while the Easy/Medium/Hard selector is descriptor-wide. The disassembly does not establish a general course-number-to-profile mapping.

`FUN_00403490` stores the controller-array base at `+0x14c` and the selected car pointer at `+0x150`. The pointer calculation at `0x40349d–0x4034c3` multiplies the driver ordinal by 3000 bytes (`0xbb8`). It stores the interval at `+0x1ac` (`0x4034af`), calls `FUN_0044f060` with the supplied profile (`0x4034c9`), then copies 14 dwords from the returned profile row to controller `+0x110..+0x147` (`rep movsd`, `0x4034d2–0x4034df`). It writes roster count at `+0x148`, driver ordinal at `+0x224`, difficulty at `+0x21c`, and profile id at `+0x228`; it clears `+0x220`, `+0x22c`, `+0x230` and `+0x238` (`0x4034e1–0x403520`).

At RVA `0x4f060`, the getter calculates `0x46d000 + profile * 0x38` (`0x44f060–0x44f074`). The `.data` section maps VA `0x46d000` to file offset `0x6d000`. The file contains 32 base rows (IDs 0–31); the original getter has no bounds check and can address 64 rows. `FUN_00418c10` resets the shared LCG state to zero at `0x418d77`, then calls `FUN_0044eec0` at `0x418d7f` to construct rows 32–63 and initialize `+0x144` for every row before the getter is used.

`FUN_0044eec0` makes 14 independent scaled draws for each synthesized row. Each draw calls `FUN_0044ee90`, which advances `FUN_00452a2e` and scales its `[0,32768)` output to `[0,32)` by integer multiply/high-shift (`0x44ee90–0x44eeb1`). The selected source fields are dwords at `+0x00..+0x08`, a byte at `+0x0c`, dwords at `+0x10..+0x2c`, and separate bytes at `+0x30/+0x31` (`0x44eec6–0x44f03a`). After the 32 × 14 = 448 draws, the routine makes 64 raw LCG calls and stores each unscaled result at row `+0x34` (`0x44f043–0x44f05b`). `FUN_0044f880` consumes profile `+0x144` masked to two bits in the car-category lookup (`0x44f92c–0x44f940`); its broader semantic role remains unnamed here.

### Difficulty adjustment

The coordinator invokes `FUN_00403530` at RVA `0x20088`, before the ordinary car-motion call at `0x2027d`; the selected controller pointer is at `+0x2b0cc + 0x23c*i` (`FUN_004201b0`, `0x420026–0x42008d`). `FUN_00403530` indexes the difficulty with controller `+0x21c`.

The pinned instructions encode these arrays in order Easy, Medium, Hard:

| Controller field | Easy | Medium | Hard | Evidence in `FUN_00403530` |
| --- | ---: | ---: | ---: | --- |
| Difficulty cap `+0x1b8` | 0.89 | 0.95 | 1.0 | float constants at `0x4035aa–0x4035ba`, selected/stored at `0x4036fc–0x403702` |
| Integer percentage | 100 | 70 | 35 | local integer constants and indexed loads at `0x40354d–0x403553`, `0x4036fc–0x403776` |
| `+0x138` delta | -0.1 | 0.0 | +0.3 | float constants `0x4035c8–0x4035e0`, add/clamp at `0x40377c–0x403799` |
| `+0x12c` factor | 0.8 | 1.0 | 1.4 | constants `0x4035e0–0x4035f0`, multiply/store at `0x40379f–0x4037a9` |
| `+0x128` delta, if the profile value is nonnegative | +0.3 | 0.0 | +0.1 | constants `0x4035f8–0x403610`, conditional add at `0x4037af–0x4037cc` |
| `+0x110` factor | 0.8 | 1.0 | 1.6 | constants `0x403610–0x403628`, multiply/store at `0x4037f4–0x403818` |

The `+0x130` and `+0x134` calculation multiplies each signed source integer by `+0x1ac`, truncates to signed integer division by 100, multiplies that intermediate by the selected percentage, then truncates by 100 again (`0x4036e8–0x403776`). The `imul` instructions retain the low 32 bits; the signed division sequence uses multiplier `0x51eb851f`, arithmetic shift by 5 and sign correction. Easy then adds 30 to `+0x130` and 40 to `+0x134` (`0x40376a–0x403776`). Hard increments `+0x114` (`0x4037e9–0x4037ee`).

`+0x138` is clamped to zero if its adjusted value is negative (`0x40377c–0x403799`). A negative profile `+0x128` is left as-is; otherwise its difficulty delta is added and the result is capped at `+0x1b8` (`0x4037af–0x4037e7`). The profile values at `+0x118`, `+0x120`, and `+0x124` are copied and not modified by this routine. The same is true of `+0x11c`, `+0x13c`, and `+0x140`.

The typed constexpr data in `src/simulation/cpu_parameters.cpp` retains the 13 authored fields for all 32 base rows, then reproduces the 448 scaled draws and 64 `+0x144` writes to synthesize the complete runtime table. The generated rows are not stored as opaque copies. Every retained float literal round-trips to its source binary32 bits, and all 32 base rows are distinct. The Easy course-0 capture's `+0x144 = 0x7382` is reproduced for profile 24 by the startup LCG sequence; it is not evidence of a later mutation.

### Easy, course 0 initialized values

The local capture `analysis/raw/qa-harness/readiness/cpu-lap/qa-io/controller.bin` has 8,004 `CPU1` records (each `'<4s4I572s'`). Across the records, controller `+0x228` is profile 24, `+0x21c` is Easy (`0`), and `+0x1ac` is 30. The captured initialized values match the profile-24 source row after the static Easy transform:

| Offset | Profile 24 source | Easy initialized/captured |
| --- | ---: | ---: |
| `+0x110` | 3.0 | 2.4 |
| `+0x114` | 2 | 2 |
| `+0x118` | 0.5 | 0.5 |
| `+0x11c` | 1 | 1 |
| `+0x120` | 0.7 | 0.7 |
| `+0x124` | -1.0 | -1.0 |
| `+0x128` | -0.7 | -0.7 |
| `+0x12c` | 2.0 | 1.6 |
| `+0x130` | 90 | 57 |
| `+0x134` | 30 | 49 |
| `+0x138` | 0.7 | approximately 0.6 (`0x3f199999`) |
| `+0x13c` | 1.0 | 1.0 |
| `+0x140` | 256 | 256 |
| `+0x1b8` | set by difficulty | 0.89 |

For example, `+0x130` is `((90*30)/100)*100/100 + 30 = 57`; `+0x134` is `((30*30)/100)*100/100 + 40 = 49`. The controller fields above match the CPU1 capture bit-for-bit. Its `+0x144 = 0x7382` matches profile 24's word from the startup generator; controller setup copies the word with the remaining 14 profile dwords.

Static recovery covers the other source profile rows and all three difficulty transforms, but no complete course-index-to-profile mapping was recovered. Do not infer that every course uses profile 24 or that the 32 profile ids enumerate course levels.

## Hypothesis / uncertainties

- The values passed as profile ids are participant controller profiles because `FUN_00421f10` reads them per participant and `FUN_00403490` stores the same id at controller `+0x228`. This is strongly supported by call/data flow, but the menu/setup code that selects every profile for every course was not reconstructed.
- The profile table content and `FUN_00403530` transform are statically established for this binary. The native API implements only these parameter fields; it is not a complete port of `FUN_00403530`, which also initializes other controller/car-derived values and calls `FUN_00404af0`.
- The captured Easy course-0 parameter match validates initialization fields only. It does not validate CPU steering, route lookahead, tactics, action selection, RNG use, or native/original decision parity.
- `+0x144` is established as a generated per-profile word and an input to `FUN_0044f880`; no stronger semantic name is assigned to it.

## Reproduction

- Verify the canonical executable: `sha256sum original/asphalt-duell/AsphaltDuell.exe`.
- Inspect the setup and transform instructions: `objdump -d -Mintel --start-address=0x403490 --stop-address=0x403880 original/asphalt-duell/AsphaltDuell.exe`.
- Inspect the profile address calculation: `objdump -d -Mintel --start-address=0x44f060 --stop-address=0x44f078 original/asphalt-duell/AsphaltDuell.exe`.
- Inspect the participant setup call: `objdump -d -Mintel --start-address=0x421f80 --stop-address=0x422010 original/asphalt-duell/AsphaltDuell.exe`.
- The capture is local, ignored QA evidence; parse it with `struct.Struct('<4s4I572s')` and inspect controller offsets in each record. It is not a portable test fixture.

## Implementation / tests

- Public API: `include/mcr/simulation/cpu_parameters.hpp`; typed source values and difficulty transform: `src/simulation/cpu_parameters.cpp`.
- Asset-free regression: `tests/versus/cpu_parameters_test.cpp` checks the Easy profile-24 capture vector including its generated `+0x144`, Medium/Hard transformations, all 64 runtime profile ids, and invalid selectors.
- Reproduction command: `c++ -std=c++20 -Wall -Wextra -Wpedantic -Iinclude src/simulation/cpu_parameters.cpp tests/versus/cpu_parameters_test.cpp -o /tmp/mcr14-cpu-parameters-test && /tmp/mcr14-cpu-parameters-test` (pass).
- No Wine run, native gameplay comparison, or CPU decision comparison was performed for this subtask.

## Versus CPU roster and budgeted setup

This section reconstructs the selector-6 CPU profile and garage setup that precede the controller initialization above. Static claims below apply only to the canonical executable hash recorded at the top of this note. The capture assertions refer to the existing ignored local runs; no new Wine run was made for this source change.

### Profile draw and cursor

`FUN_00419000` seeds the selector LCG at VA `0x4191a7` by calling `FUN_0044ebf0`. The seed helper stores `raw_seed * 214013 + 2531011` modulo 2^32 (`0x44ebf0–0x44ec1a`). `FUN_0044ec20` advances the state with the same constants and returns bits 16–30 (`0x44ec20–0x44ec56`). The portable API therefore accepts the raw seed and advances it once before the first profile draw.

The selector maps `+0x3048` values 0, 1, and 2 to initial profile cursors 0, 11, and 22 (`0x4191af–0x4191d7`). Each profile candidate is drawn at VA `0x419254`. The instructions at `0x41925b–0x419275` scale raw values using `0x80010003`, a left shift by 6, arithmetic shift by 14, and sign correction. For the nonnegative 15-bit RNG output this is `floor(raw * 64 / 32767)`; it is not a shift by 15. When a candidate is at or above the cursor, the cursor becomes `(candidate + 1) & 63` (`0x419277–0x41928a`). The eight row profiles are checked for duplicates at `0x419292–0x4192a3`; a duplicate causes another draw before participant setup.

At the upper endpoint, raw 32767 maps to profile 64. The original getter at `FUN_0044f060` computes `0x46d000 + profile*0x38` without a bounds check, and the row setup at `FUN_0041bfa0` consumes that result. The native implementation records profile 64 as rejected and retries, with a bounded retry count. This is an intentional bounds-safety divergence from the unbounded original path. Initial occupied profile IDs must be distinct and within 0–63; participant slots must be distinct and within the eight-row table.

### Car choice and price threshold

`FUN_0041bfa0` initializes CPU loadout fields to empty/zero, copies selector `+0x3040` money into row `+0x33ec` for mode 6, calls `FUN_0044f880` to compute the profile-derived category, then calls `FUN_0041b4a0` (`0x41bfa0–0x41c085`). `FUN_0044f880` indexes a 32-entry category table using the requested car choice and profile `+0x144 & 3` (`0x44f923–0x44f96a`). `FUN_0044f970` uses profile parity and one of five choice indices to look up a model through the data table at VA `0x46de00` (`0x44f970–0x44f98e`).

For selector mode 6, `FUN_0041b4a0` loads constants 45 and 35 and computes `floor(profile_word * 45 / 32767) + 35`, then multiplies the percentage by the incoming money and divides by 100 (`0x41b531–0x41b586`). The signed division by 32767 uses `0x80010003`; the division by 100 uses `0x51eb851f`, arithmetic shift, and sign correction. It tests five parity-specific models with `FUN_0044f770`, retaining the last whose price is no greater than the threshold, and subtracts the selected model price from row `+0x33ec` (`0x41b588–0x41b5e5`). `FUN_0044f770` prices model indices 0–7 at 9800, 10000, 15000, 20000, 27000, 40000, 52000, and 64000.

### Equipment candidate order and purchase application

`FUN_0044f730` returns front-slot counts `[1,1,2,3,3,2,2,2]`. `FUN_0044f380(model, group, id)` supplies the model-specific equipment eligibility table (`0x44f380–0x44f720`). For a fresh row, `FUN_0041b4a0` enumerates eligible front candidates, chooses one per front slot at site `0x41b867`, and retries the first choice while its price exceeds 1900 (`0x41b835–0x41b905`). It chooses one eligible rear candidate at site `0x41b978` (`0x41b939–0x41b9d5`), enumerates allowed special/engine candidates and motor, tire, and armor levels (`0x41b9d5–0x41bafb`), then builds a randomized level queue. The first front candidate enters the queue without a random call; later choices use `0x41bb62`. If the first tire-upgrade row is beyond queue index 4, site `0x41bc52` swaps it into the first five positions (`0x41bb29–0x41bca4`).

`FUN_0041bcc0` applies this queue against row `+0x33ec` in order. Successful purchases subtract their price and update the row fields; the first unaffordable row stops that participant's purchase loop (`0x41bcde–0x41bf89`). The current row level determines upgrade cost; the queue's third dword is a shuffle/level counter, not the live rear level. Price helpers and their indexed tables are `FUN_0044f080` (front), `FUN_0044f1b0` (rear), `FUN_0044f360` (special 3300/4000), `FUN_0044f300` (engine), `FUN_0044f280` (motor), `FUN_0044f240` (tires), and `FUN_0044f2c0` (armor). In the output API, special IDs 0 and 1 represent ram and active equipment; extra IDs 0 and 1 represent engine choices Jumpjets and Nitro. The latter names come from observed consumers and remain subject to the mode-specific evidence recorded elsewhere.

### Capture assertions and limits

The local seven-CPU capture at `analysis/raw/qa-harness/readiness/cpu-max-roster-7cpu-course0-easy-400ticks/qa-io` uses raw seed 10000. It observes profile IDs `{24,56,17,12,54,29,25}`, front-0 IDs `{2,-1,3,3,-1,3,-1}`, model indices `{0,0,1,0,0,1,1}`, and paint/resource pairs `(1,267)` through `(7,286)` for CPU slots 1–7. Its setup stream contains a duplicate profile-17 draw before profile 29 is accepted, and the final purchase draw is at VA `0x41bc52`. These values are checked by the asset-free roster regression. The capture plan's stored money label says 10000; the observed purchases require at least 11000 for some rows at the recovered car and weapon prices, so that label is stale and is not treated as the participant balance. The request accepts the balance as an input rather than fixing it to one menu value.

The high-budget local `versus-2` capture at `analysis/raw/qa-harness/readiness/versus-2/qa-io` observes profile 24 using model 7/resource 332 with paint 1, front IDs 2 and 7 at levels 5 and 3, rear ID 0 at level 5, and extra ID 1 at level 5. The native roster regression checks these fields and the captured setup RNG endpoint. These capture matches establish this setup path for the recorded seed and settings; they do not establish all profile groups, all money values, every roster ordering, or general race-state parity.

### Implementation and reproduction

- Portable setup: `include/mcr/simulation/versus_roster.hpp` and `src/simulation/versus_roster.cpp`. The output includes the accepted profile draw history, purchase draw sites/states, car choice/category/model, paint/resource, remaining loadout fields, cursor, and final RNG state for initial pickup setup.
- Asset-free regression: `tests/versus/versus_roster_test.cpp` checks the seven-CPU low-budget capture, profile duplicate retry and raw-32767 safety case, high-budget purchases, and a discriminating 19,999/20,000 car-price boundary from the static 45/35 calculation.
- Reproduce: `c++ -std=c++20 -Wall -Wextra -Wpedantic -Iinclude src/simulation/cpu_parameters.cpp src/simulation/versus_roster.cpp tests/versus/versus_roster_test.cpp -o /tmp/mcr14-versus-roster-test && /tmp/mcr14-versus-roster-test` (pass).
- No original runtime recapture or full-versus decision comparison was performed as part of this roster source update. Existing gameplay captures are local references, not redistributed fixtures.

### Local paint assignment

0x4191dd..0x419226 visits all eight records. An existing participant
paint at +0x10 (coordinator +0x33b0 with stride 0x6c) survives.
A value of −1 starts a search at 1, checking all eight rows for a
collision before assignment. The subsequent mode-6 call to 0x41bfa0
pushes zero as the last argument at 0x4192ab, skipping the alternate
paint search at 0x41c0bd. On the normal one-local-driver route with
all CPU rows initially unset, the nth positive free value is n if the
human paint is zero or greater than n, otherwise n+1. Native applies
this to the roster at options confirmation without an RNG call.
0x437531..0x437592 also selects +0x10 on the rating panel. The roster
test checks all 13 human choices and 7 CPU slots against a sequential
search. V8 independently checks paints 1 through 7 for P0 paint 0.
Other human paints are instruction-derived.

## Rematch purchases and starting slots

For the same pinned executable, the selector at VA `0x4195d5`,
`0x41968c` and `0x419704..24` retains mode 6 through the result panels.
The return codes other than 2 and 84 take the `0x41bcc0` call at
`0x4196ff`. At `0x419b33..4a` the credit sum wraps at 32 bits.
The purchase comparison at `0x41bdc6` is signed. The queue count at
`+0x3000` shrinks as bought or invalid entries are removed
(`0x41bf23..68`). An unaffordable entry remains at the front.
The next course uses the same roster and continues the random stream.

The [two-driver observation](MCR-14-CPU.md#v12-a-second-grid-without-reseeding)
shows CPU profile 24 winning, then starting in the human's former
slot with front item 2 at level 2. The remaining queue after initial
setup begins with front 2, front 2, tires, front 2, motor. The inferred
balance is 100 + 1700 − 1100 = 700. The human has 2800. The first
setup consumes 73 gameplay draws and leaves state 1278867794. The
second uses 60 and leaves 3161047662. The 33 intervening cosmetic
draws use a separate stream.

The [eight-driver comparison](MCR-14-CPU.md#v16-hard-rematch-with-seven-computers)
also observes two new extra items and a front upgrade. Participant
identity stays fixed. The starting position assignment at
`0x41b44d..79` uses finishing place. The equal-point rows in overall
rating do not determine the next grid. Reconstruct the course slot
from the car position plus `+0x80c` times the forward vector on
each axis. `FUN_0040d440` reads that model-specific half extent at
`0x40d44e`. Directly comparing positions across different models
would report a false difference of about 0.0332 on this grid.
The exact successor equipment, gameplay draws and new slots are
observed. Unspent CPU money remains inferred from prices and awards.
