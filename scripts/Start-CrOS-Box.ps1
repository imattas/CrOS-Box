param([ValidateRange(1,86400)][int]$RunSeconds = 30)
$ErrorActionPreference = 'Stop'
$repoRoot = Split-Path -Parent $PSScriptRoot
$exe = Join-Path $repoRoot 'build/cros-box.exe'
$kernel = Join-Path $repoRoot 'images/stock-vmlinuz'
$disk = Join-Path $repoRoot 'images/chromeos_16805.36.0_zork_recovery_stable-channel_ZorkMPKeys-v15.bin'
foreach ($path in @($exe, $kernel, $disk)) {
    if (!(Test-Path -LiteralPath $path -PathType Leaf)) { throw "Required file is missing: $path. See README.md." }
}
Write-Host 'CrOS-Box native Windows prototype: serial console; desktop not implemented yet.'
& $exe --kernel $kernel --disk $disk --run-seconds $RunSeconds
exit $LASTEXITCODE
