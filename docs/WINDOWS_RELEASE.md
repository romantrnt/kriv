# Windows 0.7.0 release handoff

Status: the application and CPU renderer compiled in the UCRT64 job. A published archive still requires a complete dependency audit. A GUI session has not been verified.
The release ZIP must not be published until its real Windows job succeeds.
Windows GUI verification is deferred by the user to their own dual-boot session.
Do not reboot their computer. Label the package:
`Windows: experimental; runtime not yet verified`.

Use one agreed source commit containing these changes and the Linux release
changes/version. Set `KRIV_VERSION` centrally to 0.7.0 before the final freeze.
The build rejects a source SHA different from `KRIV_EXPECTED_SHA`; REVISION.txt
and the executable's --revision must agree. Do not manufacture a Windows
revision from a different source tree or bundle a Linux executable.

After coordinator agreement, with a clean public source commit and no private
material in its tree, the authorized temporary branch handoff is:

```sh
release_sha=<the agreed full 40-character Linux and Windows source SHA>
git push origin "$release_sha:refs/heads/build/windows-0.7.0"
gh workflow run windows-compatibility.yml --repo romantrnt/kriv \
  --ref build/windows-0.7.0 -f source_sha="$release_sha"
gh run list --repo romantrnt/kriv --workflow windows-compatibility.yml \
  --branch build/windows-0.7.0 --event workflow_dispatch
# Watch that exact run ID, inspect failures, and download only its artifact:
gh run watch <run-id> --repo romantrnt/kriv --exit-status
gh run download <run-id> --repo romantrnt/kriv \
  -n "kriv-0.7.0-windows-x64-$release_sha" -D windows-artifact
```

This workflow creates an Actions artifact, not a release/tag, and has only
contents:read. It never writes main or deletes branches. Publishing the final
v0.7.0 release belongs to the coordinator. The build job is Windows Server
2025 x64, UCRT64 Qt/OCCT/OCIO/OIIO and Rust; Eigen 3.4.0 is checksum pinned,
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
cache. No Windows installer or code-signing identity has been provisioned; the
output is an extract-and-run x64 ZIP, which satisfies the archive option.

Payload comes only from CMake install and official dependency prefixes. No
apartment, original photos, Hozy/game files, private-scenes or user imports may
be included. DLLS.json and SHA256SUMS allow checking each payload. Mandatory
project, upstream and dynamic dependency notices are retained. Core evaluator,
UI and document format are not altered by this packaging layer.
