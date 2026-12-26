# Validation record for Strata 0.2.0

This is an alpha. A successful C++ build and a working QML view do not establish that the live compositor is safe. Keep autoload disabled while evaluating it.

## Completed on 26 December 2026

| Check | Result |
| --- | --- |
| Release build in an isolated Arch userspace | Passed, x86_64 KWin 6.8.4-3, Qt 6.12.1, Frameworks 6.33, GCC 16.2.1, CMake 4.5.2 |
| Portable tests on Debian 13 and Arch | Passed fixed cases and 100,000 deterministic randomized operations and 80,000 peek viewport passes, seed 42 |
| AddressSanitizer and UndefinedBehaviorSanitizer on the portable engine | Passed with leak detection disabled. LeakSanitizer could not run in this environment |
| Native KWin module | Plugin factory loaded using QPluginLoader. Verified KWin 6.8.4 interface ID and disabled-by-default metadata. The factory was not asked to create a controller outside KWin |
| Panel and settings | Loaded binary modules, compiled Plasmoid QML, rendered the panel strip and chooser against sample state using offscreen Qt and software rendering |
| KDE control module | Factory loaded. Settings interactions need live testing |
| Offline recovery | Checked a temporary kwinrc with two plugin preferences. Only strataEnabled changed |
| CLI | Help printed. Doctor correctly reported a missing session bus |
| Package | Staged from CMake installation with stripped binaries. Local unsigned archive assembled with bsdtar and tested by pacman install, file integrity check and removal in an isolated root. Dependency resolution was skipped for the empty test database. The source PKGBUILD was syntax checked separately |

The source archive includes a PNG rendered by the preview fixture. The preview deliberately injects a five-window state. The installed panel uses D-Bus.

## Scope of the automated tests

tests/layout.cpp checks positive dimensions, no overlaps between planned rectangles, bounds including negative monitor coordinates, unique window membership, visible focus, column joining and detaching, tree pruning, promotion, smart margins, swaps and mode changes. Version 0.2 also checks all nine layouts, spatial navigation, width presets, column swaps, rotation, temporary projected membership, tiny work areas and partially visible columns. It varies sizes and gaps. In one x86_64 release run, p95 for a stable Dwindle layout including window-list reconciliation was 2.85 microseconds for 20 windows, 15.29 microseconds for 100 and 194.67 microseconds for 500. These figures are sensitive to system load. They omit event handling, D-Bus, effects, client rendering and real display latency. No comparison with HyprKwin was measured.

## Unverified

The build environment denied AF_UNIX sockets (confirmed by a direct socket test). The Arch build environment also lacked Python 3 for the nested integration helper. A private session bus and a Wayland display could not start. The nested test is supplied for a host with local sockets. Desktop behaviour, including shortcuts, session startup, unloading, multi-monitor hotplug, native quick tiling, drag/resize, partial-column clipping/input, restoration, physical input, XWayland, Darkly and actual client geometry needs testing. There is no claim of crash-free use or frame-rate improvement.

## Reproducing the checks

From the source root, the independent C++20 engine requires CMake, a compiler and Ninja.

```bash
cmake -S . -B build-core -G Ninja -DSTRATA_CORE_ONLY=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build-core
ctest --test-dir build-core -V
```

For the native build, install dependencies listed in packaging/PKGBUILD, including base-devel on Arch.

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr
cmake --build build --parallel 3
ctest --test-dir build -V
```

After installing the exact same build, run the smoke test from the project root. Its first checks require the three shared objects beside the smoke executable. The QML import must also be installed.

```bash
QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software build/strata-smoke /tmp/strata-preview.png
bash /usr/libexec/strata/nested.sh
```

The nested test, when run on a suitable host, launches four Qt Wayland windows in a temporary environment, checks reported frame bounds, counts, minimization and non-overlap in all nine default modes, cycles columns, recovers original sizes, and unloads the module. It does not exercise real Plasma panels or keyboard hardware.

### First manual session

1. Save work and log into a disposable Plasma account. Confirm a matching compositor version, disable other auto-tilers and keep a console available.
2. Open four unmaximized windows. Include a native Wayland terminal and Dolphin. Note the geometry. Load Strata for this session only.
3. Use the panel and keyboard to enter Dwindle, then Scrolling. Test all four arrow directions and sequential navigation. Check drag-to-swap and resize-to-adjust in a disposable session. Move to a non-first column before trying join. Use up and down within that column. Restore Floating and confirm all scratch and minimized states.
4. Test user-minimized windows, fullscreen video, file dialogs, launcher popups, Alt+Tab, quick tiling and Overview. Check that an application that cannot fit stays reachable.
5. Use a second virtual desktop. Then try a second monitor with a different scale and negative coordinates. Unplug it while scrolling. Verify focus and all window positions before continuing.
6. Test the emergency shortcut, CLI recovery and disabling. Check that KWin continues running. Leave startup disabled if any recovery fails.

Capture `stratactl doctor`, `stratactl status` and the relevant KWin journal lines for a bug report. Remove personal details first. When reporting a layout issue include the expected and observed mode, monitor arrangement, window types and exact actions.
