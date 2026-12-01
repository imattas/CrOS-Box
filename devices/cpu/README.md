# CPU models

Current implementation: `vmm/src/windows.c`, `vmm/src/x86_firmware.c`, and
WHP helpers. Backends are selected by board manifests; Intel-specific behavior
is not inferred for AMD-hosted WHP.
