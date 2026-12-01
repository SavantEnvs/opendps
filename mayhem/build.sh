#!/usr/bin/env bash
#
# mayhem/build.sh — build the opendps fuzz harnesses and the functional tests.
#
# The firmware itself targets an STM32 (arm-none-eabi + libopencm3); the fuzzed code is the
# portable, host-buildable part that parses untrusted data: the uframe/protocol wire format, the
# "past" flash parameter store, and (on the upstream emulator shims in emu/) the full serial command
# handler. Everything compiles on the host straight from the upstream sources, out of tree in
# $SRC/mayhem/out (gitignored there), so re-runs are idempotent and need no network.
set -euo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH

: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${COVERAGE_FLAGS=}"
: "${STANDALONE_FUZZ_MAIN:?the base image provides STANDALONE_FUZZ_MAIN}"
export SANITIZER_FLAGS DEBUG_FLAGS CC CXX LIB_FUZZING_ENGINE MAYHEM_JOBS COVERAGE_FLAGS

cd "$SRC"
O="$SRC/mayhem/out"
mkdir -p "$O/obj" "$O/obj-sa" "$O/tests"

FLAGS="$SANITIZER_FLAGS $DEBUG_FLAGS -O1"
D=opendps
UFRAME_SRCS="$D/uframe.c $D/protocol.c $D/crc16.c"

# Harness-independent pieces, sanitized + DWARF 3.
$CXX $SANITIZER_FLAGS $DEBUG_FLAGS -c mayhem/lsan_off.cc -o "$O/obj/lsan_off.o"
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o "$O/obj/standalone_main.o"

link_both() {  # <name> <objects/sources...> ; extra flags in $EXTRA
  local name="$1"; shift
  $CC $FLAGS $EXTRA $LIB_FUZZING_ENGINE "$@" "$O/obj/lsan_off.o" -lm -o "$SRC/mayhem/out/$name"
  $CC $FLAGS $EXTRA "$@" "$O/obj/standalone_main.o" "$O/obj/lsan_off.o" -lm -o "$SRC/mayhem/out/$name-standalone"
}

# 1) uframe + protocol (firmware build flags: no DPS_EMULATOR, dbg_printf compiled out)
EXTRA="-I$D"
link_both fuzz_uframe_protocol mayhem/harnesses/fuzz_uframe_protocol.c $UFRAME_SRCS

# 2) past flash store (emulator configuration, flash backed by mayhem/harnesses/flash_shim.c)
EXTRA="-Imayhem/harnesses -Iemu -I$D -DDPS_EMULATOR"
link_both fuzz_past mayhem/harnesses/fuzz_past.c mayhem/harnesses/flash_shim.c $D/past.c

# 3) Full serial command interface on the upstream emulator configuration (emu/Makefile's source set
#    and defines, 64-bit, without dpsemul.c's UDP threads; opendps.c's main() is renamed by
#    mayhem/harnesses/serial/opendps_unit.c). Objects are compiled once into $O/obj-serial.
EMU_DEFS="-DCONFIG_DPS_MAX_CURRENT=5000 -DDPS5005 -DDPS_EMULATOR -DCONFIG_CC_ENABLE -DCOLOR_INPUT=WHITE -DCOLOR_VOLTAGE=WHITE -DCOLOR_AMPERAGE=WHITE"
EMU_INC="-include $SRC/mayhem/harnesses/serial/emu_compat.h -Iemu -I$D"
SERIAL_SRCS="mayhem/harnesses/serial/opendps_unit.c mayhem/harnesses/serial/protocol_handler_unit.c
  mayhem/harnesses/serial/emu_stubs.c mayhem/harnesses/serial/flash_lowmem.c emu/tft.c emu/hw.c emu/dac.c emu/misc.c
  $D/event.c $D/ringbuf.c $D/pwrctl.c $D/uui.c $D/uui_number.c $D/bootcom.c $D/crc16.c
  $D/uframe.c $D/protocol.c $D/func_cv.c $D/func_cc.c $D/settings_calibration.c
  $D/font-full_small.c $D/font-meter_small.c $D/font-meter_medium.c $D/font-meter_large.c
  $D/gfx-cc.c $D/gfx-crosshair.c $D/gfx-cv.c $D/gfx-cl.c $D/gfx-padlock.c $D/gfx-thermometer.c
  $D/gfx-wifi.c $D/gfx-power.c $D/gfx-ethernet.c"
# UBSan 'alignment' is relaxed for this target only: the command handlers pass pointers into the
# received frame (any byte offset) to past_write_unit(), which loads them as uint32_t. The firmware
# runs on a Cortex-M3, where unaligned word loads are architecturally fine, so the report fires on
# every set_calibration/set_parameters frame without being a defect; ASan and all other UBSan checks
# stay on and halting.
SERIAL_FLAGS="-fno-sanitize=alignment"
mkdir -p "$O/obj-serial"
SERIAL_OBJS=""
for s in $SERIAL_SRCS; do
  o="$O/obj-serial/$(echo "$s" | tr / _).o"
  $CC $FLAGS $SERIAL_FLAGS -fsanitize=fuzzer-no-link -w $EMU_DEFS $EMU_INC -c "$s" -o "$o"
  SERIAL_OBJS="$SERIAL_OBJS $o"
