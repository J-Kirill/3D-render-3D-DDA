#!/usr/bin/env bash

set -euo pipefail

BUILD_DIR="${1:-cmake-build-profiling-asm}"
EXE="$BUILD_DIR/raycast_bench"
PROFILE_EXE="$BUILD_DIR/raycast_bench_profile"
REPORT_DIR="$BUILD_DIR/reports"

mkdir -p "$REPORT_DIR"

# Сборка бенчмарка.
cmake --build "$BUILD_DIR" --target raycast_bench -j8

# Удаление локальных символов из копии программы.
objcopy --discard-all "$EXE" "$PROFILE_EXE"

# Профилирование на одном логическом ядре.
taskset -c 0 perf record \
    -e cycles:u -F 999 \
    -o "$REPORT_DIR/perf.data" \
    -- "$PROFILE_EXE"

# Общий отчёт.
perf report --stdio --no-children \
    -i "$REPORT_DIR/perf.data" \
    > "$REPORT_DIR/bench_profile.txt"

# Профиль реализации на C.
perf annotate --stdio --symbol=raycast -M intel \
    -i "$REPORT_DIR/perf.data" \
    > "$REPORT_DIR/bench_c.txt"

# Профиль реализации на NASM.
perf annotate --stdio --symbol=raycast_asm -M intel \
    -i "$REPORT_DIR/perf.data" \
    > "$REPORT_DIR/bench_asm.txt"

echo "Reports saved to $REPORT_DIR"
