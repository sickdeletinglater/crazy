param(
  [string]$Out = "build/try.png",
  [int]$Wait = 2,
  [int]$ClickX = -1,
  [int]$ClickY = -1,
  [int]$ClickX2 = -1,
  [int]$ClickY2 = -1,
  [int]$ClickWait = 2,
  [int]$DragFromX = -1,
  [int]$DragFromY = -1,
  [int]$DragToX = -1,
  [int]$DragToY = -1,
  [switch]$HideShow,
  [switch]$CloseWindow,
  [switch]$Report
)

Add-Type -AssemblyName System.Drawing
Add-Type @"
using System;
using System.Runtime.InteropServices;
public class TryWin {
  [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr dc, uint flags);
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
  [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint msg, IntPtr wp, IntPtr lp);
  [StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left, Top, Right, Bottom; }
}
"@

$exe = (Resolve-Path (Join-Path $PSScriptRoot "..\build\crazy.exe")).Path
$proc = Start-Process -FilePath $exe -PassThru
Start-Sleep -Seconds $Wait
$proc.Refresh()
$h = $proc.MainWindowHandle
if ($h -eq [IntPtr]::Zero) {
  $h = (Get-Process -Id $proc.Id).MainWindowHandle
}
if ($h -eq [IntPtr]::Zero) {
  Write-Output "no main window"
  Stop-Process -Id $proc.Id -Force -ErrorAction SilentlyContinue
  exit 1
}
[TryWin]::SetForegroundWindow($h) | Out-Null
Start-Sleep -Milliseconds 300

if ($ClickX -ge 0) {
  $lp = [IntPtr](($ClickY -shl 16) -bor ($ClickX -band 0xFFFF))
  [TryWin]::PostMessage($h, 0x0201, [IntPtr]1, $lp) | Out-Null
  Start-Sleep -Milliseconds 120
  [TryWin]::PostMessage($h, 0x0202, [IntPtr]0, $lp) | Out-Null
  Start-Sleep -Seconds $ClickWait
}

if ($ClickX2 -ge 0) {
  $lp2 = [IntPtr](($ClickY2 -shl 16) -bor ($ClickX2 -band 0xFFFF))
  [TryWin]::PostMessage($h, 0x0201, [IntPtr]1, $lp2) | Out-Null
  Start-Sleep -Milliseconds 120
  [TryWin]::PostMessage($h, 0x0202, [IntPtr]0, $lp2) | Out-Null
  Start-Sleep -Seconds 2
}

if ($DragFromX -ge 0) {
  $lp = [IntPtr](($DragFromY -shl 16) -bor ($DragFromX -band 0xFFFF))
  [TryWin]::PostMessage($h, 0x0201, [IntPtr]1, $lp) | Out-Null
  Start-Sleep -Milliseconds 100
  $steps = 8
  for ($i = 1; $i -le $steps; $i++) {
    $mx = [int]($DragFromX + ($DragToX - $DragFromX) * $i / $steps)
    $my = [int]($DragFromY + ($DragToY - $DragFromY) * $i / $steps)
    $mlp = [IntPtr](($my -shl 16) -bor ($mx -band 0xFFFF))
    [TryWin]::PostMessage($h, 0x0200, [IntPtr]1, $mlp) | Out-Null
    Start-Sleep -Milliseconds 40
  }
  $elp = [IntPtr](($DragToY -shl 16) -bor ($DragToX -band 0xFFFF))
  [TryWin]::PostMessage($h, 0x0202, [IntPtr]0, $elp) | Out-Null
  Start-Sleep -Seconds 1
}

if ($HideShow) {
  [TryWin]::PostMessage($h, 0x0010, [IntPtr]0, [IntPtr]0) | Out-Null
  Start-Sleep -Seconds 2
  $state = "hidden"
  [TryWin]::PostMessage($h, 0x8003, [IntPtr]0, [IntPtr]0) | Out-Null
  Start-Sleep -Seconds 2
  Write-Output "hide/show round trip done ($state then WM_APP+3)"
}

if ($CloseWindow) {
  [TryWin]::PostMessage($h, 0x0010, [IntPtr]0, [IntPtr]0) | Out-Null
  Start-Sleep -Seconds 2
  $alive = -not $proc.HasExited
  Write-Output "after WM_CLOSE: process alive=$alive"
}

$r = New-Object TryWin+RECT
[TryWin]::GetWindowRect($h, [ref]$r) | Out-Null
$w = $r.Right - $r.Left
$hh = $r.Bottom - $r.Top
if ($w -gt 0 -and $hh -gt 0) {
  $bmp = New-Object System.Drawing.Bitmap $w, $hh
  $g = [System.Drawing.Graphics]::FromImage($bmp)
  $dc = $g.GetHdc()
  [TryWin]::PrintWindow($h, $dc, 2) | Out-Null
  $g.ReleaseHdc($dc)
  $g.Dispose()
  $path = Join-Path (Get-Location) $Out
  $bmp.Save($path, [System.Drawing.Imaging.ImageFormat]::Png)
  $bmp.Dispose()
  Write-Output "saved $path ($w x $hh)"
}

if ($Report) {
  $proc.Refresh()
  if (-not $proc.HasExited) {
    Write-Output ("working_set_mb={0:N1} private_mb={1:N1} handles={2} threads={3}" -f `
      ($proc.WorkingSet64 / 1MB), ($proc.PrivateMemorySize64 / 1MB), $proc.HandleCount, $proc.Threads.Count)
  }
}

Stop-Process -Id $proc.Id -Force -ErrorAction SilentlyContinue
