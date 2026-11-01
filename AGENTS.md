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

**Start here:** `docs/decisions/0001-asphalt-duell-reference.md`,
`docs/roadmap.md` and `docs/workflow.md`. `docs/goal-00.md` is the historical
initial research brief.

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
