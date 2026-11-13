#!/bin/sh
# Compile the kernels with the SDK's pinned Blackfin compiler and count each loop's instructions per sample.
# BFIN = path to bfin-elf-g++ (on Linux: wine64 .../open-xy-toolchain-windows-x86_64/bin/bfin-elf-g++.exe).
set -e
cd "$(dirname "$0")"
${BFIN:-bfin-elf-g++} -mcpu=bf707 -O2 -S kernels.cpp -o kernels_bf707.s
python3 count_loops.py kernels_bf707.s
