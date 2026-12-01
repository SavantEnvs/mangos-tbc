#!/usr/bin/env bash
# mayhem/build.sh — build mangos-tbc (shared/framework/realmd/vmaplib/libmpq via upstream CMake) instrumented, the fuzz harnesses, and the known-answer selftest.
set -euo pipefail

[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH

: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${RUST_DEBUG_FLAGS:=-C debuginfo=2 -C force-frame-pointers=yes -C llvm-args=-gdwarf-3}"
: "${GO_DEBUG_FLAGS:=-gcflags=all=-N -l}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${COVERAGE_FLAGS=}"
export SANITIZER_FLAGS DEBUG_FLAGS RUST_DEBUG_FLAGS GO_DEBUG_FLAGS CC CXX LIB_FUZZING_ENGINE MAYHEM_JOBS COVERAGE_FLAGS

cd "$SRC"
M="$SRC/mayhem"
# realmd reads the wire into #pragma pack(1) structs and EndianConverts their uint16/uint32 fields in place
# (AuthSocket.cpp:388, :725) — a misaligned reference UBSan reports on EVERY logon challenge. On x86 this is
# benign, so only the alignment check is relaxed; ASan and the rest of UBSan stay on and halting.
UB_RELAX="-fno-sanitize=alignment"
FUZZ_FLAGS="$SANITIZER_FLAGS $UB_RELAX $DEBUG_FLAGS -fsanitize=fuzzer-no-link"
COMMON_OPTS=(-G Ninja -DFETCHCONTENT_FULLY_DISCONNECTED=ON -DFETCHCONTENT_SOURCE_DIR_ZLIB=/opt/toolchains/deps/zlib-1.3.2/src -DPCH=OFF -DBUILD_GAME_SERVER=OFF -DBUILD_LOGIN_SERVER=ON -DBUILD_EXTRACTORS=ON
             -DBUILD_SCRIPTDEV=OFF -DSQLITE=ON)

# 1) Upstream CMake build, instrumented (realmd, vmaplib, libmpq and their deps shared/framework/g3dlite).
cmake -S "$SRC" -B "$M/build" "${COMMON_OPTS[@]}" -DCMAKE_BUILD_TYPE=Debug \
      -DCMAKE_C_FLAGS="$FUZZ_FLAGS" -DCMAKE_CXX_FLAGS="$FUZZ_FLAGS"
cmake --build "$M/build" -j"$MAYHEM_JOBS" --target realmd vmaplib mpqlib

B="$M/build"
INC=(-I"$SRC/src/shared" -I"$B/src/shared" -I"$SRC/src/game" -I"$SRC/src/framework" -I"$SRC/src/realmd"
     -I"$SRC/dep/include/utf8cpp" -I"$SRC/dep/src/utf8cpp" -I"$SRC/dep/g3dlite" -I"$SRC/src" -I"$SRC/src/game/vmap"
     -I"$SRC/dep/libmpq" -I"$SRC/dep/libmpq/libmpq" -I"$SRC/dep/recastnavigation/Detour/Include" -I"$M/harnesses")
DEFS=(-DDO_SQLITE -DMANGOS_DEBUG -D_DEBUG -DBOOST_BIND_NO_PLACEHOLDERS=1)
SYSLIBS=(-lboost_program_options -lboost_thread -lboost_regex -lboost_serialization -lboost_filesystem
         -lboost_atomic -licui18n -licuuc -licudata -lssl -lcrypto -lsqlite3 -lz -lbz2 -ldl -pthread)
SHARED_LIBS=("$B/src/shared/libshared.a" "$B/src/framework/libframework.a" "$B/src/shared/libshared.a")
VMAP_LIBS=("$B/contrib/mmap/libvmaplib.a" "${SHARED_LIBS[@]}" "$B/dep/g3dlite/libg3dlite.a")
[ -f "$B/dep/recastnavigation/Detour/libDetour.a" ] && VMAP_LIBS+=("$B/dep/recastnavigation/Detour/libDetour.a")
AUTH_OBJS=("$B/src/realmd/CMakeFiles/realmd.dir/AuthSocket.cpp.o" "$B/src/realmd/CMakeFiles/realmd.dir/RealmList.cpp.o")

OBJ="$B/fuzz-objs"; mkdir -p "$OBJ"
$CXX $SANITIZER_FLAGS $DEBUG_FLAGS -c "$M/lsan_off.cc" -o "$OBJ/lsan_off.o"
$CC  $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o "$OBJ/standalone_main.o"

# link_target <name> <source> <libs...>: libFuzzer binary + run-once -standalone reproducer.
link_target() {
  local name="$1" src="$2"; shift 2
  local compiler="$CXX" std="-std=c++20"
  case "$src" in *.c) compiler="$CC"; std="-std=gnu11" ;; esac
  $compiler $std $FUZZ_FLAGS "${DEFS[@]}" "${INC[@]}" -c "$src" -o "$OBJ/$name.o"
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS $LIB_FUZZING_ENGINE "$OBJ/$name.o" "$OBJ/lsan_off.o" "$@" "${SYSLIBS[@]}" -o "$M/$name"
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS "$OBJ/standalone_main.o" "$OBJ/$name.o" "$OBJ/lsan_off.o" "$@" "${SYSLIBS[@]}" -o "$M/$name-standalone"
}

link_target fuzz_auth_socket     "$M/harnesses/fuzz_auth_socket.cpp"     "${AUTH_OBJS[@]}" "${SHARED_LIBS[@]}"
link_target fuzz_dbc_loader      "$M/harnesses/fuzz_dbc_loader.cpp"      "${SHARED_LIBS[@]}"
link_target fuzz_config          "$M/harnesses/fuzz_config.cpp"          "${SHARED_LIBS[@]}"
link_target fuzz_vmap_worldmodel "$M/harnesses/fuzz_vmap_worldmodel.cpp" "${VMAP_LIBS[@]}"
link_target fuzz_vmap_maptree    "$M/harnesses/fuzz_vmap_maptree.cpp"    "${VMAP_LIBS[@]}"
link_target fuzz_util_strings    "$M/harnesses/fuzz_util_strings.cpp"    "${SHARED_LIBS[@]}"
link_target fuzz_mpq_archive     "$M/harnesses/fuzz_mpq_archive.c"       "$B/dep/libmpq/libmpqlib.a"

# 2) Known-answer selftest of the shared library, built with the project's NORMAL flags.
cmake -S "$SRC" -B "$M/build-test" "${COMMON_OPTS[@]}" -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_C_FLAGS="$COVERAGE_FLAGS" -DCMAKE_CXX_FLAGS="$COVERAGE_FLAGS"
cmake --build "$M/build-test" -j"$MAYHEM_JOBS" --target shared framework
T="$M/build-test"
$CXX -std=c++20 -O1 $COVERAGE_FLAGS -DDO_SQLITE -I"$SRC/src/shared" -I"$T/src/shared" -I"$SRC/src/framework" \
     -I"$SRC/dep/include/utf8cpp" -I"$SRC/dep/src/utf8cpp" "$M/tests/selftest.cpp" \
     "$T/src/shared/libshared.a" "$T/src/framework/libframework.a" "$T/src/shared/libshared.a" "${SYSLIBS[@]}" \
     -o "$M/mangos_selftest"
echo "build.sh: done"
