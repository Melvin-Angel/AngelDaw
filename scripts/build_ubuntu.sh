#!/usr/bin/env bash
set -euo pipefail

# Turnkey Ubuntu / Debian Release Build + CTest script for AngelDaw
echo "[1/4] Installing build & JUCE Linux audio/X11 dependencies..."
sudo apt-get update
sudo apt-get install -y \
    build-essential cmake ninja-build pkg-config git \
    libasound2-dev libjack-jackd2-dev \
    libx11-dev libxext-dev libxrandr-dev libxinerama-dev libxcursor-dev \
    libfreetype6-dev libfontconfig1-dev libgl1-mesa-dev

echo "[2/4] Configuring CMake (Ninja + Release)..."
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release

echo "[3/4] Building AngelDaw and all 14 test suites..."
cmake --build build --config Release --parallel

echo "[4/4] Running CTest suite..."
ctest --test-dir build -C Release --output-on-failure

echo ""
echo "Build complete! Launch with PipeWire/JACK low-latency:"
echo "  pw-jack ./build/AngelDaw_artefacts/Release/AngelDaw"
