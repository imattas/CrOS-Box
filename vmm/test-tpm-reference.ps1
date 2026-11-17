# Experimental, separate from the production device suite. Requires the pinned
# dependencies described in docs/tpm-engine-build.md. Uses test-only platform NV.
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
Push-Location $root
try {
    $t = 'downloads/ms-tpm-20-ref/TPMCmd'
    & clang vmm/tests/tpm_reference_smoke.c "-I$t/Platform/include" "-I$t/tpm/include" "-I$t/tpm/include/public" "-I$t/TpmConfiguration" '-Wl,--start-group' downloads/tpm-native-build/Platform/libTpm_PlatformLib.a downloads/tpm-native-build/tpm/src/libTpm_CoreLib.a downloads/tpm-native-build/tpm/cryptolibs/TpmBigNum/libTpm_CryptoLib_TpmBigNum.a downloads/tpm-native-build/cryptolib_Ossl/libTpm_CryptoLib_Math_Ossl.a downloads/openssl-3.5.9/libcrypto.a '-Wl,--end-group' -lws2_32 -lcrypt32 -ladvapi32 -lwinpthread -static -o vmm/build/tpm-reference-smoke.exe
    if ($LASTEXITCODE -ne 0) { throw 'TPM reference smoke compilation failed' }
    $run = New-Item -ItemType Directory ('logs/tpm-smoke-' + [guid]::NewGuid().ToString('N'))
    $exe = (Resolve-Path vmm/build/tpm-reference-smoke.exe).Path
    Push-Location $run.FullName
    try {
        & $exe | Tee-Object -FilePath result.log
        if ($LASTEXITCODE -ne 0) { throw "TPM reference smoke failed; see $($run.FullName)" }
    } finally { Pop-Location }
} finally { Pop-Location }