done
# past.c in its firmware configuration (see mayhem/harnesses/serial/flash_lowmem.c)
o="$O/obj-serial/past_firmware.o"
$CC $FLAGS $SERIAL_FLAGS -fsanitize=fuzzer-no-link -w -Iemu -I$D -c $D/past.c -o "$o"
SERIAL_OBJS="$SERIAL_OBJS $o"
EXTRA="$SERIAL_FLAGS"
link_both fuzz_serial mayhem/harnesses/fuzz_serial.c $SERIAL_OBJS -lpthread

# 4) Optional text command line (CONFIG_COMMANDLINE firmware builds): command_handler.c + cli.c
#    with the real pwrctl.c on the emulator's hw/dac/usart shims. Separate binary: command_handler.c
#    and protocol_handler.c both define serial_handle_rx_char().
EXTRA="-include $SRC/mayhem/harnesses/serial/emu_compat.h -Imayhem/harnesses -Iemu -I$D $EMU_DEFS -DCONFIG_COMMANDLINE -w"
#    File-input AFL target with its own main() (see mayhem/harnesses/fuzz_cli.c for why not libFuzzer);
#    it is its own reproducer outside afl-fuzz, so there is no -standalone.
AFL_LLVM_INSTRUMENT=classic \
"${AFL_CC_BIN:-afl-clang-fast}" $FLAGS $EXTRA mayhem/harnesses/fuzz_cli.c $D/command_handler.c $D/cli.c $D/pwrctl.c \
  emu/hw.c emu/dac.c emu/misc.c mayhem/harnesses/serial/emu_stubs.c $D/past.c mayhem/harnesses/flash_shim.c \
  "$O/obj/lsan_off.o" -lm -o "$O/fuzz_cli"
rm -f "$O/fuzz_cli-standalone"

# 5) Bootloader upgrade protocol (dpsboot/dpsboot.c, its real main loop). File-input AFL target, as
#    the loop never returns (see mayhem/harnesses/fuzz_dpsboot.c); it is its own reproducer outside
#    afl-fuzz, so there is no -standalone. Linker-script symbols are placed with --defsym at the
#    addresses the harness maps (stm32f100_boot.ld sizes: app 0xE400, past 0x800); non-PIE, so they stay
#    absolute. UBSan 'function'
#    is off for this binary only: it checks the type signature in front of an indirect call target,
#    and start_app()'s call into the uploaded image's reset vector has none by construction. UBSan
#    'shift-base' is off for this binary only: cmd_upgrade_data assembles each flash word as
#    payload[i+4] << 24 on an int, which is UB for every firmware byte >= 0x80 (well defined on the
#    Cortex-M3 target) and would halt nearly every upgrade before a single word is written.
BOOT_SYMS="-Wl,--defsym=_app_start=0x10100000 -Wl,--defsym=_app_end=0x1010e400
  -Wl,--defsym=_past_start=0x1010e400 -Wl,--defsym=_past_end=0x1010ec00
  -Wl,--defsym=_bootcom_start=0x1010f000 -Wl,--defsym=_bootcom_end=0x1010f010"
AFL_CC="${AFL_CC_BIN:-afl-clang-fast}"
AFL_LLVM_INSTRUMENT=classic \
"$AFL_CC" $FLAGS -fno-sanitize=function,shift-base -w -DCONFIG_PAST_NO_GC -DCONFIG_BAUDRATE=115200 \
  -Imayhem/harnesses/dpsboot -Idpsboot -Iemu -I$D \
  mayhem/harnesses/fuzz_dpsboot.c $D/protocol.c $D/uframe.c $D/crc16.c $D/bootcom.c $D/past.c \
  $D/ringbuf.c "$O/obj/lsan_off.o" -fno-pie -no-pie $BOOT_SYMS -o "$O/fuzz_dpsboot"

# 6) Functional tests, project's normal flags (no sanitizers).
#    Upstream's past unit test casts block addresses to uint32_t, so it is linked non-PIE (static data
#    below 4 GiB), as on the 32-bit hosts it was written for.
$CC -O1 -w $COVERAGE_FLAGS -fno-pie -no-pie -I$D/tests -I$D $D/tests/past_test.c $D/past.c -o "$O/tests/past_test"
$CC -O1 -Wall $COVERAGE_FLAGS -I$D mayhem/tests/uframe_kat.c $UFRAME_SRCS -o "$O/tests/uframe_kat"

ls -l "$O"/fuzz_* "$O"/tests/
