<#
  Tests player\setup.ps1 through its .bat, on fake game folders only. Needs a DLL, or any
  file over 1000 bytes with the text 'Outlast 2 Co-op Proxy DLL' in it:
  powershell -NoProfile -ExecutionPolicy Bypass -File tests\setup_test.ps1 -Dll <path>\dinput8.dll
#>
param([Parameter(Mandatory)][string]$Dll, [string]$Work = $env:TEMP, [string]$Script = '')   # Script: another setup.ps1 to test
$ErrorActionPreference = 'Stop'
if (-not $Script) { $Script = Join-Path $PSScriptRoot '..\player\setup.ps1' }
$root = Join-Path $Work ('coop setup [test] & (x) ' + [guid]::NewGuid().ToString('N').Substring(0, 8))   # awkward on purpose
$pkg = Join-Path $root 'down loads [1]'
$script:bad = 0
function Check([string]$Name, [bool]$Ok) { if ($Ok) { "ok    $Name" } else { "FAIL  $Name"; $script:bad++ } }
function Write-Text([string]$Path, [string]$Text) {
  [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($Path)); [IO.File]::WriteAllText($Path, $Text)
}
function New-Game([string]$Name, [string]$Exe = 'fake exe') {
  $g = Join-Path $root $Name
  Write-Text "$g\Binaries\Win64\Outlast2.exe" $Exe
  Write-Text "$g\Binaries\Win64\profile.bin" 'profile'
  Write-Text "$g\OLGame\SaveData\a.sav" 'save'
  $g
}
# Every file with its content, so "nothing changed" means exactly that.
function Get-State([string]$Game) {
  (Get-ChildItem -LiteralPath $Game -Recurse -File | Sort-Object FullName | ForEach-Object { $_.FullName + '=' + (Get-FileHash -LiteralPath $_.FullName).Hash }) -join "`n"
}
# The questions, answered through standard input.
function Answer([string]$Text, [string[]]$Arguments) {
  $script:out = ($Text | & powershell -NoProfile -ExecutionPolicy Bypass -File "$pkg\setup.ps1" @Arguments | Out-String); $script:code = $LASTEXITCODE
}
function Setup([string[]]$Arguments) {
  $script:out = (& "$pkg\Outlast2-Coop-Setup.bat" @Arguments 2>&1 | Out-String); $script:code = $LASTEXITCODE
}

