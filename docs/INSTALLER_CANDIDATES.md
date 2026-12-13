# Installer and update candidates

Target: joint kriv 0.8.0 with the accepted Planner and other application changes, built from one frozen integration commit. This component branch is not that final integration commit and does not publish a release.

The old 0.7.0 setup/AppImage were packaging smoke fixtures only. They are not the requested deliverables. Final packages require native 0.8.0 binaries and matching REVISION.txt from the common accepted source SHA.

## Windows x64

The wrapper consumes the complete, already audited portable ZIP. It verifies its SHA-256, REVISION.txt and every internal checksum before running NSIS 3.11.

- Per-user installation under LocalAppData/Programs/kriv, a Start Menu entry, and an entry in Installed Apps.
- The existing portable ZIP remains unchanged. A folder containing a portable kriv executable without the installer marker is refused.
- Upgrades preserve existing .kriv files, including edited examples.
- Uninstall deletes an explicit list of packaged non-project files and its own shortcuts/registry entry. It never recursively deletes a directory and preserves application preferences, recovery files and projects.
- The setup and uninstaller icons are rendered from assets/branding/kriv-mark.svg.
- The candidate is unsigned. Hosted Windows installation/CLI tests do not establish interactive desktop, GPU or F12 compatibility.

From a machine with Python 3.11+ and NSIS:

    python packaging/windows/build_installer.py --archive INPUT.zip --sha256 ZIP_SHA256 --revision FULL_SOURCE_SHA --version 0.8.0 --output build/candidates

The Windows installer workflow runs only on an explicit dispatch with the exact successful 0.8.0 portable workflow run, source SHA and application version. The existing older installer is downloaded only as an upgrade-test fixture; it is not rebuilt or shipped. It checks that the run succeeded on that SHA, wraps that artifact, verifies --version and --revision, upgrades the older installation, protects a portable folder and preserves legacy projects through uninstall on windows-2025. It publishes a short-lived Actions candidate artifact, never a GitHub Release.

## Linux x86-64 AppImage

The current wrapper uses the existing Arch kit and its SHA-256-locked runtime inventory. It bundles the selected Qt, CAD, imaging and renderer dependencies, original package notices and source/provenance information. Host glibc, the C++ runtime and graphics drivers remain dependencies.

The initial packaging smoke fixture contained native components built on Arch. ELF inspection requires glibc 2.44 and GLIBCXX 3.4.32. Normal FUSE launch, extraction fallback, public-project round trip and a native workspace scenario were checked on an Arch x86-64 host with glibc 2.44. Ubuntu compatibility is not established.

For an Ubuntu/LTS target, rebuild the application, Qt/CAD/imaging dependencies and renderer on the oldest intended native baseline, then package and test there. Merely wrapping the Arch binaries does not lower the baseline. See the [official AppImage guidance](https://docs.appimage.org/reference/best-practices.html).

The original Arch tar.gz and pacman package are retained.

    python packaging/linux/build_appimage.py --archive INPUT.tar.gz --sha256 ARCHIVE_SHA256 --revision FULL_SOURCE_SHA --version 0.8.0 --runtime runtime-x86_64 --runtime-sha256 RUNTIME_SHA256 --output build/candidates --cache build/runtime-cache --download

The builder checks every input and runtime-library hash, runs AppRun --revision, records the source/package inventory and emits the AppImage, its SHA-256 and metadata. Downloading missing pinned packages requires the explicit --download flag.

The packaging smoke build used the official AppImage/type2-runtime continuous asset with SHA-256 617aa77314d57c8b8e4fae9c3f0b35af7b30d5529cb69e98f64f92510ed98a46. Resolve and verify the current official asset before intentionally updating this toolchain input.

## Update menu integration

Public integration API:

    void kriv::installUpdateMenu(QMainWindow *window, QMenu *target = nullptr);

The default adds an Updates menu. The UX owner can pass their Help menu instead. No window.cpp, panel implementation, toolbar or preferences-dialog change is required. The main.cpp integration is one include and one call. CMake adds the isolated module and Qt Network. The Arch runtime lock now retains the matching TLS backend and OpenSSL SONAMEs for the next native build.

- A manual Check for updates action contacts the fixed romantrnt/kriv GitHub Releases endpoint.
- Notify at startup is off by default. When explicitly enabled it checks at most once per 24 hours.
- Only newer stable X.Y.Z releases are considered.
- Windows installer receives a setup EXE; portable receives a ZIP. AppImage receives an AppImage; the standalone Arch archive receives an Arch archive. Formats are not silently substituted.
- A pacman-managed installation is directed to the system package manager. Development/unknown installations can review the release page.
- The user chooses the save path. Downloads require release integrity information, are bounded by the recorded asset size, follow only allowed HTTPS asset redirects and must match SHA-256 before atomic saving.
- A failed or cancelled download does not replace an existing destination. Downloaded code is never launched automatically. On Windows the service attempts to retain the Internet-zone mark.
- No project, library path, telemetry payload or local diagnostic is sent.

Settings live under updates/notifyOnStartup and updates/lastCheck. Menu actions have stable object names check-for-updates and notify-about-updates. The module owns its own small EN/RU/中文 labels without editing the existing UI translation files.

Build the isolated tests without CAD dependencies:

    cmake -S tests/updates -B build/update-tests -G Ninja
    cmake --build build/update-tests
    QT_QPA_PLATFORM=offscreen ctest --test-dir build/update-tests --output-on-failure

For the explicit live manual GitHub check, set KRIV_UPDATE_LIVE=1 when running update-tests. The regular suite stays deterministic and does not contact GitHub.

## Repeat on the next source revision

1. Build the application/portable kit with the normal native build on the intended baseline.
2. Finish the platform package audit and record the full application source SHA.
3. Pass that exact kit, source SHA, actual application version and external SHA-256 to the wrapper. Do not relabel an older executable.
4. Repeat the installer lifecycle or AppImage entry-point check and publish only after release approval.
5. When publishing, use the exact versioned filenames expected by the update selector and a SHA256SUMS file for all release assets. Preserve package-managed update routes.

## Version gate before integration

    python -m unittest discover -s tests/packaging -v

These tiny fixtures prove that a 0.7.0 BUILD.txt cannot produce a package labelled 0.8.0. Both real wrappers also require the exact full source revision and external SHA-256. AppRun and the native Windows lifecycle check the executable's own --version.

The native Windows and Arch archive names now read the version through packaging/read_version.py. The installer workflow has no stale source-SHA or portable-run fallback and never rebuilds 0.7.0 on a component-branch push.

## Build the accepted common 0.8 source

After the Planner/render/application owner freezes the joint branch, record its full SHA. The component branch itself is not an accepted application freeze.

    gh workflow run qt.yml --ref COMMON_BRANCH -f arch_kit=true
    gh workflow run windows-compatibility.yml --ref COMMON_BRANCH -f source_sha=COMMON_SHA

The Linux dispatch builds the native preview and complete Arch kit without requiring a commit-message marker. Verify the Linux run head SHA and all package REVISION.txt values against COMMON_SHA. The Windows build explicitly checks out and audits COMMON_SHA. Both executables must report 0.8.0.

After both native runs succeed, wrap that Windows portable run with installer-candidates.yml and wrap the same-source Arch tarball with build_appimage.py. The old 0.7 installer is used solely for the upgrade regression. Do not create a public release or tag until the shared acceptance is complete.
