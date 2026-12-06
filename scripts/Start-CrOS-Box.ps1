param(
    [ValidateRange(1,86400)][int]$RunSeconds = 30,
    [switch]$RecoveryDiagnostic
)
$ErrorActionPreference = 'Stop'
$repoRoot = Split-Path -Parent $PSScriptRoot

if ($RecoveryDiagnostic) {
    $exe = Join-Path $repoRoot 'build/cros-box.exe'
    $kernel = Join-Path $repoRoot 'images/stock-vmlinuz'
    $disk = Join-Path $repoRoot 'images/chromeos_16805.36.0_zork_recovery_stable-channel_ZorkMPKeys-v15.bin'
    foreach ($path in @($exe, $kernel, $disk)) {
        if (!(Test-Path -LiteralPath $path -PathType Leaf)) { throw "Required file is missing: $path. See README.md." }
    }
    Write-Host 'Starting the legacy Zork 16805.36 recovery diagnostic (read-only disk; direct kernel boot).'
    & $exe --kernel $kernel --disk $disk --run-seconds $RunSeconds
    exit $LASTEXITCODE
}

$python = (Get-Command python -ErrorAction Stop).Source
$runner = Join-Path $repoRoot 'tools/boot_installed_tpm.py'
$disk = Join-Path $repoRoot 'images/cros-box-zork-16883.23-beta-install.img'
$kernel = Join-Path $repoRoot 'images/zork-16883.23-beta-installed-kern-a-vmlinuz'
foreach ($path in @($runner, $disk, $kernel)) {
    if (!(Test-Path -LiteralPath $path -PathType Leaf)) { throw "Required file is missing: $path. See README.md." }
}
Write-Host 'Starting installed Zork 16883.23 Beta ChromeOS with its original kernel and dm-verity arguments.'
Write-Host 'Host-side GPT/kernel signature selection is enabled; this is not firmware Verified Boot. Serial console only.'
Push-Location $repoRoot
try {
    & $python $runner --disk $disk --kernel-file $kernel --verified-gpt --verified-gpt-profile gumboz --seconds $RunSeconds
    $runnerExitCode = $LASTEXITCODE
}
finally {
    Pop-Location
}
exit $runnerExitCode
