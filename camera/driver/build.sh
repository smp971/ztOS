#!/bin/bash
# For Crown V4L2, point KERNEL_OUTPUT at the ABI-matched media build output.
# Without VIDEO_DEV the module builds only the existing raw diagnostic path.
set -euo pipefail
BASE=${BASE:-/home/itelasoft/ztos-kernel-waydroid}
KERNEL_TREE=${KERNEL_TREE:-$BASE/linux}
KERNEL_OUTPUT=${KERNEL_OUTPUT:-$KERNEL_TREE/out}
export PATH="$BASE/toolchain/arm-gnu-toolchain-14.2.rel1-x86_64-aarch64-none-linux-gnu/bin:$PATH"
export ARCH=arm64 CROSS_COMPILE=${CROSS_COMPILE:-aarch64-none-linux-gnu-} LC_ALL=C
test -s "$KERNEL_OUTPUT/Module.symvers"
make -C "$KERNEL_TREE" O="$KERNEL_OUTPUT" M="$(cd "$(dirname "$0")" && pwd)" modules
