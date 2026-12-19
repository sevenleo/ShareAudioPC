# Build And Portable Windows Package

This document describes the verified Windows build path. The repository presets use the bundled MinGW 13.1.0 and Qt 6.6.3 paths under `qt6`, enable CLI, GUI, tests, and libopus, and keep FetchContent updates disconnected.

## Workspace Location

In a shared ShareAudio checkout, open the `ShareAudioPC/` repository root before running these commands. The repository can also be built independently. After relocating an existing checkout, regenerate the CMake build directories because they contain absolute paths. Keep the local Qt/MinGW installation, third-party sources, portable releases, and runtime configuration.

## Final package destination

Set `CUSTOM_RELEASE_FOLDER` in the project-root `.env` to the final package directory, for example `CUSTOM_RELEASE_FOLDER=D:\Releases\Desktop`. Relative paths are resolved from the project root. Empty or missing values use `release` for the release preset and `release-debug` for the debug preset. The file is read on each `cmake --install`, including direct commands. The configured destination takes precedence over `--prefix`; unset it to use an explicit prefix. Intermediate build files remain under `build`.

## Prerequisites

- CMake `3.24` or newer available on `PATH`.
- The repository-local Qt/MinGW layout referenced by `CMakePresets.json`:
  - `qt6/Tools/mingw1310_64`;
  - `qt6/6.6.3/mingw_64`.
- Dependencies already available locally because the presets set `FETCHCONTENT_UPDATES_DISCONNECTED=ON`.
- Windows PowerShell, used by `build.bat` through `build.ps1` to manage the build and GUI lifecycle.

## Recommended One-Command Build

From the repository root:

```bat
build.bat
```

`build.bat` defaults to release and also accepts `release`, `debug`, and `--help`. It performs these steps in order and stops on the first failure:

1. Requests normal shutdown of an existing desktop GUI, including a tray instance.
2. Configures the selected Windows preset and compiles with up to four parallel jobs.
3. Runs CTest with isolated `APPDATA` under the preset's build directory.
4. Installs the portable package into the selected destination and runs the installed CLI help as a smoke check.
5. Relaunches the GUI only if it was running before the build.

Success returns exit code `0` and prints `[SUCCESS]` and `PACKAGE_DIR=<absolute path>`. Failure returns a nonzero exit code and identifies the failed step. If an older GUI does not respond to the shutdown event, use Exit from its tray menu, retry the build, and reopen the installed GUI after success if it was initially running.

## Manual PowerShell

```powershell
cmake --preset windows-release
cmake --build --preset windows-release
cmake -E make_directory build/windows-release/test-appdata
cmake -E env APPDATA="$((Resolve-Path build/windows-release).Path)\test-appdata" ctest --test-dir build/windows-release --output-on-failure
cmake --install build/windows-release --config Release
```

## Manual cmd.exe

```bat
cmake --preset windows-release
cmake --build --preset windows-release
cmake -E make_directory build\windows-release\test-appdata
cmake -E env "APPDATA=%CD%\build\windows-release\test-appdata" ctest --test-dir build/windows-release --output-on-failure
cmake --install build/windows-release --config Release
```

## Debug Build

The debug preset defaults to `release-debug` and otherwise enables the same major targets and Opus support:

```bat
build.bat debug
```

Manual equivalent:

```powershell
cmake --preset windows-debug
cmake --build --preset windows-debug
cmake -E make_directory build/windows-debug/test-appdata
cmake -E env APPDATA="$((Resolve-Path build/windows-debug).Path)\test-appdata" ctest --test-dir build/windows-debug --output-on-failure
cmake --install build/windows-debug --config Debug
```

## Produced Targets

| Target | Purpose |
| --- | --- |
| `shareaudio_core` | Shared Qt-free application, audio, protocol, network, storage, and session logic. |
| `shareaudio_cli` | Console transmitter/receiver and instance-control commands. |
| `shareaudio_gui` | Qt Widgets desktop application. |
| `shareaudio_tests` | Assert-style automated verification executable registered with CTest. |
| `shareaudio_udp_peer` | Test-only native transport peer used by Android cross-platform unit tests. |

## Portable `release` Contents

The install step is the authoritative packaging operation. It places `shareaudio_cli.exe`, `shareaudio_gui.exe`, and `shareaudio.cfg.example` in the selected destination, then runs `windeployqt` for the GUI. The directory also contains the required Qt DLLs, Qt plugins, and MinGW runtime DLLs. Copy the complete directory to another Windows computer; copying only the GUI executable is insufficient.

The install script excludes libopus development headers/libraries from the portable directory because Opus is linked into the application targets. The desktop Profiles tab can save `shareaudio.cfg` beside the executables, import a profile for the current session, or export a separate `.cfg` copy. The template remains available for manual setup and CLI-only configuration.

## Test Isolation And Single-Instance Failures

The Windows single-instance implementation stores PID/control state under the application data environment and uses named mutexes/events. Running CTest against the normal user `APPDATA` while ShareAudioPC is open can make the three single-instance expectations fail even when the compiled code is unchanged. The commands above isolate `APPDATA` to make the test state deterministic. They do not terminate a running GUI automatically.

## Running GUI During A Build

The build script requests normal shutdown before compilation so active audio sessions and endpoint mute state can run their cleanup path. Older GUI versions may require manual exit through the tray menu. After a successful build/install, it restarts the GUI only when an instance was running before the build. It never force-terminates it.
