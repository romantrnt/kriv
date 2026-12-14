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
# Refuse to run a destructive lifecycle test on an existing user installation.
$registry = "HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\kriv"
$menu = Join-Path ([Environment]::GetFolderPath("StartMenu")) "Programs\kriv\kriv.lnk"
if ((Test-Path $registry) -or (Test-Path $menu)) { throw "A clean test account is required" }
if ($oldRecord.version -ne "0.7.0") { throw "Expected the 0.7.0 upgrade fixture" }
$clean = Join-Path $root "Clean setup"
if ((Install-At $Installer $clean) -ne 0) { throw "Clean installation failed" }
$cleanExe = Join-Path $clean "kriv-qt.exe"
if ((& $cleanExe --revision | Out-String).Trim() -ne $Revision -or $LASTEXITCODE -ne 0) {
    throw "Clean install revision mismatch"
}
if ((& $cleanExe --version | Out-String).Trim() -ne "kriv $Version" -or $LASTEXITCODE -ne 0) {
    throw "Clean install version mismatch"
}
$demo = Join-Path $clean "living-room.kriv"
$demoHash = (Get-FileHash $demo -Algorithm SHA256).Hash
$title = (Get-Content $demo -Raw -Encoding utf8 | ConvertFrom-Json).name
if (!$title -or !(Test-Path $menu)) { throw "Missing example or Start Menu shortcut" }
# This is the desktop executable, with no test flag or forced offscreen plugin.
# A native project window does not constitute interactive GPU/F12 acceptance.
Remove-Item Env:QT_QPA_PLATFORM
try {
    $app = Start-Process -FilePath $cleanExe -ArgumentList ('"' + $demo + '"') -WorkingDirectory $root -PassThru
    $until = (Get-Date).AddSeconds(55)
    do {
        Start-Sleep -Milliseconds 300
        $app.Refresh()
        if ($app.HasExited) { throw "Installed editor exited before opening the room" }
        $shown = $app.MainWindowHandle -ne 0 -and $app.MainWindowTitle.Contains($title) -and $app.Responding
    } until ($shown -or (Get-Date) -gt $until)
    if (!$shown) { throw "No responsive window with the public project title" }
    if (!$app.CloseMainWindow() -or !$app.WaitForExit(30000) -or $app.ExitCode -ne 0) {
        throw "The installed window did not exit normally"
    }
} finally {
    $env:QT_QPA_PLATFORM = "offscreen"
}
if ((Get-FileHash $demo -Algorithm SHA256).Hash -ne $demoHash) { throw "Opening modified the example" }
python (Join-Path $PSScriptRoot "verify_installed_library.py") $clean (Join-Path $root "Library check")
if ($LASTEXITCODE -ne 0) { throw "Installed library acceptance failed" }
Start-Process -FilePath (Join-Path $clean "Uninstall.exe") -ArgumentList "/S" -Wait
$deadline = (Get-Date).AddSeconds(60)
while (((Test-Path $cleanExe) -or (Test-Path $registry) -or (Test-Path $menu)) -and (Get-Date) -lt $deadline) {
    Start-Sleep -Milliseconds 250
}
if ((Test-Path $cleanExe) -or (Test-Path $registry) -or (Test-Path $menu)) { throw "Clean uninstall incomplete" }
if ((Install-At $PreviousInstaller $install) -ne 0) { throw "Previous installation failed" }
$exe = Join-Path $install "kriv-qt.exe"
$oldVersion = (& $exe --version | Out-String).Trim()
if ($LASTEXITCODE -ne 0 -or $oldVersion -ne "kriv 0.7.0") { throw "Previous executable mismatch" }
if ((& $exe --revision | Out-String).Trim() -ne $oldRecord.application_revision -or $LASTEXITCODE -ne 0) { throw "Wrong upgrade input" }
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
if ((Get-ItemProperty $registry).InstallLocation -ne $install) { throw "Wrong uninstall registration" }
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
    clean_install=$true; public_demo_window_opened=$true; public_demo_closed_normally=$true;
    library_picker_insert_drag_save_reopen=$true; library_test_platform="offscreen";
    application_revision=$Revision; actual_version=$actualVersion; upgrade_from=$oldVersion;
    installed_revision_verified=$true; legacy_project_roundtrip=$true; portable_folder_protected=$true;
    start_menu_shortcut=$true; uninstall_registration=$true; upgrade_preserves_projects=$true;
    uninstall_preserves_projects=$true; interactive_desktop_gpu_f12="not tested"; signed=$false
} | ConvertTo-Json | Set-Content -LiteralPath $Output -Encoding utf8
Write-Host "Version, revision, upgrade, portable protection and project preservation passed"
