<#
  Tests player\setup.ps1 through its .bat, on fake game folders only. Needs a built DLL:
  powershell -NoProfile -ExecutionPolicy Bypass -File tests\setup_test.ps1 -Dll <path>\dinput8.dll
#>
param([Parameter(Mandatory)][string]$Dll, [string]$Work = $env:TEMP)
$ErrorActionPreference = 'Stop'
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
function Setup([string[]]$Arguments) {
  $script:out = (& "$pkg\Outlast2-Coop-Setup.bat" @Arguments 2>&1 | Out-String); $script:code = $LASTEXITCODE
}

try {
  [void][IO.Directory]::CreateDirectory($pkg)
  foreach ($f in 'setup.ps1', 'Outlast2-Coop-Setup.bat') { [IO.File]::Copy((Join-Path $PSScriptRoot "..\player\$f"), "$pkg\$f") }
  [IO.File]::Copy((Resolve-Path -LiteralPath $Dll).ProviderPath, "$pkg\dinput8.dll")
  $game = New-Game 'My Games [old]\Outlast 2'
  $env:COOP_SETUP_TEST_HASH = (Get-FileHash -LiteralPath "$game\Binaries\Win64\Outlast2.exe").Hash
  $bin = "$game\Binaries\Win64"
  $clean = Get-State $game

  Setup '-Action', 'install', '-GameDir', $game, '-Role', 'host', '-Address', '100.64.0.1'
  Check 'install succeeds and shows the address' ($code -eq 0 -and $out -match 'Tell your friend this address:  100\.64\.0\.1')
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

  # The questions, answered through standard input.
  $out = ("2`ny`n100.64.0.9`nS3cret#=`n" | & powershell -NoProfile -ExecutionPolicy Bypass -File "$pkg\setup.ps1" -GameDir $game | Out-String); $code = $LASTEXITCODE
  Check 'menu: join a friend' ($code -eq 0 -and $out -match 'You will join:  100\.64\.0\.9' -and [IO.File]::ReadAllText("$bin\outlast2_coop.ini") -match 'role=client[\s\S]*\r\npassword=S3cret#=\r\n$')
  $out = ("3`n" | & powershell -NoProfile -ExecutionPolicy Bypass -File "$pkg\setup.ps1" -GameDir $game | Out-String)
  Check 'menu: remove' ((Get-State $game) -eq $clean)
  $out = ("1`nn`n" | & powershell -NoProfile -ExecutionPolicy Bypass -File "$pkg\setup.ps1" -GameDir $game | Out-String)
  Check 'menu: answering no changes nothing' ($out -match 'Nothing changed' -and (Get-State $game) -eq $clean)
  $out = ("1`ny`n1`n`n" | & powershell -NoProfile -ExecutionPolicy Bypass -File "$pkg\setup.ps1" -GameDir $game | Out-String); $code = $LASTEXITCODE
  Check 'menu: host picks a listed address' ($code -eq 0 -and $out -match 'Tell your friend this address:  \d+\.\d+\.\d+\.\d+' -and [IO.File]::ReadAllText("$bin\outlast2_coop.ini") -match 'role=host' -and [IO.File]::ReadAllText("$bin\outlast2_coop.ini") -notmatch 'password' -and $out -match 'no password')

  $game = New-Game 'half'; $bin = "$game\Binaries\Win64"
  [void][IO.Directory]::CreateDirectory("$bin\outlast2_coop.ini")   # a folder there, so the settings cannot be written
  Setup '-Action', 'install', '-GameDir', $game, '-Role', 'host', '-Address', '1.2.3.4'
  Check 'settings cannot be written: no DLL left behind' ($code -eq 1 -and $out -match 'NOT DONE' -and -not (Test-Path -LiteralPath "$bin\dinput8.dll"))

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
