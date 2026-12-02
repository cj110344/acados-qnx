#!/bin/sh
# Cross-build acados (with BLASFEO, HPIPM, OSQP, DAQP) for QNX SDP 8.0,
# then the real-time MPC demo and the tests.
#
#   source ~/qnx800/qnxsdp-env.sh
#   ./build.sh aarch64            # or x86_64
#
# Options (environment variables):
#   BLASFEO_TARGET  BLASFEO kernel set. Defaults: x86_64 -> X64_INTEL_HASWELL,
#                   aarch64 -> ARMV8A_ARM_CORTEX_A57. GENERIC = plain C.
#   HPIPM_TARGET    AVX (x86_64) or GENERIC (default for aarch64).
#   ACADOS_REF      acados git tag (default v0.6.1).
#   OUT             output directory (default ./out/<arch>[-<blasfeo target>]).
set -eu

ARCH=${1:-aarch64}
case "$ARCH" in
x86_64)
    : "${BLASFEO_TARGET:=X64_INTEL_HASWELL}"
    : "${HPIPM_TARGET:=AVX}"
    ;;
aarch64)
    : "${BLASFEO_TARGET:=ARMV8A_ARM_CORTEX_A57}"
    : "${HPIPM_TARGET:=GENERIC}"
    ;;
*)
    echo "usage: $0 x86_64|aarch64" >&2
    exit 2
    ;;
esac
: "${ACADOS_REF:=v0.6.1}"

if [ -z "${QNX_HOST:-}" ] || [ -z "${QNX_TARGET:-}" ]; then
    echo "QNX_HOST/QNX_TARGET not set: source qnxsdp-env.sh first" >&2
    exit 1
fi

TOP=$(cd "$(dirname "$0")" && pwd)
SRC=$TOP/third_party/acados
: "${OUT:=$TOP/out/$ARCH-$BLASFEO_TARGET}"
TOOLCHAIN=$TOP/cmake/qnx800-$ARCH.cmake
JOBS=$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 4)

# 1. fetch acados (and its submodules) at the pinned release
if [ ! -d "$SRC/.git" ]; then
    git clone --depth 1 --branch "$ACADOS_REF" --recurse-submodules --shallow-submodules \
        https://github.com/acados/acados.git "$SRC"
fi

# 2. apply the QNX patches (idempotent)
for p in "$TOP"/patches/*.patch; do
    case "$(basename "$p")" in
    *blasfeo*) dir=$SRC/external/blasfeo ;;
    *hpipm*) dir=$SRC/external/hpipm ;;
    *) dir=$SRC ;;
    esac
    # test "already applied" first: a patch that only adds lines after unchanged
    # context (0001) still passes a forward --check once applied
    if git -C "$dir" apply --reverse --check "$p" 2>/dev/null; then
        echo "already applied: $(basename "$p")"
    elif git -C "$dir" apply --check "$p" 2>/dev/null; then
        git -C "$dir" apply "$p"
        echo "applied $(basename "$p")"
    else
        echo "patch does not apply: $p" >&2
        exit 1
    fi
done

# 3. acados (static libraries, so target binaries are self-contained)
cmake -S "$SRC" -B "$OUT/build-acados" \
    -DCMAKE_TOOLCHAIN_FILE="$TOOLCHAIN" \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX="$OUT/acados" \
    -DBUILD_SHARED_LIBS=OFF \
    -DBLASFEO_TARGET="$BLASFEO_TARGET" \
    -DHPIPM_TARGET="$HPIPM_TARGET" \
    -DACADOS_WITH_OSQP=ON \
    -DACADOS_WITH_DAQP=ON \
    -DACADOS_WITH_QPOASES=ON \
    -DACADOS_EXAMPLES=OFF \
    -DACADOS_UNIT_TESTS=OFF \
    -DBLASFEO_EXAMPLES=OFF
cmake --build "$OUT/build-acados" -j "$JOBS"
cmake --install "$OUT/build-acados"

# 4. demo + tests
cmake -S "$TOP/demo" -B "$OUT/build-demo" \
    -DCMAKE_TOOLCHAIN_FILE="$TOOLCHAIN" \
    -DCMAKE_BUILD_TYPE=Release \
    -DACADOS_INSTALL_DIR="$OUT/acados" \
    -DCMAKE_INSTALL_PREFIX="$OUT/target"
cmake --build "$OUT/build-demo" -j "$JOBS"
cmake --install "$OUT/build-demo"

cmake -S "$TOP/test" -B "$OUT/build-test" \
    -DCMAKE_TOOLCHAIN_FILE="$TOOLCHAIN" \
    -DCMAKE_BUILD_TYPE=Release \
    -DACADOS_INSTALL_DIR="$OUT/acados" \
    -DCMAKE_INSTALL_PREFIX="$OUT/target"
cmake --build "$OUT/build-test" -j "$JOBS"
cmake --install "$OUT/build-test"
cp "$TOP/test/run-on-target.sh" "$OUT/target/bin/"

echo
echo "target files in $OUT/target/bin:"
ls -l "$OUT/target/bin"
