# Agent instructions — Asphalt Duell reconstruction

This is an evidence-driven reverse-engineering and source-port project. Work
one testable milestone at a time; distinguish **observed**, **inferred**, and
**unverified** statements. Never label speculative code as faithful decompilation.

## Invariants

1. Treat REA/Ghidra pseudocode as a hypothesis, not truth. Cite binary SHA-256,
   function RVA, instruction/reference, and, when possible, a reference trace.
2. Keep original executables and extracted resources under ignored local
   directories (`original/`, `extracted/`, `private/`, `analysis/raw/`). Do not
   commit or publish them, or import code/resources from third-party downloads.
3. Use the hash-pinned Asphalt Duell build as the canonical reference. Never
   transfer offsets, signatures or assumptions between different binary hashes
   without verification. eGames Mini Car Racing compatibility is out of scope
   unless the owner explicitly changes the project scope.
4. Make portable game logic independent of SDL, graphics and the filesystem.
   Implement platform services behind small interfaces after evidence exists.
5. New reverse-engineered functions require evidence and regression tests.
   Numerical precision, fixed-point behavior, frame timing and RNG order matter.
6. Tests and CLI builds must work headlessly on Linux without the original game.
   Asset-dependent tests should skip clearly when local game data is missing.
7. Do not modify or bypass copy protection, distribute proprietary material,
   execute untrusted installers or fetch game binaries without user approval.
8. Keep findings in `analysis/evidence/`, decisions in `docs/`, specs in
   `formats/`, and engine source under `src/` and `include/mcr/`.
9. Provide a PR/goal report with reproducible commands, evidence references,
   tests, limitations, and unresolved questions. A compile pass is not proof
   of behavioral compatibility.
10. Always execute local builds and test suites before pushing or opening PRs.
    Because remote CI jobs are skipped for draft pull requests, a skipped remote
    check is never verification. Never rely on remote CI to catch build breaks,
    test regressions, or runtime issues.

## Differential behavior checks

