# M2 kernels: boot the kernel benchmark disk (preset atl-m2k-<Tag>.uae, files Work:atk-*) in ONE WinUAE,
# requests (Work:atl-<Tag>-shot-<name>.req -> results\<Tag>\shot-<name>.png), wait for
# Work:atk-<Tag>-done.txt, close only that WinUAE (by PID), copy Work:atl-*-<Tag>.txt to results\<Tag>\.
#   powershell -File run-emu.ps1 -Tag k13 [-Timeout 1500]       (run it through spike/run.sh: flock)
# After the pattern of asm-lab/emu/run-emu.ps1.
param([Parameter(Mandatory)][string]$Tag, [Parameter(Mandatory)][string]$Out, [int]$Timeout = 2400)
$ErrorActionPreference = 'Stop'
$share  = 'J:\amiga\share'
$preset = "J:\amiga\presets\atl-m2k-$Tag.uae"
$out    = Join-Path (Join-Path $PSScriptRoot 'results') $Out
if (Test-Path $out) { Remove-Item -Recurse -Force $out }
New-Item -ItemType Directory -Force $out | Out-Null
Get-ChildItem "$share\atk-*-$Tag.txt", "$share\atk-$Tag-*" -ErrorAction SilentlyContinue | Remove-Item
Add-Type -AssemblyName System.Drawing
Add-Type @"
using System; using System.Runtime.InteropServices;
public class APWatk { [StructLayout(LayoutKind.Sequential)] public struct R { public int L, T, Rt, B; }
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out R r);
  [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr hdc, uint f); }
"@
function Shot($p, $name) {
  try {
    $p.Refresh(); $h = $p.MainWindowHandle; if ($h -eq [IntPtr]::Zero) { return }
    $r = New-Object APWatk+R; [APWatk]::GetWindowRect($h, [ref]$r) | Out-Null
    $bmp = New-Object System.Drawing.Bitmap ($r.Rt - $r.L), ($r.B - $r.T)
    $g = [System.Drawing.Graphics]::FromImage($bmp); $hdc = $g.GetHdc()
    [APWatk]::PrintWindow($h, $hdc, 2) | Out-Null; $g.ReleaseHdc($hdc)
    $bmp.Save((Join-Path $out "shot-$name.png")); $g.Dispose(); $bmp.Dispose()
  } catch { "shot failed: $_" }
}
$p = Start-Process 'J:\amiga\WinUAE\winuae64.exe' -ArgumentList '-f', "`"$preset`"" -PassThru
"started own WinUAE pid $($p.Id) with $preset at $(Get-Date -Format T)"
$done = "$share\atk-$Tag-done.txt"
$t0 = Get-Date; $last = 0
try {
  while (((Get-Date) - $t0).TotalSeconds -lt $Timeout -and -not (Test-Path $done) -and -not $p.HasExited) {
    foreach ($rq in (Get-ChildItem "$share\atk-$Tag-shot-*.req" -ErrorAction SilentlyContinue)) {
      $n = $rq.BaseName -replace "^atk-$Tag-shot-", ''
      Start-Sleep -Milliseconds 600; Shot $p $n; "shot $n at $([int]((Get-Date) - $t0).TotalSeconds) s"
      Remove-Item $rq.FullName -ErrorAction SilentlyContinue
    }
    $s = [int]((Get-Date) - $t0).TotalSeconds
    if ($s - $last -ge 60) { Shot $p ("t{0:D4}" -f $s); $last = $s }
    Start-Sleep -Milliseconds 400
  }
  $secs = [int]((Get-Date) - $t0).TotalSeconds
  if (Test-Path $done) { "done marker after $secs s" } else { "NO DONE MARKER after $secs s (hang, crash, Guru or no boot)" }
  Start-Sleep 1
  Shot $p "end"
} finally {
  if (-not $p.HasExited) {
    $p.CloseMainWindow() | Out-Null
    if (-not $p.WaitForExit(15000)) { "own WinUAE $($p.Id) did not close; stopping that PID"; Stop-Process -Id $p.Id }
  }
  "closed own WinUAE pid $($p.Id)"
}
Get-ChildItem "$share\atk-*-$Tag.txt" -ErrorAction SilentlyContinue | ForEach-Object { Copy-Item $_.FullName $out }
Get-ChildItem $out | ForEach-Object { "  $($_.Name) $($_.Length)" }
