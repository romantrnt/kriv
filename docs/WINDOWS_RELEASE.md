# Windows x64 distribution for 0.8.0

Keep the portable ZIP, the installer and Linux builds on the same source revision. The portable build runs on Windows Server 2025 using MSYS2 UCRT64. It checks the CLI and packages the CPU renderer. A normal interactive Windows desktop, graphics drivers and F12 remain unverified. Both downloads are unsigned.

## Reproduce the portable build

Run the Windows workflow on the exact branch containing the accepted source. Pass its full commit as the source input and keep the branch stationary until the installer finishes. Use a successful matching run when available.

```sh
gh workflow run windows-compatibility.yml --repo romantrnt/kriv \
    --ref "$branch" -f source_sha="$release_sha"
gh run download "$portable_run" --repo romantrnt/kriv \
    -n "kriv-0.8.0-windows-x64-$release_sha" -D windows-artifact
```

On a manual dispatch, the Setup job only runs when the workflow ref and source input resolve to the same commit. It uses this run’s ZIP on a second, clean Windows runner. Download the artifact named `kriv-windows-installer-candidate-<full source SHA>` from that run. Do not distribute the previous installer: it is pinned solely for the 0.7.0 upgrade test. If its artifact has expired, verify a replacement fixture before rebuilding.

Check the Setup checksum and its JSON record against the portable ZIP and Linux revision. The installer test opens the public example in a Windows window, then exercises the library, drag, Save As and reopening the copy with the offscreen Qt plugin. It also checks upgrade, reinstall, protection of portable folders and preservation of projects after uninstall. This is not a test of a specific user’s GPU, driver, signing or antivirus software.

## Native dependencies

Qt/OCCT/OCIO/OIIO and Rust come from the build environment. Eigen 3.4.0 is checksum pinned,
CADCraft is Cargo.lock/revision pinned, standalone CPU Cycles is upstream
21981b16bd43ffe5012c689155d9c470d7ab811c (same upstream source as Linux).

From an already prepared MSYS2 UCRT64 environment with the packages listed in
the workflow, the same command is:

```sh
KRIV_EXPECTED_SHA="$release_sha" ./qt/windows/build.sh \
  "$PWD/build/windows-release" "$PWD/build/windows-output" 2
```

Packaging deploys Qt plugins, recursively resolves x64 PE imports, copies runtime
DLLs beside the application and separately beside Cycles, and retains dependency
package identities and license files. Missing dependencies/notices abort rather
than producing an incomplete ZIP. The minimal automatic smoke strips UCRT64
from the app's PATH, uses offscreen only for --revision and the public measured
project's exact CLI roundtrip. It does not prove native GUI, GPU or F12 rendering.
README-Windows.txt gives the one edit/save/close/reopen/F12 pass for the user.

The application, Cycles and two local LGPL DLLs are matched byte-for-byte to the build tree. Other DLLs require an exact package match. Both sets are rechecked after staging. The ZIP carries the corresponding application Git archive, the PlaneGCS and Krita triangle sources and their build files. Check the separate source delivery for bundled third-party runtime packages before publication.

The pipeline records exact installed MSYS2 versions in DEPENDENCIES-msys2.txt.
The MSYS2 resolver is rolling: this is a reproducible procedure with a recorded
resolved environment, not a claim of bit-identical future dependency resolution.
A long-term rebuild also needs those package versions retained in a dependency
cache. The portable ZIP also works independently of Setup.

Payload comes only from CMake install and official dependency prefixes. No
apartment, original photos, Hozy/game files, private-scenes or user imports may
be included. DLLS.json and SHA256SUMS allow checking each payload. Mandatory
project, upstream and dynamic dependency notices are retained. Core evaluator,
UI and document format are not altered by this packaging layer.
