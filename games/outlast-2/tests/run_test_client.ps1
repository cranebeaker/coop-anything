<#
  Runs the isolated Outlast 2 test copy beside whatever the owner is doing, then prints the
  hook log. Exits 1 if the run failed. Precautions:
    - windowed, small, silent, on a non-primary monitor, at lower CPU priority
    - watches the foreground window all run long and stops the game if it takes focus
    - -NOHOMEDIR keeps the game's config out of Documents\My Games\Outlast2

  shortcut: -NOHOMEDIR does not cover .sav files, which go through Steam cloud storage when
  the Steam API is loaded (NOTES 15.2). Settle that before using -Map.
#>
param(
  [int]$Seconds = 90,
  [int]$Width = 640,
  [int]$Height = 480,
  [string]$Map = '',        # e.g. Crash_Persistent; empty = main menu
  [string]$Install = (Join-Path $PSScriptRoot '..\..\..\local\installs\instance1'),
  [switch]$KeepRunning
)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Windows.Forms
Add-Type @"
using System;
using System.Runtime.InteropServices;
public static class Win {
  [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr h, IntPtr after, int x, int y, int cx, int cy, uint flags);
  [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr h, int cmd);
  [DllImport("user32.dll")] static extern IntPtr GetForegroundWindow();
  [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
  public static uint ForegroundPid() { uint pid; GetWindowThreadProcessId(GetForegroundWindow(), out pid); return pid; }
}
"@
$dir = Join-Path (Resolve-Path $Install) 'Binaries\Win64'
$exe = Join-Path $dir 'Outlast2.exe'
$log = Join-Path $dir 'outlast2_coop.log'
if (-not (Test-Path $exe)) { throw "test install not found: $exe" }

# A second copy finds the first one's window and pulls it to the front.
if (Get-Process Outlast2 -ErrorAction SilentlyContinue) { throw 'Outlast 2 is already running; close it first.' }
$screen = [System.Windows.Forms.Screen]::AllScreens | Where-Object { -not $_.Primary } | Select-Object -First 1
if (-not $screen) { throw 'No second monitor found.' }
if (Test-Path $log) { Remove-Item $log }

# The map must come first: UE3 reads the first argument as the map to load.
$gameArgs = @($Map | Where-Object { $_ }) + @('-windowed', "-ResX=$Width", "-ResY=$Height", '-NOHOMEDIR', '-nosound', '-nosplash')
$failure = $null
$parked = [IntPtr]::Zero
$p = Start-Process -FilePath $exe -WorkingDirectory $dir -ArgumentList $gameArgs -PassThru -WindowStyle Minimized
try {
  $null = $p.Handle   # without this, ExitCode is empty after an early exit
  $p.PriorityClass = 'BelowNormal'
  $end = (Get-Date).AddSeconds($Seconds)
  while ((Get-Date) -lt $end) {
    if ($p.WaitForExit(500)) { $failure = "game exited early, code $($p.ExitCode)"; break }
    $p.Refresh()
    if ([Win]::ForegroundPid() -eq $p.Id) { $failure = 'game took focus; stopped it'; break }
    $h = $p.MainWindowHandle
    if ($h -ne [IntPtr]::Zero) {
      if ($h -ne $parked) { [void][Win]::ShowWindow($h, 4); $parked = $h }   # SW_SHOWNOACTIVATE
      # HWND_BOTTOM + SWP_NOACTIVATE, repeated because the game moves its own window.
      [void][Win]::SetWindowPos($h, [IntPtr]1, $screen.Bounds.X + 40, $screen.Bounds.Y + 40, $Width, $Height, 0x10)
    }
  }
  if (-not $failure) {
    Write-Output ('ran {0}s without taking focus, cpu={1:n0}s' -f $Seconds, $p.TotalProcessorTime.TotalSeconds)
    if ($parked -eq [IntPtr]::Zero) { Write-Output 'warning: no game window was ever found' }
  }
} finally {
  if (-not $p.HasExited -and ($failure -or -not $KeepRunning)) { Stop-Process -Id $p.Id -Force }
}
if (Test-Path $log) { Write-Output '--- hook log ---'; Get-Content $log }
elseif (-not $failure) { $failure = 'the hook wrote no log' }
if ($failure) { Write-Output "FAILED: $failure"; exit 1 }
