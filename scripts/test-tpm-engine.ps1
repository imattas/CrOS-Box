$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
Push-Location $root
try {
    $t = 'downloads/ms-tpm-20-ref/TPMCmd'
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_tpm_engine.c src/tpm_engine.c src/tpm_store.c src/tpm_boot.c src/cr50.c src/cr50_spi.c src/cr50_spi_regs.c "-I$t/Platform/include" "-I$t/tpm/include" "-I$t/tpm/include/public" "-I$t/TpmConfiguration" '-Wl,--start-group' downloads/tpm-native-build/Platform/libTpm_PlatformLib.a downloads/tpm-native-build/tpm/src/libTpm_CoreLib.a downloads/tpm-native-build/tpm/cryptolibs/TpmBigNum/libTpm_CryptoLib_TpmBigNum.a downloads/tpm-native-build/cryptolib_Ossl/libTpm_CryptoLib_Math_Ossl.a downloads/openssl-3.5.9/libcrypto.a '-Wl,--end-group' -lws2_32 -lcrypt32 -ladvapi32 -lbcrypt -lwinpthread -static -o build/test-tpm-engine.exe
    if ($LASTEXITCODE -ne 0) { throw 'TPM engine compilation failed' }
    $exe = (Resolve-Path build/test-tpm-engine.exe).Path
    foreach ($transport in @('register', 'spi')) {
        $run = New-Item -ItemType Directory ('logs/tpm-engine-' + $transport + '-' + [guid]::NewGuid().ToString('N'))
        $transportArgs = @()
        if ($transport -eq 'spi') { $transportArgs = @('--spi') }
        Push-Location $run.FullName
        try {
            foreach ($phase in @('create', 'clear', 'verify')) {
                & $exe $phase @transportArgs | Tee-Object -FilePath "$phase.log"
                if ($LASTEXITCODE -ne 0) { throw "TPM engine $transport $phase failed; see $($run.FullName)" }
            }
        } finally { Pop-Location }
    }
} finally { Pop-Location }
