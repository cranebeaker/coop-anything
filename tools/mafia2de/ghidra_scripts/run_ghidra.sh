#!/usr/bin/env bash
# Ghidra headless analysis for Mafia II Definitive Edition.
#
# The Lua VM is statically linked into the 64-bit main executable, so that
# is the only binary worth a full analysis. The x86 Lua_ReleaseDLL.dll and
# friends that ship with the game are 2010 SDK leftovers that the 64-bit
# executable does not import.
#
# Usage: run_ghidra.sh [stage]
#   stage 1  -> quick check on a small binary (compile + smoke test)
#   stage 2  -> the main executable (slow: hours)
#   stage 3  -> decompile a list of addresses (needs a saved project)
#
# Paths are taken from the environment so the script is not tied to one
# machine:
#   GHIDRA            Ghidra installation
#   MAFIA2DE_TEST_COPY  root of an isolated copy of the game
#   PROJECT_DIR       where the Ghidra project is kept
#   OUT_DIR           where the reports are written
# Everything else defaults to a location inside the repository's local/
# directory, which is ignored by git.
set -u

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"

GHIDRA="${GHIDRA:-D:/Tools/ghidra_12.1.4_PUBLIC}"
TEST_COPY="${MAFIA2DE_TEST_COPY:-D:/Mafia2DE_test}"
GAME_DIR="${GAME_DIR:-$TEST_COPY/pc}"
PROJECT_DIR="${PROJECT_DIR:-$REPO_ROOT/local/mafia2de/ghidra}"
OUT_DIR="${OUT_DIR:-$REPO_ROOT/local/mafia2de/ghidra_out}"
SCRIPT_DIR="$REPO_ROOT/tools/mafia2de/ghidra_scripts"

STAGE="${1:-1}"
MEM="${GHIDRA_HEADLESS_MAXMEM:-6G}"

mkdir -p "$OUT_DIR" "$PROJECT_DIR"
cd "$OUT_DIR" || exit 1

case "$STAGE" in
  1) TARGETS=(
        "$GAME_DIR/XBOXLibsWrapper_Release.dll"
     )
     KEEP_PROJECT="${KEEP_PROJECT:-0}" ;;
  2) TARGETS=(
        "$GAME_DIR/Mafia II Definitive Edition.exe"
     )
     KEEP_PROJECT="${KEEP_PROJECT:-0}" ;;
  3) TARGETS=()   # reuse the saved project
     KEEP_PROJECT=1 ;;
  *) echo "unknown stage: $STAGE"; exit 1 ;;
esac

PROJECT_NAME="${PROJECT_NAME:-Mafia2DE_stage${STAGE}}"

IMPORTS=()
for t in "${TARGETS[@]}"; do
  if [ -f "$t" ]; then
    IMPORTS+=(-import "$t")
    echo "target: $t"
  else
    echo "MISSING: $t"
  fi
done

PROJECT_ARGS=()
if [ ${#IMPORTS[@]} -eq 0 ]; then
  echo "no import, reusing existing project"
else
  PROJECT_ARGS=("${IMPORTS[@]}")
fi

echo "=== Ghidra headless, stage $STAGE, $(date) ==="

DELETE_ARGS=()
if [ "$KEEP_PROJECT" = "0" ]; then
  DELETE_ARGS=(-deleteProject)
fi

GHIDRA_HEADLESS_MAXMEM="$MEM" \
"$GHIDRA/support/analyzeHeadless.bat" \
  "$PROJECT_DIR" "$PROJECT_NAME" \
  "${PROJECT_ARGS[@]}" \
  -scriptPath "$SCRIPT_DIR" \
  -postScript DumpStrings.java \
  -postScript FindLuaRegTables.java \
  -postScript FindMissionFunctions.java \
  -postScript FindVTables.java \
  -postScript StringXRefs.java \
  -analysisTimeoutPerFile 1800 \
  "${DELETE_ARGS[@]}" \
  2>&1 | tee "$OUT_DIR/stage${STAGE}.log"

echo "=== done $(date) ==="
ls -la "$OUT_DIR"
