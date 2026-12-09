# Start one WinUAE instance on a config, take a PrintWindow screenshot of it every -Every seconds (the window may be
# covered, nothing steals focus), wait until the guest writes the "done" file or the timeout, then stop THAT instance
# (by process id: other sessions have their own WinUAE running). Used for the Workbench icon tests and the screenshot.
param([Parameter(Mandatory)][string]$Config, [Parameter(Mandatory)][string]$Done, [Parameter(Mandatory)][string]$OutDir,
      [int]$Timeout = 300, [int]$Every = 5, [int]$First = 20)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
Add-Type @"
using System; using System.Runtime.InteropServices;
public class WS { [StructLayout(LayoutKind.Sequential)] public struct R { public int L, T, Rt, B; }
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out R r);
  [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr hdc, uint f);
  [DllImport("user32.dll")] public static extern bool SetProcessDPIAware(); }
"@
[WS]::SetProcessDPIAware() | Out-Null
New-Item -ItemType Directory -Force $OutDir | Out-Null
Remove-Item "$OutDir\shot-*.png" -ErrorAction SilentlyContinue
$r = Invoke-CimMethod Win32_Process Create -Arguments @{
    CommandLine = "`"J:\amiga\WinUAE\winuae64.exe`" -f `"$Config`""; CurrentDirectory = 'J:\amiga\WinUAE' }
$procId = $r.ProcessId
"started WinUAE pid $procId"
$finished = $false
$n = 0
try {
    $start = Get-Date
    $deadline = $start.AddSeconds($Timeout)
    Start-Sleep $First
    while ((Get-Date) -lt $deadline) {
        $p = Get-Process -Id $procId -ErrorAction SilentlyContinue
        if (-not $p) { break }
        if ($p.MainWindowHandle -ne [IntPtr]::Zero) {
            $rc = New-Object WS+R; [WS]::GetWindowRect($p.MainWindowHandle, [ref]$rc) | Out-Null
            $w = $rc.Rt - $rc.L; $h = $rc.B - $rc.T
            if ($w -gt 100 -and $h -gt 100) {
                $bmp = New-Object System.Drawing.Bitmap $w, $h
                $g = [System.Drawing.Graphics]::FromImage($bmp); $hdc = $g.GetHdc()
                [WS]::PrintWindow($p.MainWindowHandle, $hdc, 2) | Out-Null
                $g.ReleaseHdc($hdc)
                $n++
                $bmp.Save(("{0}\shot-{1:000}-{2:000}.png" -f $OutDir, $n, [int]((Get-Date) - $start).TotalSeconds))
                $g.Dispose(); $bmp.Dispose()
            }
        }
        if ((Test-Path $Done) -and ((Get-Content $Done -Raw) -match 'done')) { $finished = $true; break }
        Start-Sleep $Every
    }
    Start-Sleep 2
} finally {
    $p = Get-Process -Id $procId -ErrorAction SilentlyContinue
    if ($p) { Stop-Process -Id $procId -Force; $p.WaitForExit(10000) | Out-Null; "stopped pid $procId" }
}
"$n screenshots in $OutDir"
if ($finished) { exit 0 } else { "timeout or emulator ended before the done file"; exit 3 }
