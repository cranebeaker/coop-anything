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
  [ValidateSet('', 'hop', 'puppet', 'door', 'pair', 'life', 'anims', 'revive', 'hunted', 'revlag', 'revgone', 'world', 'wdeath', 'wwipe', 'wback', 'saves', 'menustart', 'mainmenu', 'enemy', 'enemymap', 'menu', 'menupair')][string]$Test = '',   # in-game test, see TestStep in dinput8proxy.c
  [switch]$KeepRunning,
  [switch]$Pair,            # run a host and a client together, from two install folders
  [string]$SecondInstall = (Join-Path $PSScriptRoot '..\..\..\local\installs\instance2'),
  [string[]]$MoreInstalls = @(),   # with -Pair: further guests, one install folder each (make_second_install.ps1 -To makes them)
  [int]$Port = 27777,
  [int]$ClientPort = $Port, # where every client connects (each sends from a free port of its own); tools/chaos can sit between the two
  [int]$StopTimeoutMs = 10000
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
  [StructLayout(LayoutKind.Sequential)] struct Rect { public int left, top, right, bottom; }
  [DllImport("user32.dll")] static extern bool GetClipCursor(out Rect r);
  [DllImport("user32.dll")] static extern bool ClipCursor(IntPtr none);
  [DllImport("user32.dll")] static extern int GetSystemMetrics(int i);
  // Is the mouse locked to less than the whole desktop? A lock to a single spot is not the game's
  // (it locks to its window): the owner is dragging in an editor that holds the mouse still.
  public static bool MouseLocked() {
    Rect r; if (!GetClipCursor(out r) || r.right - r.left < 100) return false;
    return r.right - r.left < GetSystemMetrics(78) || r.bottom - r.top < GetSystemMetrics(79); }
  public static void FreeMouse() { ClipCursor(IntPtr.Zero); }
  // Kills the games if this script is killed: `finally` does not run then.
  [DllImport("kernel32.dll", CharSet = CharSet.Unicode)] static extern IntPtr CreateJobObject(IntPtr sec, string name);
  [DllImport("kernel32.dll", SetLastError = true)] static extern bool SetInformationJobObject(IntPtr job, int cls, byte[] info, int len);
  [DllImport("kernel32.dll", SetLastError = true)] static extern bool AssignProcessToJobObject(IntPtr job, IntPtr process);
  static IntPtr job;
  public static void DieWithScript(IntPtr process) {
    if (job == IntPtr.Zero) {
      job = CreateJobObject(IntPtr.Zero, null);
      var info = new byte[144];   // JOBOBJECT_EXTENDED_LIMIT_INFORMATION, x64
      BitConverter.GetBytes(0x2000).CopyTo(info, 16);   // LimitFlags = KILL_ON_JOB_CLOSE
      if (!SetInformationJobObject(job, 9, info, info.Length)) throw new System.ComponentModel.Win32Exception();
    }
    if (!AssignProcessToJobObject(job, process)) throw new System.ComponentModel.Win32Exception();
  }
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
# One entry per copy to run. The networking code reads COOP_ROLE, COOP_ADDRESS and COOP_PORT.
$copies = @(@{ role = ''; install = $Install })
if ($Pair) { $copies = @(@{ role = 'host'; install = $Install }, @{ role = 'client'; install = $SecondInstall }) }
$more = @($MoreInstalls -split ',' | Where-Object { $_ })   # powershell -File hands a,b over as one string
if ($more -and -not $Pair) { throw '-MoreInstalls needs -Pair' }
foreach ($m in $more) { $copies += @{ role = 'client'; side = "client$($copies.Count)"; install = $m } }   # client2, client3
$others = [Math]::Max(1, $copies.Count - 1)
foreach ($c in $copies) {
  if (-not $c.side) { $c.side = $c.role }
  $c.name = if ($c.side) { $c.side } else { 'game' }
  $c.dir = Join-Path $c.install 'Binaries\Win64'
  $c.exe = Join-Path $c.dir 'Outlast2.exe'
  if (-not (Test-Path $c.exe)) { throw "test install not found: $($c.exe) (make_second_install.ps1 makes the others)" }
  $c.dir = (Resolve-Path $c.dir).Path
  $c.exe = Join-Path $c.dir 'Outlast2.exe'
  $c.log = Join-Path $c.dir 'outlast2_coop.log'
  $c.gameLog = Join-Path $c.dir '..\..\OLGame\Logs\Launch.log'
}
# Two copies in one folder would share the logs, config, profile and saves.
if (@($copies | ForEach-Object { $_.dir } | Sort-Object -Unique).Count -lt $copies.Count) { throw 'the copies need separate install folders' }

