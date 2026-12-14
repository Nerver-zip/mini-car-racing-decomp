---
title: "MCR-15 uninterrupted Championship seasons"
summary: "Input journals, full-season observation protocol, run identities, storage checks and comparison boundaries for solo and two-seat Championship."
category: evidence
status: current
tags:
  - mcr-15
  - championship
  - local-multiplayer
  - evidence
---

# Uninterrupted Championship seasons

The executable SHA-256 is
`75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af`.
The DAT SHA-256 is
`0ee5d9ef30701e87ba2524d8f347c5fdddba0812c6b640a3010d46efb8f55ca4`.
All routes below use Easy, seed 10000 and a fresh campaign. A season
includes A through H. Each league visits its five courses twice. The
[earned H replays](MCR-15-ENDING.md#return-from-the-terminal-league)
exercise a different starting state.

## Inputs and native results

A native pilot chose keyboard masks on the six-tick sampling boundary.
Its journal includes menu choices, upgrades and expected results.
Only selections, clicks and the key masks enter the original. The
observer supplies the initial seed and the scheduling controls for
the replay. It never writes positions, awards, placings, contacts,
equipment levels, qualification or subsequent RNG state. These are
scripted input tests. The routes do not measure human playability
or blind performance of the pilot.

The [script generator](../qa_harness/versus_tracks.cpp) accepts
`--pilot-start-at RACE TICK` on a season journal. It holds the human
masks at zero until that tick after the green gate. The setting
applies to all active human seats, using separate steering decisions.
The original timing for the solo pilot stalled on race 76 at the
60,000-tick limit. Testing short delays in six-tick increments on
Moon supplied two winning input sequences. The unmodified two-seat
sequence reaches a loss. These changes affect the generated keys
only. [Course and contact evidence](MCR-15-BOUNDARIES.md) records
separate changes to the simulation.

| Scenario | Earliest allowed input tick on selected races | Updates including tick 0 | H updates | Final H standings and outcome |
| --- | --- | ---: | ---: | --- |
| Solo, pilot 32 | 73 and 76 at 378, 77 at 372, 78 at 366 | 1,348,930 | 192,271 | Row 0 wins with 8300. Row 3 has 4900. |
| Two seats, win | 73, 75, 77, 79 and 80 at 366, 74 at 384, 78 at 372 | 1,405,356 | 202,428 | Alpha wins with 8200. Bravo is fourth with 3700. |
| Two seats, loss | Default | 1,409,627 | 206,699 | CPU row 5 wins with 5900. Alpha and Bravo have 5400 and 4600. |

The [checker](../qa_harness/championship_season.py) pins the entire
journal. The SHA-256 values in table order are

1. `c06a61c2fddf84b98340c54b94f069da3d8bf1d0a38da35cf651ca0fd3ff4a24`
2. `907a5625c126d6e1b6cfea7ed77627ff4a21fc15ff943a9d6e1ce7d0af1f506b`
3. `d236fdce8037c5e6ead9ba7671f4c0d98c0959f902bff91bb505b285f00b0b18`

The first two histories came from release `mcr_versus_tracks` SHA-256
`3e79530542679083e281b9a74c2e9c2e69cb06e2df324e6bbc5e9bc5836b7575`.
The loss used
`124ea98ebe57267df747efa73cd03c14f645603ad21b71e6b61219cc6980e803`.
The pilot exits 1 on elimination. The checker also requires the
complete pinned journal and both final notices to accept that result.

### Three local players on Medium

The native pilot completed all 80 races with three active local seats
after [delaying the first Moon start](MCR-15-BOUNDARIES.md#reproducible-alternate-start).
A separate generation reproduced the pinned journal byte for byte.
Its SHA-256 is
`64be467cd9563cef742205f2a08e2700d156aeb46f147ff358a63b6c124bfbba`.
It records 1,405,032 updates, including 205,627 in H. A CPU won with
9600 points. Charlie finished with 3700, Bravo with 3300 and Alpha
with 3200. The journal requires all three dismissal notices in seat
order. The original and desktop recordings are checked separately.
The [race-40 diagnostic](MCR-15-BOUNDARIES.md#divergence-on-the-original-three-player-medium-route)
records the original's stop under that journal and two additional
native input sequences. The second sequence retains all three local
seats through the final rating and has a validated capture plan.

### Four local players on Easy

The native pilot completed all 80 races with four active local seats and
no delayed starts. The second run produced the same race log byte for
byte. The journal has SHA-256
`85c1cb4171c225ed18332c185ae3f4308469c7b4a58db61edefe5342c4dfdeda`.
It records 1,413,218 updates, including 205,881 in H. A CPU won with
5800 points. Bravo and Delta tied on 4500, Alpha finished with 4100
and Charlie finished with 3800. The loss dismissed all four seats in
profile order, with no film expected by the protocol. This is a native
simulation result. The desktop replay checks the actual notices and
menu return separately.

Recording `20261214T130842Z-1215016` passed the isolated headless smoke
and completed all 80 races. The read-only settlement audit matched the
current native journal's launch accounts, awards, final accounts,
640 ordered results, ratings and qualification flags. The terminal
trace records the four-player loss, zero film calls and a return to
the frontend. The run exited cleanly and restored its disposable
profile. All eight campaign save areas kept their initial bytes.

The earlier native comparison first exceeded the motion limit on
vehicle 6 yaw at global tick 775376, in race 47 on DAT 21. Its
absolute error was `1.001258476e-6` radians against the existing
`1e-6` limit. The current release simulator reports exact yaw
agreement at that tick and at 775375 and 775377.

The full primary comparison passed all 1,413,218 updates across
328 fields under `mcr.championship-season.v1`. Discrete fields
matched exactly. The largest continuous error was `1.137e-13`
under the existing `1e-6` limit. The 88-field lunar comparison
covered 205,881 updates with zero numerical error. Pickups,
accounts, rating, save areas and the terminal trace passed.
The launch comparison verified 9,818,426 total RNG draws.
The candidate simulator SHA-256 was
`0d9e54719b317db60bc9baa4afd932e84cd3b2e908d47a30c3f4d1ccbff75eb2`.
The private `candidate95/four-primary.json` report has SHA-256
`c2202e4d108524adc8b45966a00b0b89ca1f93871cf7b1acdfd687bfff94e503`.
Independent recording `20261214T192527Z-1478337` passed the same
80-race comparison. Both runs produced the same normalized
328-field ledger digest
`7355b77f795d4718c3dead87c00fa8ae04a9e9f623a73870919ba011757fef39`.
The 205,881 lunar updates and ordered pickup and RNG channels also
matched. The repeat finished after all four drivers were dismissed,
returned to the frontend without launching the film, and preserved all
eight save blocks. The private comparison is
`analysis/raw/mcr15/candidate95/four-pair-candidate.json`.

The owner-immunity candidate simulator with SHA-256
`be84c9c871bcee9f8931b01b73c2b079256447daff9cced7a1e9656343fdb6c8`
reproduced the four-player journal and all 2,475,546,413 bytes of the
uncompressed native ledger. Its ledger SHA-256 is
`fefa3497fa19d4217f814506fa1dabb249e3220c4d02008bbceaa3f3aa28b289`.
The streamed [comparison protocol](#comparison-policy) preserves the
two original comparisons for this gameplay trace. The
[desktop image comparison](MCR-15-VIEWS.md#four-seat-desktop-replay)
covers rendering separately.

## Protocol and rejected attempts

The `mcr.championship-season.v1` contract uses the
[circuit ledger](MCR-15-ACCOUNTING.md) and the
[contact channel](MCR-15-MOON.md#terminal-contact-projection) over
the final ten races. The [ending observer](MCR-15-ENDING.md#return-from-the-terminal-league)
records calls to DAT 359 and the next frontend dispatch. In this
contract a terminal callback is required after 80 races. The observer
records only one race frame per launch, at 480. Other scene ticks
need the shorter [desktop comparisons](MCR-15-VIEWS.md).
The [reproduction procedure](../../docs/QA-HARNESS.md#complete-championship-seasons)
includes the two original passes and the separate desktop check.

| Attempt | Last useful prefix | Reason for exclusion |
| --- | --- | --- |
| `20261214T012425Z-656218` | 79 solo settlements, 1,323,389 updates | RNG observer reached eight million calls in race 80. |
| `20261214T012455Z-657278` | 74 two-seat settlements, 1,276,386 updates | Same overflow in the next race. |
| `20261214T014145Z-687235` | 63 two-seat settlements, 1,043,488 updates | Click 355 encountered the rating transition. Click 356 reached only the first driver's turn. |

The prefixes passed the endpoint, account, award, rating and flag
diagnostics. None qualifies as a completed comparison. The revised
[observer](../qa_harness/shim/qa_fun_oracle.h) raises only the season
stream limit to 16,000,000. Overflow is still an error. The batch build
SHA-256 is `f250f8a11499ed46900d06babca7aa0aa9962e6e0c9e7a3c46437925432381a3`.
The regular season observer has SHA-256
`f97465d46a89d0be1cce2a9889b7ad9a17469574359e8e64fbbde860b2903197`.
The batch script waits at least 5.5 seconds after a menu gate and
four seconds after other gates for delays of 2.5 seconds or more.
Each prefix has its own isolated display, writable profile and
observation directory. Screens and proprietary inputs remain private.

## Original observations

The three-seat Medium recording `20261214T114206Z-1144106` matched
the start and final accounts, result rows, ratings and qualification
flags through its first 39 settlements. The
[race-40 trajectory](MCR-15-BOUNDARIES.md#divergence-on-the-original-three-player-medium-route)
diverged and reached the capture limit. This settlement audit covers
the completed prefix.

The [owner-immunity correction](MCR-15-BOUNDARIES.md#owner-immunity-after-the-shooter-is-destroyed)
has a separate journal with SHA-256
`c32a2a29e66bc2f9637c2e2bf64cc33099ba35177a8eabcfc424a521248fbf99`.
Original recording `20261214T195317Z-1507863` finished all 80 races
and matched 640 ordered result rows against it. Alpha and Bravo left
after race 70. Charlie retained participant row and profile slot 2,
then lost after the tenth Moon race. The original returned to the
frontend without calling the film and preserved all eight campaign
save blocks. It exited cleanly and restored the disposable profile.
The settlement audit spans 1,412,950 updates. The full per-tick
comparison and repeat cover motion separately.

The first complete solo recording, `20261214T023815Z-790036`,
contains 1,348,930 ledger rows, 8,217,563 RNG records, 80 ratings
and 298 click captures. The terminal channel records film 359, a
return 104,129 ms later and frontend dispatch. The runner returned
zero and restored the profile. This measures a call interval.
The [decoder comparison](MCR-15-ENDING.md#ending-decoder-comparison)
checks the film images separately.

The first complete two-seat victory, `20261214T024408Z-801987`,
contains 1,405,356 ledger rows, 9,001,388 RNG records, 80 ratings
and 424 click captures. [The last three screens](MCR-15-ENDING.md#local-winner-after-eighty-races)
show Alpha winning and Bravo leaving before the film. Its measured
interval was 104,132 ms. The frontend regained control, the runner
exited with status zero and the profile was restored.

## Comparison policy

The native history covers all eight rows on every update, including
CPU-controlled cars. [The comparator](../qa_harness/circuit_records.py)
checks 328 ledger fields and ordered sparse events. Only motion
allows an absolute difference of 10⁻⁶. The signed x87 indefinite
pattern has a [separate exact comparison](MCR-15-BOUNDARIES.md#cancelling-barrier-normals-on-moon-course-38).
It cannot excuse an unrelated NaN or a different contact tick.
The terminal ten races also compare 88 contact fields. Input keys,
grid and profile snapshots, awards, ratings, qualification and save
blocks have discrete checks. The strict repeat hashes the ledger
with each verified route pointer represented by its route index.
It checks the same plan, configuration, rating, pickup and RNG
streams, and equal semantic reports from distinct original runs.
Wall-clock film durations do not enter that comparison.

The independent Easy recordings all exited cleanly and restored their
profiles. The captured plans agree byte for byte. The original runner
manifests report the same SHA-256 within each pair for the configuration,
ratings, pickups and two RNG channels.

| Route | First recording | Independent repeat |
| --- | --- | --- |
| Solo | `20261214T023815Z-790036` | `20261214T034751Z-918482` |
| Local win | `20261214T024408Z-801987` | `20261214T041221Z-955908` |
| Local loss | `20261214T024945Z-815639` | `20261214T041747Z-962222` |

The manifest check covers those five channel hashes. The strict
comparison additionally reads the captured streams and compares the
semantic reports.

The solo pair passed the strict comparison. Each recording matched
the native history over 1,348,930 updates, with no first divergence
under the declared motion budget. The normalized 328-field ledger
hash was
`c083710fa6f368a05e900fe80be740d8f7794a65512f43d623a5861ebe846a17`
on both runs. The independent lunar comparison covered 192,271
updates and 88 fields in each recording. Both terminal streams
recorded one film call and frontend dispatch.

The two-seat victory also passed the strict repeat over 1,405,356
updates. Its normalized ledger hash was
`f35800184feaeaeca5b51be4fdc7734b8f0e3d2f3348955fc76d3ad2ca8afb59`
in both recordings. The 88-field lunar comparison covered 202,428
updates in each. Both recordings reached Bravo's dismissal, one
film call and frontend dispatch.

The two-seat defeat passed the strict repeat over 1,409,627 updates.
Its normalized ledger hash was
`2a98ccde06b446205753900855c4fc9958cdedc3af3360c53a20afb1779160fd`
in both recordings. The 88-field lunar checks covered 206,699 updates
per run. Both terminal streams returned directly to the frontend
after the two dismissal notices and recorded no film call.

## Full-season comparisons

The first recordings passed the comparison above. The two-seat defeat
`20261214T024945Z-815639` has 1,409,627 ledger rows, 8,966,777 RNG
records, 80 ratings and 425 click captures. Both humans left through
[separate notices](MCR-15-ENDING.md#both-local-drivers-eliminated).
The original returned directly to the frontend. It exited with status
zero and restored the profile.

| Route | Largest finite absolute motion error | Field and zero-based sample in the concatenated history | Money recipients | Repair recipients | Setup and gameplay draws |
| --- | ---: | --- | ---: | ---: | ---: |
| Solo | 5.589 × 10⁻¹³ | Row 3 X velocity, 1,214,303 | 835 | 580 | 12,897 |
| Local win | 8.248 × 10⁻¹³ | Row 0 Y velocity, 1,371,843 | 824 | 543 | 12,807 |
| Local loss | 1.137 × 10⁻¹³ | Row 7 Y, 46,860 | 820 | 545 | 12,807 |
| Local four-player loss | 1.137 × 10⁻¹³ | Row 6 X, 1,092,791 | 765 | 519 | 13,118 |

The solo and two-player routes first differed in the X
velocity of row 0 at tick 360, an absolute error of 8.43 × 10⁻²³.
Maximum numerical error was zero in the 88-field lunar comparison.
Pitch had 615,581, 645,540 and 668,599 signed-zero differences
respectively. The separate exact check counted 1,290, 617 and 1,514
indefinite motion samples, with 720, 480 and 960 in the lunar height
projection. The collection counts sum recipients per event. They do
not count initial slots or expired objects. Total RNG records also
include presentation draws.

A second native generation with `mcr_versus_tracks` SHA-256
`c56af7baa446b4c4ef100d94ee73fbcdd13aa3d8b42fb880c300fd797f692575`
matched the three journals, the seven promotion files and every byte
of each uncompressed native ledger. This controls for the different
generators used in the first runs. The following hashes are for the
uncompressed native histories in the same order as the table.

The owner-immunity candidate reproduced all three streams byte for byte
during an independent generation, along with each pinned journal and the
earned solo Moon checkpoint. The streaming audit retained the digests and
results. Together with the separate four-player control above, this verifies
that the correction preserves these four previously compared native routes.

| Bytes | SHA-256 |
| ---: | --- |
| 2,378,996,250 | `75d8ceb82890eeb1f5ba1bf985ef786f334590ac3c707b11255ac10186d5c0f7` |
| 2,471,005,136 | `e8cd64ec28940f11d16df3ced4b248dccfb090f23f340a2bd0cb5c3fbed2d67b` |
| 2,480,887,333 | `b6597a20a7e02ddbc8717af80b7f97a5f734dd8a5cca54d779ae762ff0769d53` |
