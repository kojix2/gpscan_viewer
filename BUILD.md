# Building GPScan Viewer

## Dependencies

### Ubuntu / Debian

```bash
sudo apt update
sudo apt install -y cmake g++ qt6-base-dev zlib1g-dev
```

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
