param([Parameter(Mandatory=$true)][string]$Archive,[Parameter(Mandatory=$true)][string]$Output)
$ErrorActionPreference="Stop"
if ($env:GITHUB_ACTIONS -ne "true" -or $env:RUNNER_OS -ne "Windows" -or $env:RUNNER_ENVIRONMENT -ne "github-hosted") {throw "Disposable GitHub-hosted Windows only"}
$expectedRevision="2837d8e8a9a83f4ebb32481c3b5d3a9e88826241"
$expectedPortable="60294072641e248fba8639ad9192ffc3a327e5d07ca803dc1add18a24ffd91d8"
if ((Get-FileHash $Archive -Algorithm SHA256).Hash.ToLower() -ne $expectedPortable) {throw "Accepted ZIP hash mismatch"}
$root=Join-Path $env:RUNNER_TEMP ("kriv-portable-2837-"+[guid]::NewGuid().ToString("N"))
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
$probe=@{source=$expectedRevision;version="0.8.0";portable_sha256=$expectedPortable;status="in_progress";stages=@();physical_windows_hardware_tested=$false;signed=$false;frames_captured=$false}
function Record([string]$Stage) {
 $probe.stages+=@{stage=$Stage;utc=[DateTime]::UtcNow.ToString("o")}
 $probe | ConvertTo-Json -Depth 10 | Set-Content -LiteralPath $Output -Encoding utf8
 Write-Host "PASS $Stage"
}

function OpenPortable([string]$Destination,[string]$Project,[string]$Label) {
 $exe=Join-Path $Destination "kriv-qt.exe"
 Remove-Item Env:QT_QPA_PLATFORM -ErrorAction SilentlyContinue
 # Run the accepted portable executable with its public bundled project.
 Start-Process -FilePath $exe -WorkingDirectory $Destination -ArgumentList ('"'+$Project+'"') | Out-Null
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
 $entry=@{via="portable executable from accepted ZIP";title=$p.MainWindowTitle;native_window=$true;responding=$p.Responding;visible=$visible;class=$class.ToString();width=($rect.Right - $rect.Left);height=($rect.Bottom - $rect.Top);platform_plugin="qwindows.dll";offscreen_plugin_loaded=$false;platform_override_set=(Test-Path Env:QT_QPA_PLATFORM);window_station=$station;desktop=$desktop;input_desktop_accessible=$inputAvailable;interactive_desktop_accessible=($station -eq "WinSta0" -and $desktop -eq "Default" -and $inputAvailable);process_session=$p.SessionId;active_console_session=[KrivWindowProbe]::WTSGetActiveConsoleSessionId();physical_gpu_verified=$false}
 $probe[$Label+"_window"]=$entry
 Record "$Label native main window observed via portable executable"

 $closed=$p.CloseMainWindow()
 if (!$p.WaitForExit(10000)) {Stop-Process -Id $p.Id -Force;$entry.forced_test_process_cleanup=$true}
 else {$entry.forced_test_process_cleanup=$false;$entry.exit_code=$p.ExitCode}
 $env:QT_QPA_PLATFORM="offscreen"
 return $entry
}

try {
Expand-Archive -LiteralPath $Archive -DestinationPath $root
$app=Join-Path $root "kriv-0.8.0-windows-x64"
$exe=Join-Path $app "kriv-qt.exe"
if ((Get-Content (Join-Path $app "REVISION.txt") -Raw).Trim() -ne $expectedRevision) {throw "Portable source mismatch"}
if ((Get-Content (Join-Path $app "BUILD.txt"))[0].Trim() -ne "kriv 0.8.0") {throw "Portable build version mismatch"}
$env:QT_QPA_PLATFORM="offscreen"
$v=(& $exe --version | Out-String).Trim()
if ($LASTEXITCODE -ne 0 -or $v -ne "kriv 0.8.0") {throw "Portable actual version mismatch"}
$rev=(& $exe --revision | Out-String).Trim()
if ($LASTEXITCODE -ne 0 -or $rev -ne $expectedRevision) {throw "Portable actual revision mismatch"}
Record "accepted portable actual version and revision"
$native=OpenPortable $app (Join-Path $app "measured-room.kriv") "portable"
if (!$native.interactive_desktop_accessible) {
 $probe.status="blocked_noninteractive_desktop"
 throw "Native portable window exists, but runner does not expose accessible WinSta0 Default input desktop."
}
$probe.status="passed"
Record "portable executable opened native main window on accessible Windows desktop"
} catch {
 if ($probe.status -eq "in_progress") {$probe.status="failed"}
 $probe.error=$_.Exception.Message
 $probe | ConvertTo-Json -Depth 10 | Set-Content -LiteralPath $Output -Encoding utf8
 throw
}
