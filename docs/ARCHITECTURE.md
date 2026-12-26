# Architecture

The controller runs in KWin. The plasmoid and CLI send commands to the session service org.kde.KWin at /Strata on org.stratawm.Control1. Command takes two strings (action and output name). An empty output selects KWin's active output. The Changed signal invalidates cached panel state. The QML extension uses asynchronous requests with a generation number to drop late status replies.

The event loop coalesces window and workspace signals with an 8 ms single-shot timer. Each layout is keyed by desktop identifier and connector. The engine uses integer logical pixels, a binary split tree, insertion order and independent column membership. A 24-entry undo stack stores layout states and prunes stale IDs when windows disappear. The engine stores no native pointers. Client records hold a guarded pointer, a session ID, first floating frame and separate flags for app exclusions and minimized windows owned by Strata.

The adapter skips special clients and respects the compositor's work area. Visible cells outside minimum constraints are released. Scrolling and Monocle minimize windows they cannot display. A client can refuse minimization. In that case the adapter does not force it off the monitor. Window movement is queued by Wayland clients and the current version does not track every configure acknowledgement.

The plugin uses the versioned KWin interface from the installed headers. No patched compositor and no network service are required. A plugin error can still take down the desktop. Keep product logic in the portable library and test new KWin bindings in a nested compositor before use.

## Next work

Validate the native adapter on a full Plasma desktop. Prioritize minimizing and restoring windows across display changes, D-Bus lifecycle, shortcuts and the flow of focus when applications open or close. Add a compositor effect only after clipping, hit testing and Overview behaviour are proven on multiple displays. Rich app rules, animation settings, custom zones, tab bars and gestures have no implementation in 0.1.0.
