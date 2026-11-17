$ErrorActionPreference = 'Stop'
Push-Location (Split-Path $PSScriptRoot)
try {
    New-Item -ItemType Directory -Force vmm/build, logs | Out-Null
    $vbootSource = 'downloads/vboot-r154'
    $revision = & git -C $vbootSource rev-parse HEAD
    if ($LASTEXITCODE -ne 0 -or $revision -ne '1c0548d4dbd7dd00c01d38e01dee7dd8840554b6') {
        throw 'Expected pinned R154 vboot reference source'
    }
    & git -C $vbootSource diff --quiet HEAD -- firmware
    if ($LASTEXITCODE -ne 0) { throw 'Vboot firmware source has local modifications' }
    $sources = @('2common', '2crypto', '2packed_key', '2rsa', '2sha1', '2sha256',
                 '2sha512', '2sha_utility', '2struct', '2stub_hwcrypto') |
        ForEach-Object { "$vbootSource/firmware/2lib/$_.c" }
    & clang -std=gnu17 -O2 -Wall -Wextra -Wno-unused-parameter `
        "-I$vbootSource/firmware/2lib/include" "-I$vbootSource/firmware/include" `
        vmm/tests/vboot_chain_verify.c @sources -o vmm/build/vboot-chain-verify.exe
    if ($LASTEXITCODE -ne 0) { throw 'Native vboot verification harness build failed' }
    & python vmm/tests/test_vboot_native.py
    if ($LASTEXITCODE -ne 0) { throw 'Native vboot signature-chain regression failed' }
} finally { Pop-Location }
