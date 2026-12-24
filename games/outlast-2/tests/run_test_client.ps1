<#
  Runs the isolated Outlast 2 test copy beside whatever the owner is doing, then prints the
  hook log. Exits 1 if the run failed. Precautions:
    - runs on its own invisible Windows desktop, so it cannot take focus, keys or the mouse
      from the owner's (a normal launch did take focus, NOTES 15.1). Judge runs by the log.
    - small, silent, at lower CPU priority, and stopped if it ever holds focus anyway
    - -NOHOMEDIR keeps the game's config out of Documents\My Games\Outlast2

  Saves: the DLL turns Steam cloud saves off or closes the game (NOTES 15.2).
#>
param(
  [int]$Seconds = 90,
  [int]$Width = 640,
  [int]$Height = 480,
  [string]$Map = '',        # e.g. Crash_Persistent; empty = main menu
  [string]$Install = (Join-Path $PSScriptRoot '..\..\..\local\installs\instance1'),
  [ValidateSet('', 'hop', 'puppet')][string]$Test = '',   # in-game test, see TestStep in dinput8proxy.c
  [switch]$KeepRunning
)
$ErrorActionPreference = 'Stop'
Add-Type @"
using System;
using System.Runtime.InteropServices;
public static class Win {
  [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)] struct StartupInfo {
    public int cb; public string reserved, desktop, title;
    public int x, y, xSize, ySize, xChars, yChars, fill, flags; public short show, cbReserved2;
    public IntPtr reserved2, stdIn, stdOut, stdErr; }
  [StructLayout(LayoutKind.Sequential)] struct ProcessInfo { public IntPtr process, thread; public int pid, tid; }
  [DllImport("user32.dll", CharSet = CharSet.Unicode, SetLastError = true)] static extern IntPtr CreateDesktop(string name, IntPtr device, IntPtr mode, int flags, uint access, IntPtr security);
  [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)] static extern bool CreateProcess(string app, System.Text.StringBuilder cmd, IntPtr pa, IntPtr ta, bool inherit, uint flags, IntPtr env, string dir, ref StartupInfo si, out ProcessInfo pi);
  [DllImport("kernel32.dll")] static extern bool CloseHandle(IntPtr h);
  [DllImport("user32.dll")] static extern IntPtr GetForegroundWindow();
  [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
  public static uint ForegroundPid() { uint pid; GetWindowThreadProcessId(GetForegroundWindow(), out pid); return pid; }
  public static int StartHidden(string exe, string args, string dir) {
    // The desktop handle stays open until this script ends; the game then keeps it alive.
    if (CreateDesktop("coop_test", IntPtr.Zero, IntPtr.Zero, 0, 0x10000000, IntPtr.Zero) == IntPtr.Zero) throw new System.ComponentModel.Win32Exception();
    var si = new StartupInfo(); si.cb = Marshal.SizeOf(si); si.desktop = "WinSta0\\coop_test";
    ProcessInfo pi;
    var cmd = new System.Text.StringBuilder("\"" + exe + "\" " + args);
    if (!CreateProcess(exe, cmd, IntPtr.Zero, IntPtr.Zero, false, 0x4000 /* below normal priority */, IntPtr.Zero, dir, ref si, out pi)) throw new System.ComponentModel.Win32Exception();
    CloseHandle(pi.process); CloseHandle(pi.thread);
    return pi.pid;
  }
}
"@
$dir = Join-Path (Resolve-Path $Install) 'Binaries\Win64'
$exe = Join-Path $dir 'Outlast2.exe'
$log = Join-Path $dir 'outlast2_coop.log'
if (-not (Test-Path $exe)) { throw "test install not found: $exe" }

# A running copy locks the DLL and the log.
if (Get-Process Outlast2 -ErrorAction SilentlyContinue) { throw 'Outlast 2 is already running; close it first.' }
$gameLog = Join-Path $dir '..\..\OLGame\Logs\Launch.log'
$log, $gameLog | Where-Object { Test-Path $_ } | Remove-Item

# The map must come first: UE3 reads the first argument as the map to load.
$gameArgs = @($Map | Where-Object { $_ }) + @('-windowed', "-ResX=$Width", "-ResY=$Height", '-NOHOMEDIR', '-nosound', '-nosplash')
$failure = $null
$env:COOP_TEST_RUN = '1'   # the DLL caps the frame rate at 30
$env:COOP_TEST = $Test
$p = Get-Process -Id ([Win]::StartHidden($exe, ($gameArgs -join ' '), $dir))
try {
  $null = $p.Handle   # without this, ExitCode is empty after an early exit
  $end = (Get-Date).AddSeconds($Seconds)
  while ((Get-Date) -lt $end) {
    if ($p.WaitForExit(500)) { $failure = "game exited early, code $($p.ExitCode)"; break }
    if ([Win]::ForegroundPid() -eq $p.Id) { $failure = 'game took focus; stopped it'; break }
  }
  if (-not $failure) {
    $p.Refresh()
    Write-Output ('ran {0}s without taking focus, cpu={1:n0}s' -f $Seconds, $p.TotalProcessorTime.TotalSeconds)
  }
} finally {
  if (-not $p.HasExited -and ($failure -or -not $KeepRunning)) { Stop-Process -Id $p.Id -Force; [void]$p.WaitForExit(10000) }
}
# After a crash the process can linger with its error handler, so ask the game's own log.
if ((Test-Path $gameLog) -and (Select-String -Path $gameLog -Pattern 'Critical error' -Quiet)) { $failure = 'game crashed, see OLGame\Logs\Launch.log' }
if (Test-Path $log) { Write-Output '--- hook log ---'; Get-Content $log }
elseif (-not $failure) { $failure = 'the hook wrote no log' }
if ($failure) { Write-Output "FAILED: $failure"; exit 1 }
