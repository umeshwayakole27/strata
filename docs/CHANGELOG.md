# Changelog

## 0.2.0 — native layout alpha

- Nine modes: the original six, equal columns, equal rows, centered master.
- Spatial focus, directional swaps, sequential navigation, column reordering, width presets and four-direction master rotation.
- Persistent membership and transient layout projection preserve ratios and order through temporary window states. Native KDE quick tiling is excluded instead of detached.
- Experimental partial columns and optional focus centering; disabled by default, whole-column fallback on multiple displays or a reserved side edge.
- Mouse drag-to-swap and supported resize-to-adjust on completion; native behaviour requires live validation.
- One-click panel controls, scrolling position strip, history, session gaps, offline load and a floating toggle.
- Wildcard app rules, configurable wrapping, safer deferred window removal and guarded lifetime checks.
- Expanded geometry regressions, including 80,000 partial-column viewport passes.

## 0.1.0

Initial C++ layout engine, native KWin 6.8 plugin, panel widget, KCM, CLI and opt-in startup.
