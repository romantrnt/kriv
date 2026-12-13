param([Parameter(Mandatory=$true)][string]$Installer,
      [Parameter(Mandatory=$true)][string]$Revision,
      [Parameter(Mandatory=$true)][string]$Output)
$ErrorActionPreference = "Stop"
$root = Join-Path $env:RUNNER_TEMP ("kriv-install-" + [guid]::NewGuid().ToString("N"))
$install = Join-Path $root "application"
New-Item -ItemType Directory -Path $root -Force | Out-Null
function Install-Candidate {
    $p = Start-Process -FilePath $Installer -ArgumentList @("/S", "/D=$install") -Wait -PassThru
    if ($p.ExitCode -ne 0) { throw "Installer failed: $($p.ExitCode)" }
}
Install-Candidate
$exe = Join-Path $install "kriv-qt.exe"
$env:QT_QPA_PLATFORM = "offscreen"
$actual = (& $exe --revision | Out-String).Trim()
if ($LASTEXITCODE -ne 0 -or $actual -ne $Revision) { throw "Installed executable revision mismatch" }
$registry = "HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\kriv"
if ((Get-ItemProperty $registry).InstallLocation -ne $install) { throw "Wrong uninstall registration" }
$menu = Join-Path ([Environment]::GetFolderPath("StartMenu")) "Programs\kriv\kriv.lnk"
if (!(Test-Path $menu)) { throw "Start Menu shortcut missing" }
$source = Join-Path $install "measured-room.kriv"
$copy = Join-Path $root "roundtrip.kriv"
& $exe --roundtrip-to $copy $source
if ($LASTEXITCODE -ne 0 -or !(Test-Path $copy)) { throw "Installed application round trip failed" }
$project = Join-Path $install "owner-project.kriv"
Set-Content -LiteralPath $project -Value "owner project sentinel" -NoNewline
$example = Join-Path $install "living-room.kriv"
Add-Content -LiteralPath $example -Value " "
$projectHash = (Get-FileHash $project -Algorithm SHA256).Hash
$exampleHash = (Get-FileHash $example -Algorithm SHA256).Hash
Install-Candidate
if ((Get-FileHash $project -Algorithm SHA256).Hash -ne $projectHash -or
    (Get-FileHash $example -Algorithm SHA256).Hash -ne $exampleHash) { throw "Upgrade changed a project" }
Start-Process -FilePath (Join-Path $install "Uninstall.exe") -ArgumentList "/S" -Wait
$deadline = (Get-Date).AddSeconds(60)
while ((Test-Path $exe) -and (Get-Date) -lt $deadline) { Start-Sleep -Milliseconds 250 }
if (Test-Path $exe) { throw "Uninstaller left application executable" }
if (Test-Path $registry) { throw "Uninstaller registration remains" }
if (Test-Path $menu) { throw "Start Menu shortcut remains" }
if ((Get-FileHash $project -Algorithm SHA256).Hash -ne $projectHash -or
    (Get-FileHash $example -Algorithm SHA256).Hash -ne $exampleHash) { throw "Uninstall changed a project" }
@{
    application_revision=$Revision; installed_revision_verified=$true; installed_roundtrip=$true;
    start_menu_shortcut=$true; uninstall_registration=$true; upgrade_preserves_projects=$true;
    uninstall_preserves_projects=$true; interactive_desktop_gpu_f12="not tested"; signed=$false
} | ConvertTo-Json | Set-Content -LiteralPath $Output -Encoding utf8
Write-Host "Installer, installed executable, upgrade and uninstall checks passed"
