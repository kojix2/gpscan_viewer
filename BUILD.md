# Building GPScan Viewer

## Dependencies

### Ubuntu / Debian

```bash
sudo apt update
sudo apt install -y cmake g++ qt6-base-dev zlib1g-dev
```

The same build commands work on ARM64 Ubuntu. The release workflow builds and
packages that variant on Ubuntu 24.04 ARM64. Pick the `_arm64.deb` or
`.aarch64.rpm` asset for an ARM64 system.

### Fedora

```bash
sudo dnf install -y cmake gcc-c++ qt6-qtbase-devel zlib-devel
```

### openSUSE

```bash
sudo zypper install -y cmake gcc-c++ qt6-base-devel zlib-devel
```

### macOS

First, get [GrandPerspective](https://grandperspectiv.sourceforge.net/). That's enough.
If you're still curious about this viewer, install build dependencies via Homebrew:

```bash
brew install cmake qt@6 zlib
```

### Windows (build from source)

Install Visual Studio 2022 with **Desktop development with C++**, CMake,
Qt 6 for MSVC 2022 64-bit, and vcpkg. In PowerShell, set `$qt` and `$vcpkg`
to your installation directories.

```powershell
$qt = 'C:/Qt/6.8.3/msvc2022_64'
$vcpkg = 'C:/vcpkg'
& "$vcpkg/vcpkg.exe" install zlib:x64-windows-static-md
cmake -S . -B build -G 'Visual Studio 17 2022' -A x64 `
  "-DCMAKE_PREFIX_PATH=$qt" `
  "-DCMAKE_TOOLCHAIN_FILE=$vcpkg/scripts/buildsystems/vcpkg.cmake" `
  -DVCPKG_TARGET_TRIPLET=x64-windows-static-md
cmake --build build --config Release
$env:Path = "$qt/bin;$env:Path"
ctest --test-dir build -C Release --output-on-failure
cmake --install build --prefix "$PWD/build/install" --config Release
.\build\install\bin\gpscan_viewer.exe
```

On Windows 11 ARM64, install the native MSVC ARM64 Qt kit
(`C:/Qt/6.8.3/msvc2022_arm64`) and the Visual Studio C++ ARM64 build tools.
In the example above, use that Qt directory and replace `-A x64` with
`-A ARM64` and `x64-windows-static-md` with `arm64-windows-static-md`.
For Visual Studio 2026, use the `Visual Studio 18 2026` generator with CMake
4.2 or newer.

The ARM64 ZIP and installer have `-arm64` in their names. Windows downloads
without the suffix are the existing x64 builds.

## Build

```bash
cmake -S . -B build
cmake --build build
```

## Run

```bash
./build/gpscan_viewer
```

On macOS, use `open build/gpscan_viewer.app`.

## Test

```bash
cmake -S . -B build
cmake --build build
ctest --test-dir build
```

## Package (DEB/RPM)

```bash
cmake -S . -B build
cmake --build build
cpack --config build/CPackConfig.cmake -B build
```

Packages are created under `build/` (e.g., `build/*.deb`, `build/*.rpm`).
Building the DEB needs `dpkg-shlibdeps` (from `dpkg-dev` on Debian/Ubuntu).
The RPM needs `rpmbuild`.

Update metadata in the source `CMakeLists.txt`.

- `CPACK_PACKAGE_CONTACT`
- `CPACK_DEBIAN_PACKAGE_MAINTAINER`

## Flatpak

Pushing a `v*` tag triggers the Release workflow. It publishes the x86_64
and aarch64 Flatpak bundles in the same GitHub Release as the DEB, RPM, and
Windows packages, after all builds pass. Regular CI does not build Flatpaks.

Download the bundle for your architecture from GitHub Releases and install it
with Flatpak:

```bash
flatpak install --user ./gpscan_viewer-linux-x86_64.flatpak
flatpak run io.github.kojix2.gpscan_viewer
```

The bundle uses Flathub for its KDE runtime. The viewer can open saved scans
through its file picker without broad filesystem access. Open, Reveal and
Delete on entries inside a scan are disabled in the Flatpak; Copy Path still
works.

To build the bundle on Linux, install `flatpak` and `flatpak-builder`, then run
from the repository root:

```bash
flatpak remote-add --user --if-not-exists flathub https://dl.flathub.org/repo/flathub.flatpakrepo
mkdir -p build
flatpak-builder --user --install-deps-from=flathub --force-clean \
  --disable-rofiles-fuse --state-dir=build/flatpak-state --repo=build/flatpak-repo \
  build/flatpak-dir io.github.kojix2.gpscan_viewer.json
flatpak build-bundle --runtime-repo=https://dl.flathub.org/repo/flathub.flatpakrepo \
  build/flatpak-repo "build/gpscan_viewer-linux-$(flatpak --default-arch).flatpak" \
  io.github.kojix2.gpscan_viewer
```