For changes to covered simulation state, use the versioned
[state oracle](docs/QA-HARNESS.md#differential-state-oracle) on representative
canonical captures in the authorized local environment. Reuse verified traces
when only C++ changes. Recapture after changes to the projection, checkpoint,
inputs or shim, and run an independent original repeat for new protocols.
Record the schema, scenario, scope, policy and first failure or maximum errors.
Investigate the first divergence against instructions before changing a rule.
Keep asset-free regression tests in CTest. For the opponent handoff require
the [complete suite](docs/QA-HARNESS.md#run-a-comparison-suite) on the
candidate commit with `certified=true`. Record which matrix rows ran,
including strict repeats. A case filter is for diagnosis only.
If media, capture or authorization
is missing, record the differential check as unverified. A skip proves nothing.

## Comparing with the original

The Enhanced graphics features (native resolution, widescreen, enhanced
textures and filtering) change the picture on purpose, so an Enhanced
picture differs from the original by design.

- Make every comparison with the original in the Classic experience, at the
  original's own resolution (640x480) and with every Enhanced graphics
  feature off. Existing comparisons were made this way and keep their meaning.
- Never report an Enhanced picture as matching the original, and never
  record its intended differences as a deviation or a regression.
- Judge Enhanced graphics against Classic: the same scene, positions, order
  and timing, with better quality. Those checks support no fidelity claim.
- Enhanced graphics must not change simulation state. The state oracle and
  the Classic comparisons apply to them unchanged.

## Reading order

1. This file, then `docs/HANDOFF.md` (current state and next step).
2. `docs/INDEX.md` (global map; choose documents by subsystem).
3. `docs/decisions/0001-ASPHALT-DUELL-REFERENCE.md`, `docs/ROADMAP.md`,
   `docs/WORKFLOW.md`.
4. For a function or subsystem: its row in `docs/FUNCTION_MAP.md`, then the
   linked evidence note and `formats/` specification. Before investigating an
   original routine, also consult `docs/EXECUTABLE-INVENTORY.md`,
   `docs/PRESERVATION-AUDIT.md`, `docs/RACE-PATH-MAP.md` and the call graph.
5. Before claiming a match with the original: `docs/COMPARISON.md`; for known
   differences: `docs/DEVIATIONS.md`.

`docs/RESEARCH-LOG.md`, `docs/GOAL-00.md` and `docs/MCR-06-HANDOFF.md` are
historical records; read them for chronology, not current state. Do not add a
chapter to `docs/HANDOFF.md` per session: replace outdated current-state text
and keep dated detail in evidence notes. Markdown filenames are uppercase and
every tracked `.md` file outside the repository root carries the
frontmatter schema defined in `docs/INDEX.md` (root documents carry none); run `python3 analysis/scripts/check_docs.py` after
documentation changes.

## Low-level reconstruction rules

Detailed procedure: `docs/WORKFLOW.md#low-level-reconstruction-rules`.

- Verify signedness, extension, shift kind, overflow and fixed-point rounding
  against the original x86 instructions, not Ghidra pseudocode alone.
- Recover the complete routine; record any unreconstructed portion explicitly
  (`PARTIALLY_IMPLEMENTED` in `docs/FUNCTION_MAP.md`).
- Verify the actual calling context (state initialization, inputs, call order,
  publication, consumers, frame/tick relationship). Isolated helper tests do not
  prove integration.
- Passing tests, an implemented feature, a plausible result and a match with the
  original are different claims; use the levels in `docs/COMPARISON.md`.

## Executable inventory maintenance

Before investigating an original routine, consult the MCR-11 inventory and
preservation audit: `docs/EXECUTABLE-INVENTORY.md`,
`docs/PRESERVATION-AUDIT.md`, `docs/RACE-PATH-MAP.md`,
`analysis/inventory/callgraph.json` and the function's `docs/FUNCTION_MAP.md`
row. The inventory is a snapshot, not a substitute for the instructions.

When understanding, implementation or fidelity changes:

1. Record the evidence note and update the curated `docs/FUNCTION_MAP.md` row
   (status, native path, fidelity, limitations).
2. Update `analysis/inventory/manual_review.json` when a classification,
   fidelity judgment, known divergence or conflicting-status adjudication
   changes. Adjudications require a resolution, rationale and evidence.
3. Regenerate the derived audit layer after relevant changes:
   `python3 analysis/scripts/mcr_preservation_audit.py`.
4. Never hand-edit generated JSON or `COVERAGE-SUMMARY.md`, and never claim
   fidelity solely from compilation, unit tests, static reachability or
   indirect observations.

Maintenance levels:

- **Ordinary native implementation changes:** update code and tests only; no
  inventory regeneration unless recorded evidence or classifications changed.
- **New or revised reverse-engineering evidence:** update curated records and
  run the audit generator.
- **Ghidra function discovery, function-boundary or analysis-configuration
  changes:** re-export the inventory
  (`analysis/scripts/export_mcr_inventory.sh`) and regenerate the dependent
  audit artifacts.

`python3 analysis/scripts/mcr_preservation_audit.py --check` verifies that the
committed artifacts are current; it never writes. Ordinary changes do not
require Ghidra, Wine or differential gameplay runs. Detailed procedure:
`docs/WORKFLOW.md#executable-inventory-maintenance`; data schema:
`analysis/inventory/README.md`.

## Runtime display isolation

- For authorized Wine experiments, use the runner's default headless mode.
  Its isolation smoke test must pass before launching the game. Treat a failed
  Xvfb, Xauthority, or sandbox check as a stop; never fall back to the host
  display automatically.
- Use `--display-mode host` only when the user explicitly requests a host
  graphical session. Do not send input to the host desktop or capture it.
  Automated input and screenshots belong to the isolated virtual display.
- Keep the dedicated Wine prefix, verified read-only media, network isolation,
  bounded execution, and per-run cleanup. Keep screenshots and traces under
  ignored local paths; do not commit them.

## Commit messages

Use [Conventional Commits](https://www.conventionalcommits.org/) for every
commit and every PR title:

- Format: `type(scope): imperative summary` (summary at most 72 characters, no
  trailing period). The scope is optional but preferred, for example
  `feat(fun-modes): ...`, `fix(sim): ...`, `docs(agents): ...`.
- Types: `feat`, `fix`, `docs`, `test`, `refactor`, `perf`, `build`, `ci`,
  `chore`, `revert`. Reverse-engineering evidence-only changes use `docs`
  (notes, specs) or `test` (regression fixtures).
- Mark breaking changes with `!` after the type/scope or a `BREAKING CHANGE:`
  footer.
- Use the body to state what was observed versus inferred and to cite
  milestone, evidence note, or function RVA references; keep milestone labels
  (for example `MCR-12`) in the body or scope, not as the type.
- Keep any required attribution trailers at the end of the message.
- Do not rewrite already-merged history to apply this rule; it governs new
  commits and unmerged feature branches.

## Local test execution and validation policy

- Run local builds and tests before committing, pushing, or opening pull requests:
  ```bash
  cmake --preset dev && cmake --build --preset dev && ctest --preset dev --output-on-failure
  cmake --preset core && cmake --build --preset core && ctest --preset core --output-on-failure
  ```
- Because remote CI checks are skipped for draft pull requests, remote CI cannot be relied upon to validate changes. A skipped check is never proof of correctness.
- When local canonical assets are present, execute the corresponding asset validation targets and report their results clearly.


## GitHub PR Evidence and Media Attachments

When publishing visual evidence (screenshots, rendered outputs, diagrams, or recordings) to GitHub Pull Requests or Issues, always use the GitHub CLI (`gh`) native attachment functionality.

### Requirements

- Use `gh` version 2.99.0 or newer, with valid authentication and repository write access.
- **Always upload media using `gh ... --attach`.** Never manually construct or guess GitHub attachment URLs.
- Never use `raw.githubusercontent.com`, local filesystem paths, or temporary signed URLs as final PR evidence links.
- Store generated evidence in a local, Git-ignored directory unless the files are explicitly intended to be version-controlled.
- Do not commit temporary screenshots or recordings solely for PR documentation.
- Use descriptive filenames and meaningful Markdown alt text.
- Check that screenshots contain no credentials, tokens, or unrelated sensitive information before uploading.

### Publishing Evidence

When creating or updating a PR, prefer embedding evidence directly in its description.

Example PR body:

```markdown
## Visual Evidence

### Before
![Before implementation](./artifacts/pr-evidence/before.png)

### After
![After implementation](./artifacts/pr-evidence/after.png)
```

Upload the referenced files using:

```bash
gh pr edit <PR_NUMBER> \
  --body-file /tmp/pr-body.md \
  --attach ./artifacts/pr-evidence/before.png \
  --attach ./artifacts/pr-evidence/after.png
```

The GitHub CLI automatically replaces matching local Markdown references with uploaded attachment URLs while preserving their positions and alt text.

For additional evidence in a comment:

```bash
gh pr comment <PR_NUMBER> \
  --attach './artifacts/pr-evidence/result.png#Final rendered result'
```

### Verification

After publishing:

1. Check the command exit status and investigate partial upload failures.
2. Inspect the published PR with `gh pr view <PR_NUMBER> --json body,url`.
3. Confirm that the final Markdown contains GitHub-hosted attachment URLs, not local paths or temporary signed URLs.
4. Verify that all expected evidence is present and correctly referenced.
5. Avoid duplicate uploads when updating an existing PR.
6. Remember that private repository attachments may require authenticated access. Do not claim public accessibility without verification.

If attachment support is unavailable, upgrade `gh` or report the blocker. Do not silently fall back to unreliable image links.

**A PR requiring visual evidence is not considered complete until that evidence has been uploaded and verified.**
