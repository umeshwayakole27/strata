# Strata 0.2.0

**Experimental window layouts for Plasma 6.8 on Wayland.** Switch an existing desktop between floating windows, dynamic splits and scrollable columns with a click, a shortcut or a command.

![Plasma controls rendered offscreen with five simulated windows](assets/chooser.png)

This project has its own C++ layout engine, a native KWin plugin, a Qt Quick panel widget, a KDE settings module and a command-line client. The portable engine uses C++20. KWin 6.8.4's CMake target requires C++23 for the native adapter. No JavaScript calculates window layouts. The panel uses QML bindings and event handlers.

## Before you try it

This alpha compiled against Arch's KWin 6.8.4. It has **not run in a live Wayland session here**. A native plugin runs in the compositor process and a fault can close your desktop session. Save open work. Try the isolated test below before loading it into your normal session. Disable competing auto-tilers such as HyprKwin first. Installation leaves the plugin off by default. An existing autoload preference survives package upgrades and removal.

Check the version from a terminal inside Plasma. Use a fresh login if you have just upgraded KWin.

```bash
kwin_wayland --version
echo "$XDG_SESSION_TYPE"
pacman -Q kwin kconfig qt6-base
```

### Install the local Arch binary

Use only on **x86_64, KWin 6.8.4-3 (Arch package release), Qt 6.12.1 or compatible, KDE Frameworks 6.33 or compatible**. The archive is unsigned and built outside official Arch repositories. Inspect the supplied source or compile locally if preferred. Leave package signature verification settings intact.

```bash
sudo pacman -U ./strata-kwin-0.2.0-1-x86_64.pkg.tar.zst
```

### Alternatively, build the source on Arch

From the extracted source directory with base-devel installed, run the following in a normal account. The recipe uses this local tree, so keep the packaging folder inside the project. No Git checkout or KWin source download is needed.

```bash
cd packaging
makepkg -si
```

The local recipe targets KWin 6.8.x and Frameworks 6.33 or newer. The provided binary is pinned to the exact KWin package release for conservative ABI compatibility. Other KWin patch versions require a rebuild and may need code changes. Use a supported full Arch installation without mixing package versions. The loader checks the plugin interface version. **Rebuild after every KWin release.** Previous 6.8 builds can have older headers than the ones tested here.

## First run

Run the disposable test after installing. It requires Python 3, dbus-run-session, Bash, KWin and a working software rendering stack. The test uses a private D-Bus session, temporary HOME and virtual Wayland compositor. Take failures seriously. A failed test is a reason to investigate before trying this on your normal desktop.

```bash
bash /usr/libexec/strata/nested.sh
```

If the test passes, use a noncritical session with ordinary resizable, unmaximized windows. Try the temporary load first. This keeps autoload unchanged.

```bash
stratactl load
stratactl layout dwindle
stratactl layout scrolling
stratactl layout floating
```

Right-click a Plasma panel, enter edit mode, choose **Add Widgets**, search **Strata**, and place it on the panel. If a newly installed plugin or widget is missing, log out and back in once. Run `stratactl load` again after logging in.

The three panel buttons select Floating, Dwindle and Scrolling. The ellipsis opens the nine-layout chooser. The wheel cycles layouts; middle click toggles Floating and the most recently used tiled layout. The chooser shows the scrolling column position and visibility, join/detach and width presets, undo/redo, gap adjustments and session-only loading when offline. The panel targets its own display. **Pause** suspends management across the session.

Open **System Settings → Window Management → Strata** or run `stratactl settings` to adjust gaps, master width, scrolling column width, smart margins, wildcard app exclusions, navigation wrapping, experimental partial columns and optional mode persistence. Gap changes in the panel are session-only per desktop/output; saving settings clears them. Enable startup only after testing with `stratactl enable`. Startup and remembering layouts are independent. Each output and virtual desktop starts in Floating unless mode persistence is enabled.

## Shortcuts

| Default request | Action |
| --- | --- |
| Meta+Alt+1 | Floating and restore saved frame geometry |
| Meta+Alt+2 | Dwindle |
| Meta+Alt+3 | Scrolling |
| Meta+Alt+4 | Master over a side stack |
| Meta+Alt+5 | Grid |
| Meta+Alt+6 | Monocle |
| Meta+Alt+7 | Equal columns |
| Meta+Alt+8 | Equal rows |
| Meta+Alt+9 | Centered master |
| Meta+Alt+F | Toggle Floating and last tiled layout |
| Meta+Alt+Space | Cycle layouts |
| Meta+Alt+Arrow keys | Spatial focus or navigate scrolling columns and stacks |
| Meta+Ctrl+Alt+F | Recover all desktops to Floating and clear saved modes |

Search for **Strata** in KDE's Shortcuts page under KWin to resolve conflicts and set additional shortcuts. Check that recovery works before enabling startup. The plugin does not edit other shortcuts' configuration files.

