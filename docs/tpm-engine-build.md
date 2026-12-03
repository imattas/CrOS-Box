# Native Windows TPM engine experiment

The reference core builds as native Windows static libraries and is now linked
to CrOS-Box through a separate engine adapter. Persistent attachment is explicit;
see [state and guest evidence](tpm-state.md).

## Pinned inputs

- [Microsoft TPM reference](https://github.com/microsoft/ms-tpm-20-ref),
  commit `ee21db0a941decd3cac67925ea3310873af60ab3`, in `downloads/ms-tpm-20-ref`.
- [OpenSSL](https://github.com/openssl/openssl/tree/openssl-3.5.9), tag
  `openssl-3.5.9`, commit `45e844fa2a14ec92d146bd8f5778ac130b6625fb`, in
  `downloads/openssl-3.5.9`.
- [Strawberry Perl portable 5.42.3.1](https://strawberryperl.com/release-notes/5.42.3.1-64bit.html),
  archive SHA-256 `6a081a811781c30aca51dbc036afd93092af91e3297901f02c17043795a10690`.
  Extracted locally into `downloads/strawberry-perl`.
- LLVM-MinGW UCRT 20261020 clang, CMake 3.31.10, Ninja 1.13.2.
  CMake/Ninja are installed in `.venv-tools`.

Git's MSYS Perl supplies Unix path semantics for the MinGW OpenSSL build.
Its missing pure-Perl modules are supplied in `downloads/perl-build-lib` from
Strawberry's `perl/lib`: `Locale/Maketext/Simple.pm`, `Pod/`, and `ExtUtils/`.
Do not prepend Strawberry's entire library tree to MSYS Perl: its XS DLLs
belong to a different Perl runtime. Strawberry is build tooling, not a VM dependency.

## Build recipe

Run in PowerShell from the repository root, with the pinned inputs present.
Every command must succeed before proceeding.

```powershell
$env:PERL5LIB='/c/Users/imattas/CrOS-vm/downloads/perl-build-lib'
$env:MSYS2_ENV_CONV_EXCL='PERL5LIB'
$env:PATH='C:/Program Files/Git/usr/bin;'+$env:PATH
Push-Location downloads/openssl-3.5.9
& 'C:/Program Files/Git/usr/bin/perl.exe' Configure mingw64 no-shared no-tests no-asm --prefix=C:/Users/imattas/CrOS-vm/downloads/openssl-native CC=clang AR=llvm-ar RANLIB=llvm-ranlib
mingw32-make -j8 build_libs
Pop-Location
New-Item -ItemType Directory -Force downloads/ms-tpm-20-ref/TPMCmd/OsslInclude/x64
Copy-Item downloads/openssl-3.5.9/include/openssl downloads/ms-tpm-20-ref/TPMCmd/OsslInclude/x64/openssl -Recurse -Force
```

The profile preparation tool applies the host dependency adaptations, including
this OpenSSL version guard in
`TPMCmd/tpm/cryptolibs/Ossl/include/Ossl/BnToOsslMath.h`:

```diff
-#if OPENSSL_VERSION_NUMBER >= 0x30100000L
+#if OPENSSL_VERSION_NUMBER >= 0x30100000L && OPENSSL_VERSION_NUMBER != 0x30500090L
```

The adapter directly uses OpenSSL's private `bignum_st`. Its definition was
checked against the pinned `crypto/bn/bn_local.h`: pointer `d`, then integer
`top`, `dmax`, `neg`, `flags`. The exception permits exactly 3.5.9, not arbitrary
future versions. This remains an ABI coupling and needs revalidation on upgrades.
No Google guest component is modified.
The tool also selects RSA1024/2048 and 2048-byte message/context limits for the
Cr50 transport. See the profile rationale and source in [state evidence](tpm-state.md).

```powershell
python tools/prepare_tpm_profile.py
.venv-tools/Scripts/cmake.exe -S downloads/ms-tpm-20-ref/TPMCmd -B downloads/tpm-native-build -G Ninja -DCMAKE_MAKE_PROGRAM=C:/Users/imattas/CrOS-vm/.venv-tools/Scripts/ninja.exe -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_BUILD_TYPE=Release -DTpm_BuildOption_LibOnly=OFF
.venv-tools/Scripts/cmake.exe --build downloads/tpm-native-build --target Tpm_CoreLib Tpm_PlatformLib -j 8
powershell -NoProfile -ExecutionPolicy Bypass -File scripts/test-tpm-reference.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File scripts/test-tpm-engine.ps1
```

Build the named libraries, not the upstream TCP simulator target, which expects
a different DLL deployment. The smoke executable links statically, including
MinGW's clock support. Each run uses a fresh `logs/tpm-smoke-<uuid>` directory
and retains its NV fixture and output. It refuses an existing NVChip file.

## Evidence and remaining integration

The native smoke test passed TPM2_Startup, full TPM2_SelfTest, TPM2_GetRandom
(32-byte response), TPM2_Hash (the known SHA-256 of `abc`), and an invalid
command returning TPM_RC_COMMAND_CODE. This proves a limited real command path,
not exhaustive cryptographic validation, Cr50 compatibility, or TPM security.
OpenSSL's full upstream test suite has not been run (`no-tests` above).

The upstream simulator platform remains test-only. `Entropy.c` uses `rand()`;
`NVMem.c` can reinitialize wrong-size files, uses a default relative NVChip path,
and commits through stdio. The VMM now overrides these functions in `tpm_engine.c`
using Windows system entropy, exclusive per-VM state, explicit first manufacture,
rejection of malformed existing state, durable writes, and tested reset/clear
lifecycle transitions. The standalone reference smoke test intentionally retains
the test platform; the separate engine lifecycle test exercises the replacements.
The engine has process-global state; do not instantiate
multiple TPMs in one process without isolation. Cr50 vendor commands still need
board-specific investigation. No ownership-clear completion may be reported
until the actual engine transition succeeds and persists.