try {
  [void][IO.Directory]::CreateDirectory($pkg)
  [IO.File]::Copy((Resolve-Path -LiteralPath $Script).ProviderPath, "$pkg\setup.ps1")
  [IO.File]::Copy((Join-Path $PSScriptRoot '..\player\Outlast2-Coop-Setup.bat'), "$pkg\Outlast2-Coop-Setup.bat")
  [IO.File]::Copy((Resolve-Path -LiteralPath $Dll).ProviderPath, "$pkg\dinput8.dll")
  $game = New-Game 'My Games [old]\Outlast 2'
  $env:COOP_SETUP_TEST_HASH = (Get-FileHash -LiteralPath "$game\Binaries\Win64\Outlast2.exe").Hash
  $bin = "$game\Binaries\Win64"
  $clean = Get-State $game

  Setup '-Action', 'install', '-GameDir', $game, '-Role', 'host', '-Address', '100.64.0.1'
  Check 'install succeeds and shows the address' ($code -eq 0 -and $out -match 'Tell your friends this address:  100\.64\.0\.1')
  Check 'install explains the saves' ($out -match 'does not use Steam cloud' -and $out -match 'without your existing progress')
  Check 'DLL copied' ((Get-FileHash -LiteralPath "$bin\dinput8.dll").Hash -eq (Get-FileHash -LiteralPath "$pkg\dinput8.dll").Hash)
  Check 'settings written' ([IO.File]::ReadAllText("$bin\outlast2_coop.ini") -match "role=host\r\naddress=100\.64\.0\.1\r\nport=27777\r\n$")

  Write-Text "$bin\dinput8.dll" 'old build of Outlast 2 Co-op Proxy DLL'
  Setup '-Action', 'install', '-GameDir', $game, '-Role', 'client', '-Address', '192.168.1.20', '-Port', '5000'
  Check 'second install updates and switches role' ($code -eq 0 -and [IO.File]::ReadAllText("$bin\outlast2_coop.ini") -match 'role=client\r\naddress=192\.168\.1\.20\r\nport=5000' -and (Get-Item -LiteralPath "$bin\dinput8.dll").Length -gt 1000)

  $state = Get-State $game
  foreach ($a in '', '1.2.3', '1.2.3.256', '0.0.0.0', 'myhost', '1.2.3.4 x') {
    Setup '-Action', 'install', '-GameDir', $game, '-Role', 'client', "-Address:$a"
    Check "address '$a' refused, nothing changed" ($code -ne 0 -and (Get-State $game) -eq $state)
  }
  Setup '-Action', 'install', '-GameDir', $game, '-Role', 'client', '-Address', '1.2.3.4', '-Port', '65536'
  Check 'port 65536 refused, nothing changed' ($code -eq 1 -and (Get-State $game) -eq $state)
  foreach ($p in 'two words', ('x' * 64), ('p' + [char]0xE4)) {
    Setup '-Action', 'install', '-GameDir', $game, '-Role', 'client', '-Address', '1.2.3.4', '-Password', $p
    Check "password of $($p.Length) characters refused, nothing changed" ($code -eq 1 -and $out -match 'password' -and (Get-State $game) -eq $state)
  }

  Write-Text "$bin\outlast2_coop.log" 'log'
  $state = Get-State $game
  $lock = [IO.File]::Open("$bin\dinput8.dll", 'Open', 'Read', 'Read')   # as while the game runs
  try {
    Setup '-Action', 'uninstall', '-GameDir', $game
    Check 'uninstall while the game runs: refused, nothing changed' ($code -eq 1 -and $out -match 'Close Outlast 2' -and (Get-State $game) -eq $state)
    Setup '-Action', 'install', '-GameDir', $game, '-Role', 'host', '-Address', '1.2.3.4'
    Check 'install while the game runs: refused, nothing changed' ($code -eq 1 -and $out -match 'Close Outlast 2' -and (Get-State $game) -eq $state)
  } finally { $lock.Close() }

  Setup '-Action', 'uninstall', '-GameDir', $game
  Check 'uninstall restores the folder exactly, saves included' ($code -eq 0 -and (Get-State $game) -eq $clean)
  Setup '-Action', 'uninstall', '-GameDir', $game
  Check 'second uninstall changes nothing' ($code -eq 0 -and $out -match 'not installed' -and (Get-State $game) -eq $clean)

  $wrong = New-Game 'wrong' 'other version'; $state = Get-State $wrong
  Setup '-Action', 'install', '-GameDir', $wrong, '-Role', 'host', '-Address', '1.2.3.4'
  Check 'wrong version refused, nothing changed' ($code -eq 1 -and $out -match 'different version' -and (Get-State $wrong) -eq $state)

  $other = New-Game 'other mod'; Write-Text "$other\Binaries\Win64\dinput8.dll" 'someone else'; $state = Get-State $other
  Setup '-Action', 'install', '-GameDir', $other, '-Role', 'host', '-Address', '1.2.3.4'
  Check 'foreign dinput8.dll refused, nothing changed' ($code -eq 1 -and $out -match 'another mod' -and (Get-State $other) -eq $state)
  Setup '-Action', 'uninstall', '-GameDir', $other
  Check 'uninstall leaves a foreign dinput8.dll' ($code -eq 0 -and (Get-State $other) -eq $state)

  Setup '-Action', 'install', '-GameDir', "$root\nothing", '-Role', 'host', '-Address', '1.2.3.4'
  Check 'not a game folder: refused' ($code -eq 1 -and $out -match 'not an Outlast 2 folder')

  $steam = "$root\Steam"; $found = New-Game 'Library 2\steamapps\common\Outlast 2'
  Write-Text "$steam\steamapps\libraryfolders.vdf" ('"libraryfolders" { "0" { "path" "' + $steam.Replace('\', '\\') + '" } "1" { "path" "' + "$root\Library 2".Replace('\', '\\') + '" } }')
  Write-Text "$root\Library 2\steamapps\appmanifest_414700.acf" '"AppState" { "appid" "414700" "installdir" "Outlast 2" }'
  Setup '-Action', 'install', '-SteamDir', $steam, '-Role', 'host', '-Address', '1.2.3.4'
  Check 'finds the game in a second Steam library' ($code -eq 0 -and (Test-Path -LiteralPath "$found\Binaries\Win64\dinput8.dll"))

  [void](New-Game 'drive [1]\Games\Outlast 2' 'other version'); $found = New-Game 'drive [1]\Games\Outlast [x]\Outlast 2'
  Setup '-Action', 'install', '-SteamDir', "$root\none", '-SearchDir', "$root\drive [1]\Games"
  Check 'finds a copy outside Steam, the supported version first' ($code -eq 0 -and (Test-Path -LiteralPath "$found\Binaries\Win64\dinput8.dll") -and -not (Test-Path -LiteralPath "$root\drive [1]\Games\Outlast 2\Binaries\Win64\dinput8.dll"))
  Setup '-Action', 'install', '-SteamDir', "$root\none", '-SearchDir', "$pkg"
  Check 'no copy anywhere: refused' ($code -eq 1 -and $out -match 'not an Outlast 2 folder')

  # Hosting and joining are in the game's menu: an install asks nothing about them.
  $ini = "$bin\outlast2_coop.ini"
  Answer "1`ny`n" '-GameDir', $game
  Check 'menu: install copies the DLL, writes no settings' ($code -eq 0 -and $out -match 'INSTALLED' -and (Test-Path -LiteralPath "$bin\dinput8.dll") -and -not (Test-Path -LiteralPath $ini))
  Check 'menu: install points to CO-OP in the game' ($out -match 'CO-OP in the main menu' -and $out -match 'HOST A GAME' -and $out -match 'JOIN A FRIEND')
  Check 'menu: install asks for no address or password' ($out -notmatch 'Which network|Type the|password|Run (the|this) setup again')
  Answer "2`n" '-GameDir', $game
  Check 'menu: remove' ($code -eq 0 -and $out -match 'REMOVED' -and (Get-State $game) -eq $clean)
  Answer "1`nn`n" '-GameDir', $game
  Check 'menu: answering no changes nothing' ($out -match 'Nothing changed' -and (Get-State $game) -eq $clean)
  Answer "3`n" '-GameDir', $game
  Check 'menu: quit changes nothing' ($code -eq 0 -and $out -match 'Nothing changed' -and (Get-State $game) -eq $clean)

  Setup '-Action', 'install', '-GameDir', $game
  Check 'install without a role: same, no settings' ($code -eq 0 -and $out -match 'CO-OP in the main menu' -and (Test-Path -LiteralPath "$bin\dinput8.dll") -and -not (Test-Path -LiteralPath $ini))
  $state = Get-State $game
  Setup '-Action', 'install', '-GameDir', $game, '-Address', '1.2.3.4'
  Check 'address without a role refused, nothing changed' ($code -eq 1 -and $out -match 'without a role' -and (Get-State $game) -eq $state)

  $values = "address=100.64.0.9`r`nport=5000`r`npassword=role=host`$1#`r`n"
  foreach ($role in 'host', 'client') {
    Write-Text $ini "# Outlast 2 co-op. Run the setup again to change this.`r`nrole=$role`r`n$values"
    Setup '-Action', 'install', '-GameDir', $game
    Check "old role=$role turned off, the rest kept" ($code -eq 0 -and [IO.File]::ReadAllText($ini) -ceq "# Outlast 2 co-op. To change this: CO-OP in the main menu of the game.`r`nrole=off`r`n$values")
  }
  Write-Text $ini "$values  role = client  "   # by hand: spaces, last line without an end
  Answer "1`ny`n" '-GameDir', $game
  Check 'menu: old role written by hand turned off' ($code -eq 0 -and [IO.File]::ReadAllText($ini) -ceq "$values  role = off  ")
  $state = Get-State $game
  Setup '-Action', 'install', '-GameDir', $game
  Check 'role already off: settings untouched' ($code -eq 0 -and (Get-State $game) -eq $state)
  Write-Text $ini "role=host`r`n$values"
  $state = Get-State $game
  $lock = [IO.File]::Open("$bin\dinput8.dll", 'Open', 'Read', 'Read')
  Setup '-Action', 'install', '-GameDir', $game
  $lock.Close()
  Check 'install without a role while the game runs: refused, nothing changed' ($code -eq 1 -and $out -match 'Close Outlast 2' -and (Get-State $game) -eq $state)
  $lock = [IO.File]::Open($ini, 'Open', 'Read', 'None')
  Setup '-Action', 'install', '-GameDir', $game
  $lock.Close()
  Check 'old settings cannot be read: says so, nothing changed' ($code -eq 1 -and $out -match 'NOT DONE: cannot read' -and (Get-State $game) -eq $state)

  $game = New-Game 'half'; $bin = "$game\Binaries\Win64"
  [void][IO.Directory]::CreateDirectory("$bin\outlast2_coop.ini")   # a folder there, so the settings cannot be written
  Setup '-Action', 'install', '-GameDir', $game, '-Role', 'host', '-Address', '1.2.3.4'
  Check 'settings cannot be written: no DLL left behind' ($code -eq 1 -and $out -match 'NOT DONE' -and -not (Test-Path -LiteralPath "$bin\dinput8.dll"))
  [IO.Directory]::Delete("$bin\outlast2_coop.ini")
  Write-Text "$bin\outlast2_coop.ini" 'role=host'; Set-ItemProperty -LiteralPath "$bin\outlast2_coop.ini" IsReadOnly $true
  Setup '-Action', 'install', '-GameDir', $game
  Check 'old role cannot be turned off: no DLL left behind' ($code -eq 1 -and $out -match 'NOT DONE' -and -not (Test-Path -LiteralPath "$bin\dinput8.dll"))

  $held = [IO.File]::Open("$pkg\dinput8.dll", 'Open', 'Read', 'None')   # unreadable, as when an antivirus blocks it
  $game = New-Game 'blocked'; $state = Get-State $game
  Setup '-Action', 'install', '-GameDir', $game, '-Role', 'host', '-Address', '1.2.3.4'
  $held.Close()
  Check 'blocked mod file: says so, nothing changed' ($code -eq 1 -and $out -match 'NOT DONE: cannot read' -and $out -match 'antivirus' -and (Get-State $game) -eq $state)

  $game = New-Game 'unzipped'; $bin = "$game\Binaries\Win64"
  foreach ($f in 'setup.ps1', 'dinput8.dll') { [IO.File]::Copy("$pkg\$f", "$bin\$f") }
  $out = (& powershell -NoProfile -ExecutionPolicy Bypass -File "$bin\setup.ps1" -Action install -GameDir $game -Role host -Address 1.2.3.4 | Out-String); $code = $LASTEXITCODE
  Check 'download unzipped into the game folder: installs' ($code -eq 0 -and (Test-Path -LiteralPath "$bin\dinput8.dll") -and (Test-Path -LiteralPath "$bin\outlast2_coop.ini"))

  [IO.File]::Delete("$pkg\dinput8.dll")
  Setup '-Action', 'install', '-GameDir', $game, '-Role', 'host', '-Address', '1.2.3.4'
  Check 'half-unzipped download: refused' ($code -eq 1 -and $out -match 'Unzip')
} finally {
  $env:COOP_SETUP_TEST_HASH = $null
  if (Test-Path -LiteralPath $root) { Remove-Item -LiteralPath $root -Recurse -Force }
}
if ($bad) { "$bad FAILED"; exit 1 }
'[SETUP TESTS OK]'
