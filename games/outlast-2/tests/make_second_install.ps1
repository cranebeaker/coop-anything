<#
  Makes a second test install for run_test_client.ps1 -Pair. The packages and movies (almost
  all of the size) are hard links, because the game only reads them; everything else is a real
  copy, so the two installs never share a config, profile, save or log.
  Never edit a linked file: it is the same file in both installs.
#>
param(
  [string]$From = (Join-Path $PSScriptRoot '..\..\..\local\installs\instance1'),
  [string]$To = (Join-Path $PSScriptRoot '..\..\..\local\installs\instance2')
)
$ErrorActionPreference = 'Stop'
$From = (Resolve-Path $From).Path.TrimEnd('\')
if (Test-Path $To) { throw "already exists: $To" }
$linked = 'OLGame\CookedPCConsole\', 'OLGame\Movies\'
$skipped = 'OLGame\Logs\', 'OLGame\Screenshots\', 'OLGame\SaveData\'
foreach ($d in $skipped) { [void](New-Item -ItemType Directory -Force (Join-Path $To $d)) }
$links = 0; $copies = 0; $bytes = 0
foreach ($f in Get-ChildItem -LiteralPath $From -Recurse -File -Force) {
  $rel = $f.FullName.Substring($From.Length + 1)
  if ($skipped | Where-Object { $rel.StartsWith($_, 'OrdinalIgnoreCase') }) { continue }
  $target = Join-Path $To $rel
  [void](New-Item -ItemType Directory -Force (Split-Path $target))
  if ($linked | Where-Object { $rel.StartsWith($_, 'OrdinalIgnoreCase') }) {
    [void](New-Item -ItemType HardLink -Path $target -Value $f.FullName); $links++
  } else { Copy-Item -LiteralPath $f.FullName $target; $copies++; $bytes += $f.Length }
}
Write-Output ('{0} files linked, {1} copied ({2:n0} MB)' -f $links, $copies, ($bytes / 1MB))
