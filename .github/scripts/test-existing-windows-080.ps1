param(
 [Parameter(Mandatory=$true)][string]$Installer,
 [Parameter(Mandatory=$true)][string]$PreviousInstaller,
 [Parameter(Mandatory=$true)][string]$Output,
 [switch]$AllowInstall
)
$ErrorActionPreference="Stop"
$expectedRevision="2837d8e8a9a83f4ebb32481c3b5d3a9e88826241"
$expectedSetup="8cbc1d4e39e7d3f82d2959968dd9b4c1e4a8cdc554923255ca8a36f888dccc32"
if (!$AllowInstall -or $env:GITHUB_ACTIONS -ne "true" -or $env:RUNNER_OS -ne "Windows" -or $env:RUNNER_ENVIRONMENT -ne "github-hosted") {
 throw "Test only on an explicitly requested disposable GitHub-hosted Windows runner; never a user's installed computer."
}
$registry="HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\kriv"
$menu=Join-Path ([Environment]::GetFolderPath("StartMenu")) "Programs\kriv\kriv.lnk"
if ((Test-Path $registry) -or (Test-Path $menu) -or (Get-Process -Name "kriv-qt" -ErrorAction SilentlyContinue)) {
 throw "Existing installation/process detected; refuse to change it."
}
$Installer=(Resolve-Path $Installer).Path
$PreviousInstaller=(Resolve-Path $PreviousInstaller).Path
if ((Get-FileHash $Installer -Algorithm SHA256).Hash.ToLower() -ne $expectedSetup) {throw "Accepted Setup hash mismatch"}
$old=Get-Content "$PreviousInstaller.json" -Raw | ConvertFrom-Json
if ($old.version -ne "0.7.0" -or (Get-FileHash $PreviousInstaller -Algorithm SHA256).Hash.ToLower() -ne $old.installer_sha256) {throw "Wrong 0.7.0 upgrade fixture"}
$record=Get-Content "$Installer.json" -Raw | ConvertFrom-Json
if ($record.version -ne "0.8.0" -or $record.application_revision -ne $expectedRevision -or $record.installer_sha256 -ne $expectedSetup) {throw "Accepted Setup provenance mismatch"}
$root=Join-Path $env:RUNNER_TEMP ("kriv-independent-2837-"+[guid]::NewGuid().ToString("N"))
New-Item -ItemType Directory -Path $root | Out-Null
Add-Type @'
using System;
using System.Text;
using System.Runtime.InteropServices;
public static class KrivWindowProbe {
 [StructLayout(LayoutKind.Sequential)] public struct Rect { public int Left,Top,Right,Bottom; }
 [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetClassName(IntPtr h,StringBuilder b,int n);
 [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
 [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h,out Rect r);
 [DllImport("user32.dll")] public static extern IntPtr GetProcessWindowStation();
 [DllImport("user32.dll")] public static extern IntPtr GetThreadDesktop(uint id);
 [DllImport("kernel32.dll")] public static extern uint GetCurrentThreadId();
 [DllImport("kernel32.dll")] public static extern uint WTSGetActiveConsoleSessionId();
 [DllImport("user32.dll")] public static extern IntPtr OpenInputDesktop(uint flags,bool inherit,uint access);
 [DllImport("user32.dll")] public static extern bool CloseDesktop(IntPtr h);
 [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern bool GetUserObjectInformation(IntPtr h,int index,StringBuilder value,int n,out uint needed);
 public static string ObjectName(IntPtr h) { var b=new StringBuilder(512); uint n; return GetUserObjectInformation(h,2,b,1024,out n)?b.ToString():"unavailable"; }
}
'@
$probe=@{source=$expectedRevision;version="0.8.0";setup_sha256=$expectedSetup;status="in_progress";stages=@();physical_windows_hardware_tested=$false;signed=$false;frames_captured=$false}
function Record([string]$Stage) {
 $probe.stages+=@{stage=$Stage;utc=[DateTime]::UtcNow.ToString("o")}
 $probe | ConvertTo-Json -Depth 10 | Set-Content -LiteralPath $Output -Encoding utf8
 Write-Host "PASS $Stage"
}

function Install([string]$Package,[string]$Destination) {
 $p=Start-Process $Package -ArgumentList @("/S","/D=$Destination") -PassThru -Wait
 if ($p.ExitCode -ne 0) {throw "Installation failed ($($p.ExitCode))"}
}
function Version([string]$Exe) {
 $env:QT_QPA_PLATFORM="offscreen"
 $v=(& $Exe --version | Out-String).Trim()
 if ($LASTEXITCODE -ne 0) {throw "Installed executable --version failed"}
 return $v
}
function Identity([string]$Exe) {
 if ((Version $Exe) -ne "kriv 0.8.0") {throw "Installed actual version mismatch"}
 $rev=(& $Exe --revision | Out-String).Trim()
 if ($LASTEXITCODE -ne 0 -or $rev -ne $expectedRevision) {throw "Installed actual revision mismatch"}
}
function Uninstall([string]$Destination) {
 Start-Process (Join-Path $Destination "Uninstall.exe") -ArgumentList "/S" -Wait
 $end=(Get-Date).AddSeconds(60)
 while ((Test-Path (Join-Path $Destination "kriv-qt.exe")) -and (Get-Date) -lt $end) {Start-Sleep -Milliseconds 250}
 if ((Test-Path (Join-Path $Destination "kriv-qt.exe")) -or (Test-Path $registry) -or (Test-Path $menu)) {throw "Uninstall incomplete"}
}
function MakeProject([string]$Source,[string]$Destination) {
 Copy-Item $Source $Destination
 Add-Content -LiteralPath $Destination -Value " "
 return (Get-FileHash $Destination -Algorithm SHA256).Hash
}
function Preserve([string]$Path,[string]$Hash) {
 if ((Get-FileHash $Path -Algorithm SHA256).Hash -ne $Hash) {throw "Project changed or removed"}
}
function OpenFromShortcut([string]$Destination,[string]$Project,[string]$Label) {
 $exe=Join-Path $Destination "kriv-qt.exe"
 if (!(Test-Path $menu)) {throw "Missing Start Menu entry"}
 $link=(New-Object -ComObject WScript.Shell).CreateShortcut($menu)
 if ($link.TargetPath -ne $exe) {throw "Start Menu target mismatch"}
 Remove-Item Env:QT_QPA_PLATFORM -ErrorAction SilentlyContinue
 # Start the exact registered entry point with a public bundled project, no source/build paths.
 Start-Process -FilePath $menu -ArgumentList ('"'+$Project+'"') | Out-Null
 $end=(Get-Date).AddSeconds(30)
 $p=$null
 while ((Get-Date) -lt $end) {
  $p=Get-Process -Name "kriv-qt" -ErrorAction SilentlyContinue | Where-Object {$_.Path -eq $exe} | Select-Object -First 1
  if ($p) {
   $p.Refresh()
   if ($p.MainWindowHandle -ne 0 -and $p.Responding) {break}
  }
  Start-Sleep -Milliseconds 300
 }
 if (!$p -or $p.HasExited -or $p.MainWindowHandle -eq 0 -or !$p.Responding) {
  if ($p -and !$p.HasExited -and $p.Path -eq $exe) {Stop-Process -Id $p.Id -Force}
  throw "Installed application did not present a responsive native window ($Label)"
 }
 Start-Sleep -Seconds 5
 $p.Refresh()
 if ($p.HasExited -or !$p.Responding) {throw "Native window exited or stopped responding after startup ($Label)"}
 $class=New-Object System.Text.StringBuilder 512
 [void][KrivWindowProbe]::GetClassName($p.MainWindowHandle,$class,512)
 $rect=New-Object KrivWindowProbe+Rect
 if (![KrivWindowProbe]::GetWindowRect($p.MainWindowHandle,[ref]$rect)) {throw "Cannot inspect native window bounds"}
 $visible=[KrivWindowProbe]::IsWindowVisible($p.MainWindowHandle)
 $modules=@($p.Modules | ForEach-Object {$_.ModuleName.ToLower()})
 if ($class.ToString() -notmatch "^Qt.*QWindow" -or !$visible -or ($rect.Right - $rect.Left) -lt 500 -or ($rect.Bottom - $rect.Top) -lt 300 -or $p.MainWindowTitle -notmatch "kriv" -or $modules -notcontains "qwindows.dll" -or $modules -contains "qoffscreen.dll") {
  Stop-Process -Id $p.Id -Force
  throw "Process did not expose the expected visible native Qt main window ($Label)"
 }
 $station=[KrivWindowProbe]::ObjectName([KrivWindowProbe]::GetProcessWindowStation())
 $desktop=[KrivWindowProbe]::ObjectName([KrivWindowProbe]::GetThreadDesktop([KrivWindowProbe]::GetCurrentThreadId()))
 $input=[KrivWindowProbe]::OpenInputDesktop(0,$false,1)
 $inputAvailable=$input -ne [IntPtr]::Zero
 if ($inputAvailable) {[void][KrivWindowProbe]::CloseDesktop($input)}
 $entry=@{via="registered Start Menu shortcut";title=$p.MainWindowTitle;native_window=$true;responding=$p.Responding;visible=$visible;class=$class.ToString();width=($rect.Right - $rect.Left);height=($rect.Bottom - $rect.Top);platform_plugin="qwindows.dll";offscreen_plugin_loaded=$false;platform_override_set=(Test-Path Env:QT_QPA_PLATFORM);window_station=$station;desktop=$desktop;input_desktop_accessible=$inputAvailable;interactive_desktop_accessible=($station -eq "WinSta0" -and $desktop -eq "Default" -and $inputAvailable);process_session=$p.SessionId;active_console_session=[KrivWindowProbe]::WTSGetActiveConsoleSessionId();physical_gpu_verified=$false}
 $probe[$Label+"_window"]=$entry
 Record "$Label native main window observed via Start Menu"

 $closed=$p.CloseMainWindow()
 if (!$p.WaitForExit(10000)) {Stop-Process -Id $p.Id -Force;$entry.forced_test_process_cleanup=$true}
 else {$entry.forced_test_process_cleanup=$false;$entry.exit_code=$p.ExitCode}
 $env:QT_QPA_PLATFORM="offscreen"
 return $entry
}
try {
$clean=Join-Path $root "fresh"
Install $Installer $clean
Identity (Join-Path $clean "kriv-qt.exe")
Record "fresh0.8 installation and installed identity"
$project=Join-Path $clean "owner-project.kriv"
$projectHash=MakeProject (Join-Path $clean "measured-room.kriv") $project
$freshWindow=OpenFromShortcut $clean $project "fresh"
Uninstall $clean
Preserve $project $projectHash
$upgrade=Join-Path $root "upgrade"
Install $PreviousInstaller $upgrade
$exe=Join-Path $upgrade "kriv-qt.exe"
$oldVersion=Version $exe
Record "0.7 fixture installed"
if ($oldVersion -ne "kriv 0.7.0") {throw "Installed fixture is not actually0.7.0"}
$legacy=Join-Path $root "legacy-project.kriv"
Copy-Item (Join-Path $upgrade "measured-room.kriv") $legacy
$legacyHash=(Get-FileHash $legacy -Algorithm SHA256).Hash
$owned=Join-Path $upgrade "owner-project.kriv"
$ownedHash=MakeProject $legacy $owned
$example=Join-Path $upgrade "living-room.kriv"
Add-Content -LiteralPath $example -Value " "
$exampleHash=(Get-FileHash $example -Algorithm SHA256).Hash
Install $Installer $upgrade
Identity $exe
Record "upgrade0.7 to0.8 installed identity"
Preserve $owned $ownedHash
Preserve $example $exampleHash
$upgradeWindow=OpenFromShortcut $upgrade $legacy "upgrade"
$copy=Join-Path $root "legacy-roundtrip.kriv"
& $exe --roundtrip-to $copy $legacy
if ($LASTEXITCODE -ne 0 -or !(Test-Path $copy)) {throw "Installed legacy document roundtrip failed"}
$before=Get-Content $legacy -Raw | ConvertFrom-Json
$after=Get-Content $copy -Raw | ConvertFrom-Json
if (@($before.objects).Count -ne @($after.objects).Count) {throw "Legacy object count changed"}
Install $Installer $upgrade
Preserve $owned $ownedHash
Preserve $example $exampleHash
Preserve $legacy $legacyHash
Uninstall $upgrade
Preserve $owned $ownedHash
Preserve $example $exampleHash
Preserve $legacy $legacyHash
$probe.upgrade_from=$oldVersion
$probe.legacy_roundtrip=$true
$probe.reinstall_preserves_projects=$true
$probe.fresh_uninstall_preserves_project=$true
$probe.upgrade_uninstall_preserves_projects=$true
$probe.f12_render_visual_correctness="not covered"
Record "project-preserving reinstall and both uninstalls"
if (!$freshWindow.interactive_desktop_accessible -or !$upgradeWindow.interactive_desktop_accessible) {
 $probe.status="blocked_noninteractive_desktop"
 $probe.blocker="Native windows exist, but the runner does not expose an accessible WinSta0 Default input desktop; ordinary interactive launch is not confirmed."
 $probe | ConvertTo-Json -Depth 10 | Set-Content -LiteralPath $Output -Encoding utf8
 throw $probe.blocker
}
$probe.status="passed"
Record "fresh and upgraded installed app opened native main windows on accessible Windows desktop"
} catch {
 if ($probe.status -eq "in_progress") {$probe.status="failed"}
 $probe.error=$_.Exception.Message
 $probe | ConvertTo-Json -Depth 10 | Set-Content -LiteralPath $Output -Encoding utf8
 throw
}