## CLI reference

Run `stratactl ACTION` for the active output or `stratactl --output DP-1 ACTION` for a named output. Replace DP-1 with a name from `stratactl status`. Mode changes are queued. An ok response acknowledges the request, and the final frame follows asynchronously.

| Command | Effect |
| --- | --- |
| layout next / layout previous | Cycle in shortcut order |
| left / right / up / down | Spatial focus; change columns/stacks in Scrolling; cycle in Monocle |
| next-window / previous-window | Step through eligible window order |
| swap-left / swap-right / swap-up / swap-down | Swap with directional neighbour |
| toggle-floating / toggle-monocle | Return to previous layout or toggle the named layout |
| join / detach | Move the focused window into the preceding column, or into a new column to the right |
| column-left / column-right | Reorder the active scrolling column |
| width-next / width-prev | Cycle 33%, 50%, 67%, 100% column presets |
| gap-increase / gap-decrease / gap-reset | Session gap adjustment by 2 logical px or reset |
| grow / shrink | Change column width, master ratio or focused split by five points |
| rotate | Cycle the nearest Dwindle split through automatic, side by side and stacked; rotate Master to four sides |
| swap-prev / swap-next | Swap with the previous or next target |
| promote | Exchange with the first window in the order |
| float-window | Toggle a session exception for this window |
| pin / scratch / unpin | Assign one scratchpad window and minimize it, show or hide it, release it |
| undo / redo | Restore a previous layout structure in this desktop and output |
| reset | Rebuild the selected layout with its default ratios |
| status / inspect | JSON state or compositor frame arrays of eligible windows, with minimized flag |
| doctor / reload | Diagnose the build and bus connection, or reload settings |
| suspend / resume | Temporarily release windows across all displays, or resume management |
| recover | Return all desktops to Floating, clear histories, saved modes and individual exceptions |
| disable | Release windows, unload the plugin and turn off startup |

### Differences from a standalone compositor

- By default, Scrolling uses a viewport of **whole columns**. An opt-in experimental mode allows partly visible neighbouring columns on a single display with a full-width work area, and can center the focused column when space allows. It falls back to whole columns with multiple displays or a reserved side area. The experimental mode has only passed geometry tests, not real clipping, focus, or input tests. Overflow windows and inactive Monocle windows are temporarily minimized. They can appear minimized in the task manager. Restoring a window by hand can change the active column. Minimize effects depend on your Plasma settings. There is no pixel-by-pixel scrolling, custom animation effect or touchpad gesture capture.
- Focus uses planned frame geometry in non-scrolling tiled layouts. Sequential window navigation and directional navigation are separate. The wrap setting applies to sequential, Monocle and scrolling navigation. Structural ordering survives temporary minimization, maximization and fullscreen for eligible clients. Mouse-drag completion can swap with another tile under the dragged window center; resize completion adjusts the focused split or column/master ratio for supported layouts. These interactions are native-adapter changes, not live-verified. Dwindle splits the previous focus for single opens and balances batches. Very small Dwindle tiles fall back to a grid. Windows whose minimum sizes exceed a tile can remain floating.
- Dialogs, sticky windows, windows on multiple desktops, picture-in-picture, excluded apps, fullscreen, maximized and non-resizable windows stay outside regular layout control. An application can override placement constraints. Windows with a KWin-native tile are excluded to avoid overriding quick tiling. Applying a native tile relinquishes Strata’s saved geometry. Floating restores saved geometry where possible.
- Application exclusions are comma-separated case-insensitive resource class patterns; * and ? are supported. Activities filter visible clients and share layout preferences. A scratchpad can follow you to another desktop, changing the window's assigned desktop. One scratchpad is supported. Undo covers structural changes, not application actions or OS state.
- Saved modes are keyed by desktop ID and connector name. Moving cables can change the key. Split trees, exceptions and history are session-only. The plugin does not replace Darkly, add corner clipping, or modify blur settings.
- Live animated scrolling, gesture integration, advanced profiles, named scratchpads, a full rule editor, tabbed containers, KRunner integration and separate compositor effects remain future work.

## Recovery and removal

If anything moves unexpectedly, use `stratactl suspend`. For a full reset run `stratactl recover`. If startup is problematic, open a text console (often Ctrl+Alt+F3), sign in as your normal account, and run the following before your next login.

```bash
stratactl disable-offline
```

If the executable is missing, run `kwriteconfig6 --file kwinrc --group Plugins --key strataEnabled false`. This changes future autoload. It cannot restore an already lost session. To uninstall, remove the panel widget, then run the following from Plasma.

```bash
stratactl disable
sudo pacman -R strata-kwin
```

Your preferences in `~/.config/stratarc` remain. See [the test report](docs/TESTING.md) for validation limits, developer builds and fault reporting. The project is licensed under GPL-3.0-or-later.
