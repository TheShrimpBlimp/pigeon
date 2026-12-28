#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
set -eu
cd "$(dirname "$0")/.."
PIGEON_TEST_OUT=build/pigeon-tests/recovery
mkdir -p "$PIGEON_TEST_OUT"
PYTHON=${PYTHON:-python3}
CC=${CC:-cc}
"$PYTHON" tests/pigeon_recovery_packages.py
"$PYTHON" tests/pigeon_boot_crc_test.py
for name in pigeon_stub_test pigeon_recovery_test ldr_test ota_test pigeon_ota_layout_test pigeon_ldr_capacity_test; do
    "$CC" -O2 -w "tests/$name.c" -o "$PIGEON_TEST_OUT/$name"
done
"$PIGEON_TEST_OUT/pigeon_stub_test"
"$PIGEON_TEST_OUT/ota_test" build/pigeon.fwsc
"$PIGEON_TEST_OUT/pigeon_ota_layout_test" build/pigeon.fwsc
"$PIGEON_TEST_OUT/pigeon_ldr_capacity_test" build/pigeon.fwsc
"$PIGEON_TEST_OUT/ldr_test" "$PIGEON_TEST_OUT/stubless-baseline.fwsc" build/pigeon.fwsc
"$PIGEON_TEST_OUT/pigeon_recovery_test" "$PIGEON_TEST_OUT/stubless-baseline.fwsc" build/pigeon.fwsc "$PIGEON_TEST_OUT/changed-body.fwsc"
"$PYTHON" tests/install_test.py
node tests/pigeon_install_safety.mjs

# Both physical-chip IDs and the real persistence/startup paths, on host models.
for name in fm1_flash_safety_test fm1_power_safety_test pigeon_chip_persistence_test ota_identity_test ldr_record_test; do
    "$CC" -O1 -w -Ibuild/gen -Ifirmware/src "tests/$name.c" -lm -o "$PIGEON_TEST_OUT/$name"
    "$PIGEON_TEST_OUT/$name"
done
"$PYTHON" tests/install_handshake_test.py
node tests/install_handshake_test.mjs
node tests/install_mbootloader_test.mjs build/pigeon.fwsc
"$PYTHON" tests/install_site_status_test.py

# Sanitizer coverage for the new portable flash/startup and persistence models.
SAN='-O1 -g -fsanitize=address,undefined -fno-sanitize=signed-integer-overflow,shift,bounds,object-size,pointer-overflow -fno-sanitize-recover=undefined'
for name in fm1_flash_safety_test fm1_power_safety_test pigeon_chip_persistence_test ota_identity_test ldr_record_test; do
    "$CC" $SAN -w -Ibuild/gen -Ifirmware/src "tests/$name.c" -lm -o "$PIGEON_TEST_OUT/$name-san"
    ASAN_OPTIONS=detect_leaks=0 "$PIGEON_TEST_OUT/$name-san"
done
"$PYTHON" tests/target_budget_test.py
