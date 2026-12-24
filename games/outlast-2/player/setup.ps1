<#
  Installs or removes the Outlast 2 co-op mod. Players double-click Outlast2-Coop-Setup.bat.
  It adds dinput8.dll to <game>\Binaries\Win64. The mod itself writes outlast2_coop.ini and a log there;
  removing takes away only those three. It never opens or changes saves.
  Hosting and joining happen in the game's main menu, under CO-OP.
  Giving -Action skips every question, for scripts and tests. With -Role too, co-op starts at every launch.
#>
param(
  [ValidateSet('', 'install', 'uninstall')][string]$Action = '',
  [string]$GameDir = '',      # the folder that contains Binaries and OLGame
  [ValidateSet('', 'host', 'client')][string]$Role = '',
  [string]$Address = '',      # host: this PC's own address to listen on; client: the host's address
  [string]$Port = '27777',
  [string]$Password = '',     # the same on every PC; empty = none
  [string]$SteamDir = '',     # instead of asking the registry
  [string]$SearchDir = ''     # instead of looking through the drives
)
$ErrorActionPreference = 'Stop'
$ExeHash = 'F7993204F4A865AAE46473A7B5AF59D6D0F1F8DD134158157CD95AA726554107'
if ($env:COOP_SETUP_TEST_HASH) { $ExeHash = $env:COOP_SETUP_TEST_HASH }   # tests use a fake exe; the DLL checks the real one again
$Ask = -not $Action

function Stop-Setup([string]$What, [string]$Do) {
  Write-Host "`nNOT DONE: $What" -ForegroundColor Red
  Write-Host "What to do: $Do"
  exit 1
}

function Test-GameDir([string]$Dir) { $Dir -and (Test-Path -LiteralPath (Join-Path $Dir 'Binaries\Win64\Outlast2.exe') -PathType Leaf) }

