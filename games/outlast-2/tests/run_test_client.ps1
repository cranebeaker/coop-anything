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
  [ValidateSet('', 'hop', 'puppet', 'door', 'pair', 'life', 'anims', 'revive', 'hunted', 'revlag', 'revgone', 'world', 'wdeath', 'wwipe', 'wback', 'saves', 'menustart', 'mainmenu', 'enemy', 'enemymap', 'menu', 'menupair', 'menuadmin', 'scene', 'admin')][string]$Test = '',   # in-game test, see TestStep in dinput8proxy.c
  [string]$Scene = '',      # with -Test scene: this entry of kScenes (8 hex digits); where it is, and the -Map if none is given, come from scenes.tsv. Exit 2 = its level did not load
  [switch]$StartNow,        # with -Scene: the host starts it by command while the guests are still far away
  [switch]$HolderLeaves,    # with -Scene: the host is put 50 m away once the scene is held, before the guests come
  [switch]$Paused,          # with -Scene (a PULL or OWN one): the guests are in the pause menu as it starts, until the host has been in it for 10 s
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
if ($Scene) {
  if ($Test -ne 'scene' -or $Scene -notmatch '^[0-9A-Fa-f]{8}$') { throw '-Scene takes 8 hex digits and needs -Test scene' }
  $row = Import-Csv (Join-Path $PSScriptRoot 'scenes.tsv') -Delimiter "`t" | Where-Object { $_.at -eq $Scene }
  if (-not $row) { throw "scenes.tsv has no $Scene" }
  if (-not $Map) { $Map = $row.map -replace '^[^#]+', 'Crash_Persistent' }   # the game loads the checkpoint's chapter into it; started from their own map, some have no place to stand yet
}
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

