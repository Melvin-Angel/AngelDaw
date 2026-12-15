# Building & Running AngelDaw on Ubuntu Linux (22.04 / 24.04)

AngelDaw is built with C++20, JUCE, and CMake, supporting both **PipeWire (`pw-jack`) / JACK** and **ALSA** audio backends on Ubuntu Linux.

## 1. Install Dependencies

```bash
sudo apt-get update
sudo apt-get install -y \
    build-essential cmake ninja-build pkg-config git \
    libasound2-dev libjack-jackd2-dev \
    libx11-dev libxext-dev libxrandr-dev libxinerama-dev libxcursor-dev \
    libfreetype6-dev libfontconfig1-dev libgl1-mesa-dev
```

## 2. Build & Test (or run `./scripts/build_ubuntu.sh`)

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

## 3. Low-Latency Audio Setup (PipeWire / JACK)

- Launch AngelDaw through PipeWire's JACK bridge for low-latency audio & MIDI:
  ```bash
  pw-jack ./build/AngelDaw_artefacts/Release/AngelDaw
  ```
- For real-time thread priority, add your user to the `audio` group and configure `/etc/security/limits.d/99-audio.conf`:
  ```text
  @audio   -  rtprio     95
  @audio   -  memlock    unlimited
  ```
  ```bash
  sudo usermod -aG audio "$USER"
  ```

## 4. VST3 & CLAP Plugin Paths on Linux

AngelDaw scans the standard Linux plugin directories automatically:
- **VST3:** `~/.vst3`, `/usr/lib/vst3`, `/usr/local/lib/vst3`
- **CLAP:** `~/.clap`, `/usr/lib/clap`, `/usr/local/lib/clap`
