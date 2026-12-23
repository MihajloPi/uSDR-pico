# Getting started

There are two ways to get the firmware: [download it](#download-the-firmware)
from GitHub, or [build it yourself](#build-the-firmware). After that,
[load it on the Pico](#load-the-firmware).

## Download the firmware

GitHub builds the firmware after every push to `main` and for every pull request
to it.

1. Open the **Actions** tab of the repository and select the latest successful
   run. You need to be signed in to GitHub to download from it.
2. Under **Artifacts**, download `uSDR-Pico-firmware`.
3. Unzip it. The file to load is `uSDR-Pico.uf2`.

You can also start a build by hand, with **Run workflow** on the same page.

## Build the firmware

### 1. Get a Linux environment

On Windows, use Ubuntu in WSL (Windows Subsystem for Linux). Enable
virtualization in the BIOS, then run this in PowerShell as administrator:

```powershell
wsl --install -d Ubuntu-24.04
```

Restart the computer and open Ubuntu from the Start menu. Your Windows files are
available under `/mnt/c`, so you can edit the source files in Windows. Building
is faster when the project is stored in the Linux file system, though. Run
`explorer.exe .` to open the current Linux folder in Windows Explorer.

### 2. Install the tools

```sh
sudo apt update
sudo apt install cmake build-essential git gcc-arm-none-eabi \
    libnewlib-arm-none-eabi libstdc++-arm-none-eabi-newlib
```

The last package is the C++ library. Older instructions for this project do not
mention it, because the firmware was written in C.

### 3. Install the Pico SDK

The firmware is built and tested with SDK version 2.3.1:

```sh
mkdir -p ~/pico && cd ~/pico
git clone --branch 2.3.1 https://github.com/raspberrypi/pico-sdk.git
git -C pico-sdk submodule update --init lib/tinyusb
echo 'export PICO_SDK_PATH=~/pico/pico-sdk' >> ~/.bashrc
source ~/.bashrc
```

> [!TIP]
> To skip this step, add
> `-DPICO_SDK_FETCH_FROM_GIT=1 -DPICO_SDK_FETCH_FROM_GIT_TAG=2.3.1` to the first
> `cmake` command below. The SDK is then downloaded into the build folder.

### 4. Build

```sh
cd ~/pico
git clone https://github.com/MihajloPi/uSDR-pico.git
cd uSDR-pico
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
```

The result is `build/uSDR-Pico.uf2`. The first build takes longer, because it
also downloads and builds Raspberry Pi's *picotool*.

After changing source files, only repeat the last command.

## Load the firmware

1. Hold the **BOOTSEL** button on the Pico while you connect it to USB. A drive
   named `RPI-RP2` appears.
2. Copy `uSDR-Pico.uf2` to that drive.

The Pico restarts by itself and its LED starts flashing: one second on, one
second off.

For later updates you don't need the button. Type `flash` in the
[command shell](user-manual.md#command-shell) to make the drive appear.

## Troubleshooting

| Problem | Solution |
|---|---|
| `SDK location was not specified` | Set `PICO_SDK_PATH`, or use `-DPICO_SDK_FETCH_FROM_GIT=1` |
| Missing C++ headers, or `cannot find -lstdc++` | Install `libstdc++-arm-none-eabi-newlib` |
| Warning that TinyUSB is missing, or no USB port on the Pico | Run the `submodule update` command of step 3 |
| Strange errors after changing `CMakeLists.txt` or the SDK | Delete the `build` folder and start again at step 4 |
| The LED flashes, but the display stays dark | Check the display wiring in [Hardware](hardware.md#display) |