# Every Steam library is listed in one file; the game's own manifest names its folder.
function Find-SteamGame {
  $steam = $SteamDir
  if (-not $steam) { $steam = (Get-ItemProperty 'HKCU:\Software\Valve\Steam' -ErrorAction SilentlyContinue).SteamPath }
  if (-not $steam) { $steam = (Get-ItemProperty 'HKLM:\SOFTWARE\WOW6432Node\Valve\Steam' -ErrorAction SilentlyContinue).InstallPath }
  if (-not $steam) { return }
  $libraries = @($steam)
  $list = Join-Path $steam 'steamapps\libraryfolders.vdf'
  if (Test-Path -LiteralPath $list) {
    $libraries += [regex]::Matches([IO.File]::ReadAllText($list), '"path"\s+"([^"]+)"') | ForEach-Object { $_.Groups[1].Value.Replace('\\', '\') }
  }
  foreach ($library in $libraries) {
    $manifest = Join-Path $library 'steamapps\appmanifest_414700.acf'
    if (-not (Test-Path -LiteralPath $manifest)) { continue }
    if ([IO.File]::ReadAllText($manifest) -notmatch '"installdir"\s+"([^"]+)"') { continue }
    $dir = Join-Path $library ('steamapps\common\' + $Matches[1])
    if (Test-GameDir $dir) { return $dir }
  }
}

# Not in Steam: the usual places on every drive. The supported version wins if there are several copies.
function Find-OtherGame {
  # -LiteralPath throughout: folder names may contain [ and ].
  function Get-Inside($Dirs) { foreach ($d in $Dirs) { Get-ChildItem -LiteralPath $d -Directory -ErrorAction SilentlyContinue | ForEach-Object { $_.FullName } } }
  if ($SearchDir) { $places = @($SearchDir) }
  else {
    $drives = @([IO.DriveInfo]::GetDrives() | Where-Object { $_.DriveType -eq 'Fixed' -and $_.IsReady } | ForEach-Object { $_.Name })
    $top = @(Get-Inside $drives)
    $places = @($top | Where-Object { (Split-Path $_ -Leaf) -match 'Games|^Program Files' }) + "$env:USERPROFILE\Downloads" + "$env:USERPROFILE\Desktop"
  }
  $inside = @(Get-Inside $places)
  $dirs = @($places) + $inside + @(Get-Inside $inside) + $top + @(Get-Inside $top) | Where-Object { $_ } | Select-Object -Unique
  $found = @($dirs | Where-Object { Test-GameDir $_ } | ForEach-Object { Get-Item -LiteralPath (Join-Path $_ 'Binaries\Win64\Outlast2.exe') })
  $best = $found | Where-Object { (Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256 -ErrorAction SilentlyContinue).Hash -eq $ExeHash } | Select-Object -First 1
  if (-not $best) { $best = $found | Select-Object -First 1 }
  if ($best) { $best.Directory.Parent.Parent.FullName }
}

# The mod's own start-up line is inside the DLL, in every version of it.
function Test-OurDll([string]$Path) {
  try { $bytes = [IO.File]::ReadAllBytes($Path) } catch {
    Stop-Setup "cannot read $Path`: $($_.Exception.InnerException.Message)" 'If your antivirus blocked it, see "If your antivirus blocks the mod" in README.md. If the game is running, close it.'
  }
  [Text.Encoding]::ASCII.GetString($bytes).Contains('Outlast 2 Co-op Proxy DLL')
}

# Same rule as the mod: four numbers, nothing else.
function Test-Address([string]$Text) {
  $parts = $Text.Split('.')
  $parts.Count -eq 4 -and -not ($parts | Where-Object { $_ -notmatch '^[0-9]{1,3}$' -or [int]$_ -gt 255 }) -and [int]$parts[0] -ne 0
}

Write-Host "Outlast 2 co-op setup`n"
if ($Ask) {
  Write-Host '  1  Install'
  Write-Host '  2  Remove the mod'
  Write-Host '  3  Quit, change nothing'
  switch (Read-Host 'Type a number') {
    '1' { $Action = 'install' }
    '2' { $Action = 'uninstall' }
    default { Write-Host 'Nothing changed.'; exit 0 }
  }
}

if (-not $GameDir) { $GameDir = Find-SteamGame }
if (-not $GameDir) { Write-Host 'Looking for Outlast 2 on your drives...'; $GameDir = Find-OtherGame }
if (-not $GameDir -and $Ask) {
  Write-Host "`nI could not find Outlast 2. Open its folder, the one that contains Binaries and OLGame"
  Write-Host '(in Steam: right-click the game > Manage > Browse local files), and copy the path from the address bar.'
  $GameDir = Read-Host 'Paste the folder path here'
}
$GameDir = $GameDir.Trim().Trim('"')
if (-not (Test-GameDir $GameDir)) {
  Stop-Setup "this is not an Outlast 2 folder: '$GameDir'" 'Give the folder that contains Binaries and OLGame.'
}
$bin = (Get-Item -LiteralPath (Join-Path $GameDir 'Binaries\Win64')).FullName
$dll = Join-Path $bin 'dinput8.dll'
$ini = Join-Path $bin 'outlast2_coop.ini'
$log = Join-Path $bin 'outlast2_coop.log'
Write-Host "Game folder: $GameDir"
$dllIsOurs = (Test-Path -LiteralPath $dll) -and (Test-OurDll $dll)

$locked = 'Close Outlast 2 and try again. If it is closed, right-click the setup file and choose Run as administrator.'

if ($Action -eq 'uninstall') {
  $mine = @($ini, $log | Where-Object { Test-Path -LiteralPath $_ })
  if ($dllIsOurs) { $mine = @($dll) + $mine }   # first: while the game runs this one fails, before anything is gone
  elseif (Test-Path -LiteralPath $dll) { Write-Host 'The dinput8.dll there is not from this mod, so it stays.' }
  if (-not $mine) { Write-Host 'The mod is not installed. Nothing changed.'; exit 0 }
  try { foreach ($file in $mine) { [IO.File]::Delete($file) } } catch { Stop-Setup "cannot remove the mod: $($_.Exception.InnerException.Message)" $locked }
  Write-Host "`nREMOVED. The game should now use your Steam cloud saves again, with your progress from before the mod."
  Write-Host 'Progress made with the mod was left alone, in the game folder.'
  exit 0
}

# ---- install: check everything first, then write ----
$source = Join-Path $PSScriptRoot 'dinput8.dll'
if (-not (Test-Path -LiteralPath $source) -or -not (Test-OurDll $source)) {
  Stop-Setup 'the mod file dinput8.dll is missing beside this setup.' 'Unzip the whole download into one folder and run the setup from there.'
}
if ((Get-FileHash -LiteralPath (Join-Path $bin 'Outlast2.exe') -Algorithm SHA256).Hash -ne $ExeHash) {
  Stop-Setup 'this is a different version of Outlast 2 than the mod supports.' 'In Steam: right-click the game > Properties > Installed Files > Verify integrity, then try again.'
}
if ((Test-Path -LiteralPath $dll) -and -not $dllIsOurs) {
  Stop-Setup 'another mod already uses dinput8.dll in the game folder.' "Remove that mod first. The file is $dll"
}

Write-Host @'

ABOUT YOUR SAVES
  While the mod is installed, the game saves to files in its own folder and does not use Steam cloud.
  So it starts without your existing progress. The mod does not change or delete that progress, and
  the game should use it again after you remove the mod, but this has not been tried on a Steam copy yet.
  Progress made with the mod stays in the game folder and does not carry over to Steam cloud.
  When you join a friend, those saves go to a separate folder, OLGame\SaveCoop.
  To be safe, make your own backup of any save you care about.

'@
if ($Ask -and (Read-Host 'Install? (y/n)') -notmatch '^\s*y') { Write-Host 'Nothing changed.'; exit 0 }

$Address = $Address.Trim()
$Password = $Password.Trim()
$comment = '# Outlast 2 co-op. To change this: CO-OP in the main menu of the game.'
$settings = ''   # what to write to the settings file; empty = leave it as it is
if ($Role) {
  if (-not (Test-Address $Address)) { Stop-Setup "'$Address' is not an address." 'It must be four numbers with dots, like 100.64.0.1.' }
  if ($Port -notmatch '^\d{1,5}$' -or [int]$Port -lt 1 -or [int]$Port -gt 65535) { Stop-Setup "'$Port' is not a port." 'Use a number from 1 to 65535, the same on every PC.' }
  if ($Password -notmatch '\A[!-~]{0,63}\z') { Stop-Setup 'the password cannot be used.' 'Use up to 63 English letters, digits or signs, without spaces.' }
  $passwordLine = if ($Password) { "password=$Password`r`n" }
  $settings = "$comment`r`nrole=$Role`r`naddress=$Address`r`nport=$Port`r`n$passwordLine"
} elseif ($Address -or $Password) {
  Stop-Setup 'an address or password was given without a role.' 'Add -Role host or -Role client, or leave them out and use CO-OP in the main menu.'
} elseif (Test-Path -LiteralPath $ini -PathType Leaf) {
  # Older setups wrote a role here, which would start co-op by itself at every launch.
  try { $old = [IO.File]::ReadAllText($ini) } catch { Stop-Setup "cannot read $ini`: $($_.Exception.InnerException.Message)" $locked }
  $off = $old -replace '(?<![^\r\n])([ \t]*role[ \t]*=[ \t]*)(host|client)(?=[ \t]*([\r\n]|\z))', '$1off'
  if ($off -ne $old) { $settings = $off.Replace('# Outlast 2 co-op. Run the setup again to change this.', $comment) }
}

try {
  if ($source -ne $dll) { [IO.File]::Copy($source, $dll, $true) }   # same file when unzipped into the game folder
  if ($settings) { [IO.File]::WriteAllText($ini, $settings) }
} catch {
  $why = $_.Exception.InnerException.Message
  if (-not $dllIsOurs) { Remove-Item -LiteralPath $dll -ErrorAction SilentlyContinue }   # no half install
  Stop-Setup "cannot write to the game folder: $why" $locked
}

Write-Host "`nINSTALLED." -ForegroundColor Green
if ($Role -eq 'host') {
  Write-Host "Tell your friends this address:  $Address"
  if ($Port -ne '27777') { Write-Host "and this port:  $Port" }
  if ($Password) { Write-Host "and this password:  $Password" } else { Write-Host 'There is no password: anyone who can reach this address can join.' }
} elseif ($Role) { Write-Host "You will join:  $Address" }
else {
  Write-Host 'Everyone who plays needs to install it. Then start Outlast 2 from Steam and choose CO-OP in the main menu:'
  Write-Host '  Host a Game    then send your friends the invite (up to 7 can join)'
  Write-Host '  Join a Friend  with the invite the host sent you'
}
Write-Host 'Whoever joins is moved to the host''s checkpoint. If Windows asks about the firewall, allow it.'
exit 0
