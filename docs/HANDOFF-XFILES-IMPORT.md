# Handoff — Import from X-Files

### Goal

Add **Import from X-Files** to X-Amp as a separate task from the existing handoff.

### Where we are

X-Files implements `xfiles-import://export/v1` through the Windows launcher-for-results API. It supports `network-locations`, `network-locations-with-passwords`, and `media-preferences` (playback volume and last visualizer). Its x64 builds and 577 desktop tests passed. The changes are staged locally; the two-app flow has not been validated on Xbox.

### Next step

Read the v1 contract at `F:\workspace\x-files-uwp\docs\APP-IMPORT.md`. Verify the C++/WinRT launcher call in X-Amp's foreground UI flow, then add an import action and show the installed X-Amp `Package.Current().Id().FamilyName()` for setup. Validate results, deduplicate by connection fields, and store any returned password only in X-Amp's `PasswordVault`. A missing password must never overwrite one already stored. Handle cancellation, unavailable X-Files, and paginated results without losing local settings.

### Key files

- `F:\workspace\x-files-uwp\docs\APP-IMPORT.md` — wire fields, status codes, pagination, and test setup.
- `docs/STREAMING.md` — X-Amp network scope; importing does not implement network playback.

### Open questions

Verify launch-for-results and the return to X-Amp on real Xbox with both builds installed, given X-Amp's native MTA lifecycle. Test cancel, an unregistered caller, and connections with and without saved passwords.

### Context that would be lost

In X-Files, register the actual X-Amp package family in **Settings → App import access**. Each request requires **X** to share; **B** cancels. Use the actual installed X-Files family as the launch target. Do not log payloads or write passwords to disk.

### Suggested skills

`source-driven-development` for the WinRT call; `xbox-deploy` for hardware verification.
