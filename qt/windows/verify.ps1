param([Parameter(Mandatory=$true)][string]$SavedProject,
      [Parameter(Mandatory=$true)][string]$RenderedPng)
$ErrorActionPreference = 'Stop'
$exe = Join-Path $PSScriptRoot 'kriv-qt.exe'
if (-not (Test-Path $SavedProject -PathType Leaf)) { throw 'Save/reopen project is missing' }
if (-not (Test-Path $RenderedPng -PathType Leaf)) { throw 'F12 PNG is missing' }
$expected = (Get-Content (Join-Path $PSScriptRoot 'REVISION.txt') -Raw).Trim()
$actual = (& $exe --revision | Out-String).Trim()
if ($LASTEXITCODE -ne 0 -or $actual -ne $expected) { throw 'Build revision mismatch' }
$png = [IO.File]::ReadAllBytes((Resolve-Path $RenderedPng))
if ($png.Length -le 24 -or [BitConverter]::ToString($png[0..7]) -ne '89-50-4E-47-0D-0A-1A-0A') { throw 'Not a PNG' }
[ordered]@{ source_sha=$actual; os=[Environment]::OSVersion.VersionString;
  project_sha256=(Get-FileHash $SavedProject -Algorithm SHA256).Hash;
  png_sha256=(Get-FileHash $RenderedPng -Algorithm SHA256).Hash;
  note='File presence and hashes only. Operator must attest actual edit, close/reopen and F12.'
} | ConvertTo-Json | Set-Content -Encoding utf8 (Join-Path $PSScriptRoot 'Windows-local-check.json')
