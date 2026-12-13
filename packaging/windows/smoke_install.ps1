param([Parameter(Mandatory=$true)][string]$Installer,
      [Parameter(Mandatory=$true)][string]$PreviousInstaller,
      [Parameter(Mandatory=$true)][string]$Revision,
      [Parameter(Mandatory=$true)][string]$Version,
      [Parameter(Mandatory=$true)][string]$Output)
$ErrorActionPreference = "Stop"
$root = Join-Path $env:RUNNER_TEMP ("kriv-upgrade-" + [guid]::NewGuid().ToString("N"))
$install = Join-Path $root "application"
New-Item -ItemType Directory -Path $root -Force | Out-Null
$env:QT_QPA_PLATFORM = "offscreen"
function Install-At([string]$Path, [string]$Destination) {
    $p = Start-Process -FilePath $Path -ArgumentList @("/S", "/D=$Destination") -Wait -PassThru
    return $p.ExitCode
}
$oldRecord = Get-Content "$PreviousInstaller.json" -Raw | ConvertFrom-Json
if ((Get-FileHash $PreviousInstaller -Algorithm SHA256).Hash.ToLower() -ne $oldRecord.installer_sha256) {
    throw "Previous installer checksum mismatch"
}
if ((Install-At $PreviousInstaller $install) -ne 0) { throw "Previous installation failed" }
$exe = Join-Path $install "kriv-qt.exe"
$oldVersion = (& $exe --version | Out-String).Trim()
if ($LASTEXITCODE -ne 0) { throw "Previous executable failed" }
$legacy = Join-Path $root "legacy-project.kriv"
Copy-Item (Join-Path $install "measured-room.kriv") $legacy
$legacyHash = (Get-FileHash $legacy -Algorithm SHA256).Hash
$project = Join-Path $install "owner-project.kriv"
Copy-Item $legacy $project
Add-Content -LiteralPath $project -Value " "
$example = Join-Path $install "living-room.kriv"
Add-Content -LiteralPath $example -Value " "
$projectHash = (Get-FileHash $project -Algorithm SHA256).Hash
$exampleHash = (Get-FileHash $example -Algorithm SHA256).Hash
$portable = Join-Path $root "portable-protected"
New-Item -ItemType Directory $portable | Out-Null
Copy-Item $exe (Join-Path $portable "kriv-qt.exe")
Copy-Item $legacy (Join-Path $portable "owner-project.kriv")
$portableExeHash = (Get-FileHash (Join-Path $portable "kriv-qt.exe") -Algorithm SHA256).Hash
if ((Install-At $Installer $portable) -eq 0) { throw "Installer accepted a portable folder" }
if ((Get-FileHash (Join-Path $portable "kriv-qt.exe") -Algorithm SHA256).Hash -ne $portableExeHash -or
    (Test-Path (Join-Path $portable "kriv-installation.ini"))) { throw "Portable folder was modified" }
if ((Install-At $Installer $install) -ne 0) { throw "Upgrade failed" }
$actualVersion = (& $exe --version | Out-String).Trim()
if ($LASTEXITCODE -ne 0 -or $actualVersion -ne "kriv $Version") { throw "Installed version mismatch" }
$actualRevision = (& $exe --revision | Out-String).Trim()
if ($LASTEXITCODE -ne 0 -or $actualRevision -ne $Revision) { throw "Installed source revision mismatch" }
$registry = "HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\kriv"
if ((Get-ItemProperty $registry).InstallLocation -ne $install) { throw "Wrong uninstall registration" }
$menu = Join-Path ([Environment]::GetFolderPath("StartMenu")) "Programs\kriv\kriv.lnk"
if (!(Test-Path $menu)) { throw "Start Menu shortcut missing" }
$copy = Join-Path $root "roundtrip.kriv"
& $exe --roundtrip-to $copy $legacy
if ($LASTEXITCODE -ne 0 -or !(Test-Path $copy)) { throw "Legacy project did not reopen" }
$before = Get-Content $legacy -Raw | ConvertFrom-Json
$after = Get-Content $copy -Raw | ConvertFrom-Json
if (@($before.objects).Count -ne @($after.objects).Count) { throw "Round trip changed object count" }
if ((Install-At $Installer $install) -ne 0) { throw "Reinstall failed" }
if ((Get-FileHash $project -Algorithm SHA256).Hash -ne $projectHash -or
    (Get-FileHash $example -Algorithm SHA256).Hash -ne $exampleHash -or
    (Get-FileHash $legacy -Algorithm SHA256).Hash -ne $legacyHash) { throw "Upgrade changed a project" }
Start-Process -FilePath (Join-Path $install "Uninstall.exe") -ArgumentList "/S" -Wait
$deadline = (Get-Date).AddSeconds(60)
while ((Test-Path $exe) -and (Get-Date) -lt $deadline) { Start-Sleep -Milliseconds 250 }
if ((Test-Path $exe) -or (Test-Path $registry) -or (Test-Path $menu)) { throw "Uninstall incomplete" }
if ((Get-FileHash $project -Algorithm SHA256).Hash -ne $projectHash -or
    (Get-FileHash $example -Algorithm SHA256).Hash -ne $exampleHash -or
    (Get-FileHash $legacy -Algorithm SHA256).Hash -ne $legacyHash) { throw "Uninstall changed a project" }
@{
    application_revision=$Revision; actual_version=$actualVersion; upgrade_from=$oldVersion;
    installed_revision_verified=$true; legacy_project_roundtrip=$true; portable_folder_protected=$true;
    start_menu_shortcut=$true; uninstall_registration=$true; upgrade_preserves_projects=$true;
    uninstall_preserves_projects=$true; interactive_desktop_gpu_f12="not tested"; signed=$false
} | ConvertTo-Json | Set-Content -LiteralPath $Output -Encoding utf8
Write-Host "Version, revision, upgrade, portable protection and project preservation passed"