# A running copy locks the DLL and the log.
# Test runs in other install folders beside these may go on at the same time, with another -Port; the owner's own game may not.
$tests = Split-Path (Resolve-Path $Install).Path
foreach ($other in @(Get-Process Outlast2 -ErrorAction SilentlyContinue)) {
  if (-not $other.Path -or -not $other.Path.StartsWith("$tests\") -or ($copies | Where-Object { $_.exe -eq $other.Path })) { throw "Outlast 2 is already running (process $($other.Id)); close it first." }
}
$copies | Select-Object -Skip 1 | ForEach-Object { Copy-Item (Join-Path $copies[0].dir 'dinput8.dll') $_.dir -Force }   # the build deploys to the first only
foreach ($c in $copies) {   # without the mod the game would run on the owner's own saves and mouse; an antivirus can take it at any time
  try { [IO.File]::OpenRead((Join-Path $c.dir 'dinput8.dll')).Close() } catch { throw "the mod is missing or blocked in $($c.dir): $($_.Exception.InnerException.Message)" }
}
if ($Test -in 'menu', 'menupair', 'menustart') { $copies | ForEach-Object { Join-Path $_.dir 'outlast2_coop.ini' } | Where-Object { Test-Path $_ } | Remove-Item }   # the last run's, it would replace the settings below
$copies | ForEach-Object { $_.log, $_.gameLog } | Where-Object { Test-Path $_ } | Remove-Item

# The map must come first: UE3 reads the first argument as the map to load.
$gameArgs = @($Map | Where-Object { $_ }) + @('-windowed', "-ResX=$Width", "-ResY=$Height", '-NOHOMEDIR', '-nosound', '-nosplash', '-FORCELOGFLUSH')   # the last one: the game's log is complete even when stopped
$testPassed = @{ hop = 'hop: velocity set'; puppet = 'spawn returned 0x0*[1-9A-F]'; door = 'door test started'; pair = 'pair passed'; life = 'life passed'; enemy = 'enemy done: ignored first=1 chased=1 hits=[1-9]\d* .* drifted=0 hits by the copy=0 blocked=[1-9]\d* bad states refused=2 of 2 hidden while not listed=1 repeated moves=2 of 2|enemy pair (host|client) done'; enemymap = 'enemy map (host|client) done'; anims = 'anims: (all steps shown|two copies)'; revive = 'revive done, failures=0$'; hunted = 'revive done, failures=0$'; revlag = 'revive done, failures=0$'; revgone = 'revive done, failures=0$'; world = 'world passed'; wdeath = 'wdeath passed'; wwipe = 'wwipe passed'; wback = 'wback passed'; saves = 'saves done'; mainmenu = 'mainmenu passed'; menu = 'menu done'; menupair = 'menupair passed'; menustart = 'menustart passed' }   # log line that proves each -Test
$failures = @()
$env:COOP_TEST_RUN = '1'   # the DLL caps the frame rate at 30 and keeps the window size above
$env:COOP_TEST = $Test
$lockedBefore = [Win]::MouseLocked()   # by the owner's own game
$locked = 0   # checks in a row that found it locked
try {
  foreach ($c in $copies) {
    $env:COOP_ROLE = if ($Test -notin 'menupair', 'menustart') { $c.role } else { '' }   # there the CO-OP menu gives it
    $env:COOP_TEST_SIDE = $c.side   # host, client, client2...; slot numbers go by who connects first
    $env:COOP_TEST_PLAYERS = "$($copies.Count)"   # so that a test can wait for everyone
    $env:COOP_PASSWORD = if ($Test -in 'menupair', 'menustart') { 'menupair1' } else { '' }
    $env:COOP_ADDRESS = if ($Pair) { '127.0.0.1' } else { '' }
    $env:COOP_PORT = if ($Pair) { if ($c.role -eq 'client') { "$ClientPort" } else { "$Port" } } elseif ($Test -eq 'menu') { "$Port" } else { '' }
    $c.p = Get-Process -Id ([Win]::StartHidden($c.exe, ($gameArgs -join ' '), $c.dir))
    $null = $c.p.Handle   # without this, ExitCode is empty after an early exit
    if (-not $KeepRunning) { [Win]::DieWithScript($c.p.Handle) }
  }
  $end = (Get-Date).AddSeconds($Seconds)
  while (-not $failures -and (Get-Date) -lt $end) {
    if ($Test -in 'menu', 'mainmenu', 'menupair', 'menustart' -and -not @($copies | Where-Object { -not ((Test-Path $_.log) -and (Select-String $testPassed[$Test] $_.log -Quiet)) })) { break }   # nothing left to see
    Start-Sleep -Milliseconds 100
    $locked = if ([Win]::MouseLocked()) { $locked + 1 } else { 0 }
    if (-not $lockedBefore -and $locked -ge 2) { [Win]::FreeMouse(); $failures += 'the mouse was locked; freed it and stopped' }
    $front = [Win]::ForegroundPid()
    foreach ($c in $copies) {
      if ($c.p.HasExited) {
        # the life test ends with its client quitting by itself, after it has passed
        $quit = $Test -eq 'life' -and $c.role -eq 'client' -and $c.p.ExitCode -eq 0 -and (Select-String 'life passed' $c.log -Quiet) -and (Select-String 'left, the game is closing' $c.log -Quiet)
        if (-not $quit) { $failures += "$($c.name) exited early, code $($c.p.ExitCode)" }
      }
      elseif ($front -eq $c.p.Id) { $failures += "$($c.name) took focus; stopped it" }
    }
  }
  foreach ($c in $copies) {
    if ($Test -eq 'life' -and $c.role -eq 'client' -and -not $c.p.HasExited) { $failures += "$($c.name): did not finish quitting" }
    if (-not $c.p.HasExited) {
      $c.p.Refresh()
      Write-Output ('{0} still running, never took focus, cpu={1:n0}s' -f $c.name, $c.p.TotalProcessorTime.TotalSeconds)
    }
    # After a crash the process can linger with its error handler, so ask the game's own log.
    if ((Test-Path $c.gameLog) -and (Get-Content $c.gameLog | Select-String 'Critical error' -Quiet)) { $failures += "$($c.name) crashed, see $($c.gameLog)" }
    if (-not (Test-Path $c.log)) { $failures += "$($c.name): the hook wrote no log"; continue }
    $lines = @(Get-Content $c.log)
    Write-Output "--- $($c.name) hook log ---"
    $lines
    if ($lines -match 'ERROR\]') { $failures += "$($c.name): the hook reported an error" }
    $seen = @($lines | Select-String 'player (\d) here, puppet spawned' | ForEach-Object { $_.Matches[0].Groups[1].Value } | Sort-Object -Unique).Count
    if ($Pair -and $seen -lt $others) { $failures += "$($c.name): saw $seen of $others other players" }
    $ownDoing = [int]@{ 'life client' = 1; 'revgone client' = 1; 'world client' = 2; 'enemy host' = 1; 'wback client' = 2; 'wwipe client' = [int]($others -gt 1); 'saves ' = 2; 'saves host' = 2; 'saves client' = 2 }["$Test $($c.role)"] * $others   # puppets these tests destroy themselves, a map load takes everyone's
    if (($Test -notin 'revgone', 'menupair' -and $lines -match 'lost the host') -or $lines -match 'session is full' -or @($lines -match 'destroyed by the game').Count -gt $ownDoing) { $failures += "$($c.name): the connection or the puppet broke" }
    if ($Test -and -not ($lines -match $testPassed[$Test])) { $failures += "$($c.name): the $Test test did not run or did not work" }
  }
  $ok = -not $failures
} finally {
  if (-not ($ok -and $KeepRunning)) {
    foreach ($c in $copies) {
      if (-not $c.p -or $c.p.HasExited) { continue }
      Stop-Process -Id $c.p.Id -Force -ErrorAction Continue   # one that won't stop must not keep the other alive
      if (-not $c.p.WaitForExit($StopTimeoutMs)) { $failures += "$($c.name) did not stop, process id $($c.p.Id)" }
    }
  }
  if (-not $lockedBefore -and [Win]::MouseLocked()) { [Win]::FreeMouse() }
  'COOP_TEST_RUN', 'COOP_TEST', 'COOP_ROLE', 'COOP_ADDRESS', 'COOP_PORT', 'COOP_PASSWORD', 'COOP_TEST_SIDE', 'COOP_TEST_PLAYERS' | ForEach-Object { Set-Item "env:$_" $null }
}
if ($failures) { $failures | ForEach-Object { Write-Output "FAILED: $_" }; exit 1 }
