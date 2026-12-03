#!/bin/bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
TEST_BIN="$SCRIPT_DIR/gthree-reference-renderer"
REF_DIR="$SCRIPT_DIR/../../tests/reference"
if [ ! -d "$REF_DIR" ]; then
    REF_DIR="$(dirname "$SCRIPT_DIR")/tests/reference"
fi
OUT_DIR="$SCRIPT_DIR/test-output"
MODE=compare

while [ $# -gt 0 ]; do
    case "$1" in
        --update-ref) MODE=update-ref; shift ;;
        --ref-dir|--test-bin|--output-dir)
            [ $# -ge 2 ] || { echo "Missing value for $1" >&2; exit 1; }
            case "$1" in
                --ref-dir) REF_DIR="$2" ;;
                --test-bin) TEST_BIN="$2" ;;
                --output-dir) OUT_DIR="$2" ;;
            esac
            shift 2
            ;;
        *)
            echo "Usage: $0 [--update-ref] [--ref-dir DIR] [--test-bin FILE] [--output-dir DIR]" >&2
            exit 1
            ;;
    esac
done

[ -x "$TEST_BIN" ] || { echo "Test binary not found: $TEST_BIN" >&2; exit 1; }
[ -d "$REF_DIR" ] || { echo "Reference directory not found: $REF_DIR" >&2; exit 1; }

fuzzy_compare() {
    local metric status=0 pixels
    if ! command -v compare >/dev/null; then
        cmp -s "$1" "$2"
        return $?
    fi
    metric=$(compare -metric AE -fuzz 5% "$1" "$2" /dev/null 2>&1) || status=$?
    DIFF_RESULT="$metric"
    if [ "$status" -gt 1 ]; then
        echo "Image comparison failed: $metric" >&2
        return 2
    fi
    read -r pixels _ <<< "$metric"
    if [[ ! "$pixels" =~ ^[0-9]+([.][0-9]+)?([eE][+-]?[0-9]+)?$ ]]; then
        echo "Invalid comparison metric: $metric" >&2
        return 2
    fi
    awk -v pixels="$pixels" 'BEGIN { exit !(pixels <= 10) }'
}

listing=$("$TEST_BIN" --list)
mapfile -t TESTS < <(sed -n 's/^  //p' <<< "$listing")
[ "${#TESTS[@]}" -gt 0 ] || { echo "No visual tests listed" >&2; exit 1; }
mkdir -p "$OUT_DIR"
RUN_DIR=$(mktemp -d "$OUT_DIR/run-XXXXXX")
DIFF_DIR="$RUN_DIR/diffs"
mkdir -p "$DIFF_DIR"
echo "Binary: $TEST_BIN"
echo "Output: $RUN_DIR"
echo "Reference: $REF_DIR"

FAIL=0
for test in "${TESTS[@]}"; do
    log="$RUN_DIR/$test.log"
    if ! "$TEST_BIN" --output-dir "$RUN_DIR" "$test" >"$log" 2>&1; then
        echo "  $test: FAIL (render process)"
        cat "$log" >&2
        FAIL=$((FAIL + 1))
    elif grep -Eq 'CRITICAL|Compile failure|Linker failure|assertion failed' "$log"; then
        echo "  $test: FAIL (render diagnostics)"
        cat "$log" >&2
        FAIL=$((FAIL + 1))
    elif [ ! -f "$RUN_DIR/$test.png" ]; then
        echo "  $test: FAIL (no output)"
        cat "$log" >&2
        FAIL=$((FAIL + 1))
    fi
done
[ "$FAIL" -eq 0 ] || { echo "$FAIL render failures" >&2; exit 1; }

PASS=0
CHANGED=0
NEW=0
updates=()
for test in "${TESTS[@]}"; do
    image="$RUN_DIR/$test.png"
    ref="$REF_DIR/$test.png"
    if [ ! -f "$ref" ]; then
        echo "  $test: NEW (no reference)"
        NEW=$((NEW + 1))
        updates+=("$test")
    elif fuzzy_compare "$ref" "$image"; then
        echo "  $test: PASS"
        PASS=$((PASS + 1))
    else
        status=$?
        [ "$status" -eq 1 ] || exit 1
        echo "  $test: DIFF ($DIFF_RESULT px)"
        CHANGED=$((CHANGED + 1))
        updates+=("$test")
        if command -v compare >/dev/null; then
            compare "$ref" "$image" -compose src "$DIFF_DIR/$test-delta.png" 2>/dev/null || true
        fi
    fi
done

if [ "$MODE" = update-ref ]; then
    for test in "${updates[@]}"; do
        cp "$RUN_DIR/$test.png" "$REF_DIR/$test.png"
    done
    echo "Reference images: ${#updates[@]} updated, $PASS unchanged."
else
    echo "Results: $PASS passed, $CHANGED changed, $NEW new"
    [ "$CHANGED" -eq 0 ] && [ "$NEW" -eq 0 ]
fi
