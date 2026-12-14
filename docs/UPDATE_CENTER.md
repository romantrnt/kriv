# Update center

The Updates menu opens one window with the installed version, latest stable version, release notes, selected package, download/checking progress and the final install action. Notifications are off by default and can be enabled explicitly in this window or the menu.

The production metadata endpoint is fixed to https://api.github.com/repos/romantrnt/kriv/releases/latest.

Only public stable GitHub Releases in romantrnt/kriv are accepted. Exact repository/tag/asset URLs, size, SHA-256 and agreement between GitHub's asset digest and SHA256SUMS (when both are present) are checked. There is no Actions endpoint, alternate catalog, update-server setting, environment URL override, or automatic downloaded-code execution. Release notes are displayed as plain text.

## User flow

1. Open Updates > Update center, review installed/latest versions and notes.
2. Download the selected package. Cancellation or corrupt/truncated bytes cannot replace an accepted cache file or the installed application.
3. After verification, choose **Update and restart**. A separate confirmation explains the operation and any unsigned Windows publisher status.
4. The normal main-window close event asks Save / Discard / Cancel for a dirty project. Cancel leaves the project open and launches no helper. Save failure also prevents handoff.
5. The detached helper waits for the application to exit. Preferences are synchronized before handoff and remain in the same user profile.
6. Installation/restart results remain visible in the center. Network failure, current version, pacman management, integrity failure and install failure are distinct states.

## Package behavior

| Current package | Operation |
| --- | --- |
| Installed Windows Setup | Run verified Setup through the normal Windows shell, preserve its Internet-zone mark, use the ordinary visible wizard and restart the expected installed version. No /S, runas, elevated token or security-warning bypass. |
| Owned writable type2 AppImage in an owned writable directory | Stage on the same filesystem, verify again, retain the original as a recovery file, replace by renaming, and restart. The visible new application acknowledges startup through its private local update cache. An immediate failed startup restores and restarts the original. |
| Read-only/shared/unowned AppImage | Explain why replacement is unavailable and offer saving a verified new copy to another filename; never overwrite the running image through this fallback. |
| pacman | Explain that the system package manager owns the installation; offer no application installer. |
| Arch portable archive with bundled libraries | Offer a verified copy of `kriv-<version>-arch-portable-x86_64.tar.gz`. Extract it into a new directory and run `./run.sh`. If it is missing, do not substitute the system-library archive. |
| Windows portable ZIP / Arch system-library archive | Offer a verified copy in the same format. Extract it separately; the working directory is not replaced. |

Windows Setup can be cancelled or blocked by Windows policy/SmartScreen. The helper does not override that decision. Invalid publisher signatures are rejected; a genuinely unsigned installer is described as unsigned. An existing other kriv process prevents Setup rather than terminating another project. The helper is copied outside the installation directory and links only system libraries, avoiding locked application DLLs.

AppImage replacement rejects symlinks, hardlinks, foreign ownership and group/world-writable image locations. It checks the old image digest before renaming and uses a unique sibling recovery filename. Backup restoration never overwrites a replacement that changed independently. If the new application remains alive without acknowledging startup, it is not killed: it could already contain new unsaved changes. This is reported as unconfirmed, with the recovery copy retained. A crash before startup acknowledgement is rolled back automatically.

## Integration

Updater code stays in qt/src/update_service.*, update_install.* and update_helper_win.cpp. The existing installUpdateMenu(window, optionalMenu) API and stable action names remain. No changes to Window, Planner, Controls or project formats are required. Normal Window::closeEvent supplies unsaved-project/recovery/workspace behavior.

Windows CMake builds/installs kriv-update-helper.exe; the package provenance audit includes its exact matching build bytes. AppImage helper code is embedded in the updater, requiring /bin/sh and ordinary coreutils on the supported baseline. Backup paths are retained in the private updates/appImageBackup preference.

## Evidence and test boundaries

tests/updates uses temporary profiles/projects and an in-process fake Qt network transport serving release fixtures under the real production URL names. Test injection is compiled only with KRIV_UPDATE_TESTING, absent from the shipped application. No release or production URL is changed to run tests.

Cases cover distinct UI states, notes/versions, corrupt and cancelled transfer, post-download tamper, final-confirmation cancel, dirty-project Cancel and Save, helper-launch refusal, writable/read-only AppImage behavior, version transition, startup rollback and unchanged project/preferences bytes. Linux shell fixtures stand in for future AppImages only in the test build; production requires actual type2 AppImage headers.

Windows fixtures exercise the real detached helper with local, self-closing ordinary Windows fixture windows: Setup acceptance/cancellation, no silent flag, installed-version checking and restart markers. These fixtures are not a real future kriv release, a SmartScreen bypass test, physical hardware/GPU testing or a test against the user's Preview. The production installer remains unsigned unless Windows verifies a publisher signature.

A final combined application revision still needs packaging and product acceptance before release. This branch does not modify main, tags or releases.
