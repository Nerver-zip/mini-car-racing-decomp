#!/usr/bin/env bash
# Reproducible headless Ghidra function-inventory export for Asphalt Duell.
#
# Usage:
#   bash analysis/scripts/export_mcr_inventory.sh            # reuse project
#   bash analysis/scripts/export_mcr_inventory.sh --reanalyze
#   bash analysis/scripts/export_mcr_inventory.sh --no-audit
#
# The canonical executable is read from original/asphalt-duell/AsphaltDuell.exe
# (override with MCR_EXE). The Ghidra project is created under the Git-ignored
# analysis/raw/ghidra-inventory/ directory; neither the project nor the
# executable is committed. The exporter writes only addresses, sizes, symbol
# metadata and reference relationships to analysis/inventory/.
#
# The script runs the exporter twice and requires byte-identical output before
# installing the files. It then runs the reconciliation/audit generator unless
# --no-audit is given.

set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$REPO_ROOT"

EXE="${MCR_EXE:-original/asphalt-duell/AsphaltDuell.exe}"
EXPECTED_SHA256="75df2508c80c99777bb42b03014db6c9c5ec0f9496429c66f251832ab26d18af"
GHIDRA_HOME="${GHIDRA_HOME:-/opt/ghidra}"
ANALYZE_HEADLESS="${ANALYZE_HEADLESS:-$GHIDRA_HOME/support/analyzeHeadless}"
PROJECT_LOCATION="analysis/raw/ghidra-inventory"
PROJECT_NAME="project"
OUT_DIR="analysis/inventory"
SCRIPT_PATH="analysis/ghidra"
ANALYSIS_TIMEOUT_SECONDS="${MCR_GHIDRA_ANALYSIS_TIMEOUT:-900}"

REANALYZE=0
RUN_AUDIT=1
for arg in "$@"; do
  case "$arg" in
    --reanalyze) REANALYZE=1 ;;
    --no-audit) RUN_AUDIT=0 ;;
    -h|--help)
      sed -n '2,24p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'
      exit 0
      ;;
    *)
      echo "unknown argument: $arg" >&2
      exit 2
      ;;
  esac
done

if [[ ! -f "$EXE" ]]; then
  echo "canonical executable not found: $EXE" >&2
  echo "set MCR_EXE to the hash-pinned AsphaltDuell.exe" >&2
  exit 1
fi
if [[ ! -x "$ANALYZE_HEADLESS" ]]; then
  echo "Ghidra analyzeHeadless not found: $ANALYZE_HEADLESS" >&2
  echo "set GHIDRA_HOME or ANALYZE_HEADLESS" >&2
  exit 1
fi

ACTUAL_SHA256="$(sha256sum "$EXE" | awk '{print $1}')"
if [[ "$ACTUAL_SHA256" != "$EXPECTED_SHA256" ]]; then
  echo "executable hash mismatch" >&2
  echo "  expected: $EXPECTED_SHA256" >&2
  echo "  actual:   $ACTUAL_SHA256" >&2
  exit 1
fi

mkdir -p "$PROJECT_LOCATION" "$OUT_DIR"
SOURCE_REVISION="$(git rev-parse --short=12 HEAD 2>/dev/null || echo unknown)"

if [[ "$REANALYZE" -eq 1 || ! -f "$PROJECT_LOCATION/$PROJECT_NAME.gpr" ]]; then
  echo "importing and analyzing $EXE (this takes about 3-4 minutes)"
  rm -rf "$PROJECT_LOCATION/$PROJECT_NAME.gpr" "$PROJECT_LOCATION/$PROJECT_NAME.rep"
  "$ANALYZE_HEADLESS" "$PROJECT_LOCATION" "$PROJECT_NAME" \
    -import "$EXE" \
    -overwrite \
    -analysisTimeoutPerFile "$ANALYSIS_TIMEOUT_SECONDS" \
    > "$PROJECT_LOCATION/import.log" 2>&1
  echo "analysis log: $PROJECT_LOCATION/import.log"
else
  echo "reusing analyzed project: $PROJECT_LOCATION/$PROJECT_NAME.gpr"
fi

TMP_A="$(mktemp -d "$PROJECT_LOCATION/export-a.XXXXXX")"
TMP_B="$(mktemp -d "$PROJECT_LOCATION/export-b.XXXXXX")"
cleanup() {
  rm -rf "$TMP_A" "$TMP_B"
}
trap cleanup EXIT

run_export() {
  local out="$1"
  local log="$2"
  "$ANALYZE_HEADLESS" "$PROJECT_LOCATION" "$PROJECT_NAME" \
    -process AsphaltDuell.exe \
    -noanalysis \
    -scriptPath "$SCRIPT_PATH" \
    -postScript ExportFunctionInventory.java "$out" "$SOURCE_REVISION" \
    > "$log" 2>&1
  grep -q "ExportFunctionInventory.java> exported" "$log"
}

echo "running deterministic export pass 1"
run_export "$TMP_A" "$PROJECT_LOCATION/export-a.log"
echo "running deterministic export pass 2"
run_export "$TMP_B" "$PROJECT_LOCATION/export-b.log"

FILES=(functions.json callgraph.json imports.json gaps.json unresolved_indirect.json metadata.json)
for file in "${FILES[@]}"; do
  left="$(sha256sum "$TMP_A/$file" | awk '{print $1}')"
  right="$(sha256sum "$TMP_B/$file" | awk '{print $1}')"
  if [[ "$left" != "$right" ]]; then
    echo "non-deterministic export for $file" >&2
    echo "  pass 1: $left" >&2
    echo "  pass 2: $right" >&2
    exit 1
  fi
done
echo "determinism check passed: both passes produced identical files"

for file in "${FILES[@]}"; do
  cp "$TMP_A/$file" "$OUT_DIR/$file"
done
echo "installed inventory files in $OUT_DIR"

if [[ "$RUN_AUDIT" -eq 1 ]]; then
  python3 analysis/scripts/mcr_preservation_audit.py
fi

echo "done"
