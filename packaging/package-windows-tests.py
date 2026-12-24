#!/usr/bin/env python3
"""Bundle the asset-free Windows tests for a native Windows run (MCR-18).

    python3 packaging/package-windows-tests.py [--build build/windows-core] [--out dist]

Reads the CTest list of a configured MinGW-w64 build, keeps every test
that runs one .exe whose arguments are tracked files under tests/ or assets/, and
writes a zip with those executables, the fixtures and run-tests.ps1. The
runner reproduces CTest's pass, fail and skip-return-code rules and
prints the arithmetic fingerprint of the deterministic math test. Tests
that need local captures, Python or host tools are listed as omitted.
"""
import argparse
import json
from pathlib import Path, PurePosixPath
import shutil
import subprocess
import zipfile

ROOT = Path(__file__).resolve().parents[1]

RUNNER = r"""# Run the bundled asset-free tests natively on Windows (MCR-18).
#   powershell -ExecutionPolicy Bypass -File run-tests.ps1
$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$tests = Get-Content -Raw -Path (Join-Path $here 'tests.json') | ConvertFrom-Json
$log = Join-Path $here 'results.txt'
# Tee-Object -Append writes UTF-16 in Windows PowerShell 5.1; keep one encoding.
function Report([string]$line) { Add-Content -Path $log -Value $line; Write-Output $line }
"system: $((Get-CimInstance Win32_OperatingSystem).Caption) $((Get-CimInstance Win32_OperatingSystem).Version)" | Set-Content $log
"cpu: $((Get-CimInstance Win32_Processor | Select-Object -First 1).Name)" | Add-Content $log
$passed = 0; $failed = 0; $skipped = 0
foreach ($t in $tests) {
    $exe = Join-Path $here $t.exe
    $arguments = @($t.args | ForEach-Object { Join-Path $here $_ })
    $out = Join-Path $here ('logs\' + $t.name + '.txt')
    New-Item -ItemType Directory -Force -Path (Split-Path $out) | Out-Null
    Push-Location $here
    # Windows PowerShell 5.1 turns each redirected stderr line of a native
    # program into an error record, which 'Stop' would make terminating.
    $ErrorActionPreference = 'Continue'
    try {
        & $exe @arguments *> $out
        $code = $LASTEXITCODE
    } finally { $ErrorActionPreference = 'Stop'; Pop-Location }
    if ($null -ne $t.skip -and $code -eq $t.skip) { $state = 'SKIP'; $skipped++ }
    elseif ($code -eq 0) { $state = 'PASS'; $passed++ }
    else { $state = "FAIL ($code)"; $failed++ }
    Report "$state $($t.name)"
}
$fingerprint = Select-String -Path (Join-Path $here 'logs\deterministic-math.txt') -Pattern 'arithmetic fingerprint' | Select-Object -First 1
Report "$($fingerprint.Line)"
Report "passed $passed, failed $failed, skipped $skipped of $($tests.Count)"
if ($failed) { exit 1 }
"""


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", type=Path, default=ROOT / "build/windows-core")
    parser.add_argument("--out", type=Path, default=ROOT / "dist")
    parser.add_argument("--name", default="mini-car-racing-windows-x86_64-tests")
    args = parser.parse_args()
    build = args.build.resolve()
    listing = json.loads(subprocess.check_output(
        ["ctest", "--test-dir", str(build), "--show-only=json-v1"]))
    tracked = set(subprocess.check_output(["git", "ls-files", "tests", "assets"], cwd=ROOT,
                                          text=True).splitlines())
    stage = args.out / args.name
    shutil.rmtree(stage, ignore_errors=True)
    stage.mkdir(parents=True)
    kept, omitted = [], []
    for test in listing["tests"]:
        command = test.get("command", [])
        properties = {p["name"]: p["value"] for p in test.get("properties", [])}
        # The windows presets run each test through the wine emulator.
        if len(command) >= 2 and Path(command[0]).name == "wine":
            command = command[1:]
        exe = Path(command[0]) if command else None
        files = [Path(a) for a in command[1:]]
        relative = [a.relative_to(ROOT).as_posix() if a.is_relative_to(ROOT) else None
                    for a in files]
        if (exe is None or exe.suffix != ".exe" or not exe.is_relative_to(build)
                or any(r is None or r not in tracked for r in relative)):
            omitted.append(test["name"])
            continue
        shutil.copy2(exe, stage / exe.name)
        # The manifest of an asset package stands for the whole package.
        needed = {file for r in relative for file in tracked
                  if file == r or r.startswith("assets/") and file.startswith(r.rsplit("/", 1)[0] + "/")}
        for r in sorted(needed):
            (stage / r).parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(ROOT / r, stage / r)
        kept.append(dict(name=test["name"], exe=exe.name,
                         args=[str(PurePosixPath(r)).replace("/", "\\") for r in relative],
                         skip=int(properties["SKIP_RETURN_CODE"])
                         if "SKIP_RETURN_CODE" in properties else None))
    # The stand-in program that the launcher tests install and start.
    shutil.copy2(build / "mcr_fake_game.exe", stage)
    if not kept:
        # CTest drops the command of a test whose emulator it cannot find.
        raise SystemExit("no test bundled: build the tests first, and install Wine "
                         "or configure with -DCMAKE_CROSSCOMPILING_EMULATOR=")
    (stage / "tests.json").write_text(json.dumps(kept, indent=1) + "\n")
    (stage / "run-tests.ps1").write_text(RUNNER.replace("\n", "\r\n"))
    (stage / "OMITTED.txt").write_text(
        "Tests that need local captures, Python or host tools (not bundled):\r\n" +
        "".join(f"  {name}\r\n" for name in omitted))
    archive = args.out / f"{args.name}.zip"
    archive.unlink(missing_ok=True)
    with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED) as bundle:
        for path in sorted(stage.rglob("*")):
            if path.is_file():
                info = zipfile.ZipInfo(f"{args.name}/{path.relative_to(stage).as_posix()}",
                                       (2026, 1, 1, 0, 0, 0))
                info.compress_type = zipfile.ZIP_DEFLATED
                bundle.writestr(info, path.read_bytes())
    print(f"{len(kept)} tests bundled, {len(omitted)} omitted: {archive}")


if __name__ == "__main__":
    main()