# Never beside a game with an anti-cheat: it may take these modified copies for a cheat and act against the owner's account.
function Get-ProtectedGame {
  (Get-Process VALORANT*, vgc, EasyAntiCheat*, BEService*, FortniteClient*, cs2, faceit* -ErrorAction SilentlyContinue | Select-Object -First 1).Name
}
if ($protected = Get-ProtectedGame) { throw "$protected is running; not starting test copies beside it." }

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
$testPassed = @{ hop = 'hop: velocity set'; puppet = 'spawn returned 0x0*[1-9A-F]'; door = 'door test started'; pair = 'pair passed'; life = 'life passed'; enemy = 'enemy done: ignored first=1 chased=1 hits=[1-9]\d* .* drifted=0 hits by the copy=0 blocked=[1-9]\d* bad states refused=2 of 2 hidden while not listed=1 repeated moves=2 of 2|enemy pair (host|client) done'; enemymap = 'enemy map (host|client) done'; anims = 'anims: (all steps shown|pair passed)'; revive = 'revive done, failures=0$'; hunted = 'revive done, failures=0$'; revlag = 'revive done, failures=0$'; revgone = 'revive done, failures=0$'; world = 'world passed'; wdeath = 'wdeath passed'; wwipe = 'wwipe passed'; wback = 'wback passed'; saves = 'saves done'; mainmenu = 'mainmenu passed'; menu = 'menu done'; menupair = 'menupair passed'; menuadmin = 'menuadmin passed'; menustart = 'menustart passed'; scene = 'scene passed'; admin = 'admin passed' }   # log line that proves each -Test
$failures = @()
$env:COOP_TEST_RUN = '1'   # the DLL caps the frame rate at 30 and keeps the window size above
$env:COOP_TEST = $Test
$env:COOP_TEST_SCENE = if ($Scene) { "$Scene $($row.x) $($row.y) $($row.z)$(if ($StartNow) { ' now' } elseif ($HolderLeaves) { ' leaves' } elseif ($Paused) { ' paused' })" } else { '' }
$sceneAway = 'scene not loaded here'
$sceneOver = "$($testPassed.scene)|scene failed"
$notLoaded = $false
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
    if ($Test -in 'menu', 'mainmenu', 'menupair', 'menustart', 'menuadmin' -and -not @($copies | Where-Object { -not ((Test-Path $_.log) -and (Select-String $testPassed[$Test] $_.log -Quiet)) })) { break }   # nothing left to see
    if ($Test -eq 'scene' -and (Test-Path $copies[0].log)) {
      if (Select-String $sceneAway $copies[0].log -Quiet) { $notLoaded = $true; break }
      if (-not @($copies | Where-Object { -not ((Test-Path $_.log) -and (Select-String $sceneOver $_.log -Quiet)) })) { break }
      if ($copies | Where-Object { (Test-Path $_.gameLog) -and (Select-String 'Critical error' $_.gameLog -Quiet) }) { break }   # a crashed copy may not exit; reported below
    }
    Start-Sleep -Milliseconds 100
    if ($protected = Get-ProtectedGame) { $failures += "stopped: $protected is running" }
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
    $ownDoing = [int]@{ 'life client' = 1; 'menustart host' = 1; 'revgone client' = 1; 'world client' = 2; 'enemy host' = 1; 'wback client' = 2; 'wwipe client' = [int]($others -gt 1); 'scene host' = 6; 'scene client' = 6; 'saves ' = 2; 'saves host' = 2; 'saves client' = 2; 'admin host' = 4; 'admin client' = 5 }["$Test $($c.role)"] * $others   # puppets these tests destroy themselves, a map load takes everyone's
    if (($Test -notin 'revgone', 'menupair' -and $lines -match 'lost the host') -or $lines -match 'session is full' -or @($lines -match 'destroyed by the game').Count -gt $ownDoing) { $failures += "$($c.name): the connection or the puppet broke" }
    if ($Test -and -not ($lines -match $testPassed[$Test])) { $failures += "$($c.name): the $Test test did not run or did not work" }
  }
  if ($Test -eq 'scene' -and -not $notLoaded) {   # every copy's clock is this PC's
    $from = if ($copies[0].log -and (Select-String '\[SCENE\] start ' $copies[0].log -Quiet)) { 'start [0-9A-F]{8}' } else { 'camera taken 0{8}' }   # one that began with the load is not started by the mod
    $id = if ($Scene) { [regex]::Match((Get-Content (Join-Path $PSScriptRoot '..\src\ol_scene.h') -Raw), "\{ 0x$Scene, 0x([0-9A-F]{8})").Groups[1].Value }
    if ($id) { $from = "start $id" }
    $starts = @($copies | ForEach-Object { Select-String "\[SCENE\] $from ms=(\d+)" $_.log | Select-Object -First 1 | ForEach-Object { [int]$_.Matches[0].Groups[1].Value } })
    $apart = ($starts | Measure-Object -Maximum -Minimum | ForEach-Object { $_.Maximum - $_.Minimum })
    Write-Output "scene started in $($starts.Count) copies, $apart ms apart"
    if ($starts.Count -lt $copies.Count -or $apart -gt $(if ($Paused) { 15000 } else { 500 })) { $failures += 'the scene did not start in all copies at the same time' }
  }
  if ($notLoaded) { $failures = @($failures | Where-Object { $_ -notmatch 'the scene test did not run' }) }   # no result; a crash still counts
  $ok = -not $failures
} finally {
  if (-not ($ok -and $KeepRunning)) {
    foreach ($c in $copies) {
      if (-not $c.p -or $c.p.HasExited) { continue }
      Stop-Process -Id $c.p.Id -Force -ErrorAction Continue   # one that won't stop must not keep the other alive
      if (-not $c.p.WaitForExit($StopTimeoutMs)) { $failures += "$($c.name) did not stop, process id $($c.p.Id)" }
    }
  }
  'COOP_TEST_RUN', 'COOP_TEST', 'COOP_TEST_SCENE', 'COOP_ROLE', 'COOP_ADDRESS', 'COOP_PORT', 'COOP_PASSWORD', 'COOP_TEST_SIDE', 'COOP_TEST_PLAYERS' | ForEach-Object { Set-Item "env:$_" $null }
}
if ($failures) { $failures | ForEach-Object { Write-Output "FAILED: $_" }; exit 1 }
if ($notLoaded) { Write-Output "NOT LOADED: $Scene, its level is not reached from $Map"; exit 2 }
