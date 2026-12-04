$ErrorActionPreference = 'Stop'
Push-Location (Split-Path -Parent $PSScriptRoot)
try {
    New-Item -ItemType Directory -Force build | Out-Null
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_ec_flash_protect.c src/ec_flash_protect.c -o build/test-ec-flash-protect.exe
    if ($LASTEXITCODE -ne 0) { throw 'EC flash protection build failed' }
    & ./build/test-ec-flash-protect.exe
    if ($LASTEXITCODE -ne 0) { throw 'EC flash protection tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_ec_flash_protect_command.c src/ec_flash_protect.c src/ec_read_commands.c -o build/test-ec-flash-protect-command.exe
    if ($LASTEXITCODE -ne 0) { throw 'EC flash protection command build failed' }
    & ./build/test-ec-flash-protect-command.exe
    if ($LASTEXITCODE -ne 0) { throw 'EC flash protection command tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_ps2_mouse.c src/ps2_mouse.c -o build/test-ps2-mouse.exe
    if ($LASTEXITCODE -ne 0) { throw 'PS/2 mouse build failed' }
    & ./build/test-ps2-mouse.exe
    if ($LASTEXITCODE -ne 0) { throw 'PS/2 mouse tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_w25x40.c src/w25x40.c -o build/test-w25x40.exe
    if ($LASTEXITCODE -ne 0) { throw 'W25X40 array/protection build failed' }
    & ./build/test-w25x40.exe
    if ($LASTEXITCODE -ne 0) { throw 'W25X40 array/protection tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_ec_flash_info.c src/ec_read_commands.c src/ec_flash_protect.c -o build/test-ec-flash-info.exe
    if ($LASTEXITCODE -ne 0) { throw 'EC flash geometry build failed' }
    & ./build/test-ec-flash-info.exe
    if ($LASTEXITCODE -ne 0) { throw 'EC flash geometry tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_ec_version.c src/ec_version.c -o build/test-ec-version.exe
    if ($LASTEXITCODE -ne 0) { throw 'EC version build failed' }
    & ./build/test-ec-version.exe
    if ($LASTEXITCODE -ne 0) { throw 'EC version tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_ec_pd_hash.c src/ec_pd_hash.c -o build/test-ec-pd-hash.exe
    if ($LASTEXITCODE -ne 0) { throw 'EC PD hash build failed' }
    & ./build/test-ec-pd-hash.exe
    if ($LASTEXITCODE -ne 0) { throw 'EC PD hash tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_ec_pd_discovery.c src/ec_pd_discovery.c -o build/test-ec-pd-discovery.exe
    if ($LASTEXITCODE -ne 0) { throw 'EC PD discovery build failed' }
    & ./build/test-ec-pd-discovery.exe
    if ($LASTEXITCODE -ne 0) { throw 'EC PD discovery tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_ec_pd_power.c src/ec_pd_power.c -o build/test-ec-pd-power.exe
    if ($LASTEXITCODE -ne 0) { throw 'EC PD power build failed' }
    & ./build/test-ec-pd-power.exe
    if ($LASTEXITCODE -ne 0) { throw 'EC PD power tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_ec_console.c src/ec_console.c -o build/test-ec-console.exe
    if ($LASTEXITCODE -ne 0) { throw 'EC console build failed' }
    & ./build/test-ec-console.exe
    if ($LASTEXITCODE -ne 0) { throw 'EC console tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_ec_panic.c src/ec_panic.c -o build/test-ec-panic.exe
    if ($LASTEXITCODE -ne 0) { throw 'EC panic build failed' }
    & ./build/test-ec-panic.exe
    if ($LASTEXITCODE -ne 0) { throw 'EC panic tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_ec_pd_identity.c src/ec_pd_identity.c -o build/test-ec-pd-identity.exe
    if ($LASTEXITCODE -ne 0) { throw 'EC PD identity build failed' }
    & ./build/test-ec-pd-identity.exe
    if ($LASTEXITCODE -ne 0) { throw 'EC PD identity tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_ec_motion.c src/ec_motion.c -o build/test-ec-motion.exe
    if ($LASTEXITCODE -ne 0) { throw 'EC motion build failed' }
    & ./build/test-ec-motion.exe
    if ($LASTEXITCODE -ne 0) { throw 'EC motion tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_ec_events.c src/ec_events.c -o build/test-ec-events.exe
    if ($LASTEXITCODE -ne 0) { throw 'EC event state build failed' }
    & ./build/test-ec-events.exe
    if ($LASTEXITCODE -ne 0) { throw 'EC event state tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_ec_lpc.c src/ec_lpc.c src/ec_host_packet.c -o build/test-ec-lpc.exe
    if ($LASTEXITCODE -ne 0) { throw 'EC LPC build failed' }
    & ./build/test-ec-lpc.exe
    if ($LASTEXITCODE -ne 0) { throw 'EC LPC tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_ec_host_packet.c src/ec_host_packet.c -o build/test-ec-host-packet.exe
    if ($LASTEXITCODE -ne 0) { throw 'EC packet build failed' }
    & ./build/test-ec-host-packet.exe
    if ($LASTEXITCODE -ne 0) { throw 'EC packet tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_ps2_keyboard.c src/ps2_keyboard.c -o build/test-ps2-keyboard.exe
    if ($LASTEXITCODE -ne 0) { throw 'PS/2 build failed' }
    & ./build/test-ps2-keyboard.exe
    if ($LASTEXITCODE -ne 0) { throw 'PS/2 tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_ps2_aux.c src/ps2_keyboard.c -o build/test-ps2-aux.exe
    if ($LASTEXITCODE -ne 0) { throw 'PS/2 AUX build failed' }
    & ./build/test-ps2-aux.exe
    if ($LASTEXITCODE -ne 0) { throw 'PS/2 AUX tests failed' }

    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_firmware_identity.c src/firmware.c src/boot.c -o build/test-firmware-identity.exe
    if ($LASTEXITCODE -ne 0) { throw 'Firmware identity build failed' }
    & ./build/test-firmware-identity.exe
    if ($LASTEXITCODE -ne 0) { throw 'Firmware identity tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_win_display.c src/win_display.c -luser32 -lgdi32 -o build/test-win-display.exe
    if ($LASTEXITCODE -ne 0) { throw 'Windows presenter build failed' }
    & ./build/test-win-display.exe
    if ($LASTEXITCODE -ne 0) { throw 'Windows presenter tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude -Idevices/udl tests/component/test_udl_transfer.c devices/udl/udl_transfer.c -o build/test-udl-transfer.exe
    if ($LASTEXITCODE -ne 0) { throw 'UDL transfer build failed' }
    & ./build/test-udl-transfer.exe
    if ($LASTEXITCODE -ne 0) { throw 'UDL transfer tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude -Idevices/virtio_gpu tests/component/test_virtio_gpu_control.c devices/virtio_gpu/virtio_gpu_control.c devices/virtio_gpu/virtio_gpu_pci.c devices/virtio_gpu/virtio_common.c devices/virtio_gpu/virtio_split.c src/pci_memory_bar.c devices/virtio_gpu/virtio_gpu_2d.c devices/virtio_gpu/virtio_gpu_edid.c -o build/test-virtio-gpu-control.exe
    if ($LASTEXITCODE -ne 0) { throw 'VirtIO GPU control build failed' }
    & ./build/test-virtio-gpu-control.exe
    if ($LASTEXITCODE -ne 0) { throw 'VirtIO GPU control tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude -Idevices/virtio_gpu tests/component/test_virtio_gpu_2d.c devices/virtio_gpu/virtio_gpu_2d.c -o build/test-virtio-gpu-2d.exe
    if ($LASTEXITCODE -ne 0) { throw 'VirtIO GPU 2D core build failed' }
    & ./build/test-virtio-gpu-2d.exe
    if ($LASTEXITCODE -ne 0) { throw 'VirtIO GPU 2D core tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude -Idevices/virtio_gpu tests/component/test_virtio_gpu_cursor.c devices/virtio_gpu/virtio_gpu_2d.c -o build/test-virtio-gpu-cursor.exe
    if ($LASTEXITCODE -ne 0) { throw 'VirtIO GPU cursor core build failed' }
    & ./build/test-virtio-gpu-cursor.exe
    if ($LASTEXITCODE -ne 0) { throw 'VirtIO GPU cursor core tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude -Idevices/virtio_gpu tests/component/test_virtio_gpu_edid.c devices/virtio_gpu/virtio_gpu_edid.c -o build/test-virtio-gpu-edid.exe
    if ($LASTEXITCODE -ne 0) { throw 'VirtIO GPU EDID build failed' }
    & ./build/test-virtio-gpu-edid.exe
    if ($LASTEXITCODE -ne 0) { throw 'VirtIO GPU EDID tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude -Idevices/virtio_gpu tests/component/test_virtio_gpu_pci.c devices/virtio_gpu/virtio_gpu_pci.c devices/virtio_gpu/virtio_common.c devices/virtio_gpu/virtio_split.c src/pci_memory_bar.c src/legacy.c -o build/test-virtio-gpu-pci.exe
    if ($LASTEXITCODE -ne 0) { throw 'VirtIO GPU PCI build failed' }
    & ./build/test-virtio-gpu-pci.exe
    if ($LASTEXITCODE -ne 0) { throw 'VirtIO GPU PCI tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude -Idevices/virtio_gpu tests/component/test_virtio_common.c devices/virtio_gpu/virtio_common.c devices/virtio_gpu/virtio_split.c -o build/test-virtio-common.exe
    if ($LASTEXITCODE -ne 0) { throw 'VirtIO common configuration build failed' }
    & ./build/test-virtio-common.exe
    if ($LASTEXITCODE -ne 0) { throw 'VirtIO common configuration tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude -Idevices/virtio_gpu -Idevices/virtio_net tests/test_virtio_net.c devices/virtio_net/virtio_net.c devices/virtio_net/virtio_net_pci.c devices/virtio_gpu/virtio_common.c devices/virtio_gpu/virtio_split.c src/pci_memory_bar.c -o build/test-virtio-net.exe
    if ($LASTEXITCODE -ne 0) { throw 'VirtIO-net device model build failed' }
    & ./build/test-virtio-net.exe
    if ($LASTEXITCODE -ne 0) { throw 'VirtIO-net device model tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror tests/test_virtio_net_runtime.c -o build/test-virtio-net-runtime.exe
    if ($LASTEXITCODE -ne 0) { throw 'VirtIO-net runtime profile test build failed' }
    & ./build/test-virtio-net-runtime.exe
    if ($LASTEXITCODE -ne 0) { throw 'VirtIO-net runtime profile tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror tests/test_sdhci_emmc.c devices/sdhci/sdhci_emmc.c devices/storage/disk_backend.c -o build/test-sdhci-emmc.exe
    if ($LASTEXITCODE -ne 0) { throw 'SDHCI eMMC model build failed' }
    & ./build/test-sdhci-emmc.exe
    if ($LASTEXITCODE -ne 0) { throw 'SDHCI eMMC model tests failed' }
    & python tools/check_virtio_pci_source.py
    if ($LASTEXITCODE -ne 0) { throw 'Original Eve VirtIO PCI source contract failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude -Idevices/virtio_gpu tests/component/test_virtio_split.c devices/virtio_gpu/virtio_split.c -o build/test-virtio-split.exe
    if ($LASTEXITCODE -ne 0) { throw 'VirtIO split queue build failed' }
    & ./build/test-virtio-split.exe
    if ($LASTEXITCODE -ne 0) { throw 'VirtIO split queue tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_intel_idma.c src/intel_idma.c src/intel_idma_chain.c src/intel_idma_block.c src/intel_idma_irq.c -o build/test-intel-idma.exe
    if ($LASTEXITCODE -ne 0) { throw 'Intel IDMA register model build failed' }
    & ./build/test-intel-idma.exe
    if ($LASTEXITCODE -ne 0) { throw 'Intel IDMA register model tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_intel_idma_chain.c src/intel_idma_chain.c src/intel_idma_block.c -o build/test-intel-idma-chain.exe
    if ($LASTEXITCODE -ne 0) { throw 'Intel IDMA chain build failed' }
    & ./build/test-intel-idma-chain.exe
    if ($LASTEXITCODE -ne 0) { throw 'Intel IDMA chain tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_intel_idma_block.c src/intel_idma_block.c -o build/test-intel-idma-block.exe
    if ($LASTEXITCODE -ne 0) { throw 'Intel IDMA block datapath build failed' }
    & ./build/test-intel-idma-block.exe
    if ($LASTEXITCODE -ne 0) { throw 'Intel IDMA block datapath tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_intel_idma_irq.c src/intel_idma_irq.c -o build/test-intel-idma-irq.exe
    if ($LASTEXITCODE -ne 0) { throw 'Intel IDMA interrupt bank build failed' }
    & ./build/test-intel-idma-irq.exe
    if ($LASTEXITCODE -ne 0) { throw 'Intel IDMA interrupt bank tests failed' }
    & python tests/test_link_ggc_finalizer.py
    if ($LASTEXITCODE -ne 0) { throw 'Original Link GGC finalizer probe failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_intel_reserved_layout.c -o build/test-intel-reserved-layout.exe
    if ($LASTEXITCODE -ne 0) { throw 'Intel reserved layout build failed' }
    & ./build/test-intel-reserved-layout.exe
    if ($LASTEXITCODE -ne 0) { throw 'Intel reserved layout tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_intel_ggc.c -o build/test-intel-ggc.exe
    if ($LASTEXITCODE -ne 0) { throw 'Intel GGC build failed' }
    & ./build/test-intel-ggc.exe
    if ($LASTEXITCODE -ne 0) { throw 'Intel GGC tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_intel_me_segment.c -o build/test-intel-me-segment.exe
    if ($LASTEXITCODE -ne 0) { throw 'Intel ME segment build failed' }
    & ./build/test-intel-me-segment.exe
    if ($LASTEXITCODE -ne 0) { throw 'Intel ME segment tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_intel_dram_view.c src/boot.c -o build/test-intel-dram-view.exe
    if ($LASTEXITCODE -ne 0) { throw 'Intel DRAM view build failed' }
    & ./build/test-intel-dram-view.exe
    if ($LASTEXITCODE -ne 0) { throw 'Intel DRAM view tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_intel_dram_boundaries.c -o build/test-intel-dram-boundaries.exe
    if ($LASTEXITCODE -ne 0) { throw 'Intel DRAM boundary build failed' }
    & ./build/test-intel-dram-boundaries.exe
    if ($LASTEXITCODE -ne 0) { throw 'Intel DRAM boundary tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_intel_soft_reset.c -o build/test-intel-soft-reset.exe
    if ($LASTEXITCODE -ne 0) { throw 'Intel soft-reset register build failed' }
    & ./build/test-intel-soft-reset.exe
    if ($LASTEXITCODE -ne 0) { throw 'Intel soft-reset register tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_link_target_cpuid.c -o build/test-link-target-cpuid.exe
    if ($LASTEXITCODE -ne 0) { throw 'Link target CPUID build failed' }
    & ./build/test-link-target-cpuid.exe
    if ($LASTEXITCODE -ne 0) { throw 'Link target CPUID tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_cpuid_osxsave.c -o build/test-cpuid-osxsave.exe
    if ($LASTEXITCODE -ne 0) { throw 'CPUID OSXSAVE policy build failed' }
    & ./build/test-cpuid-osxsave.exe
    if ($LASTEXITCODE -ne 0) { throw 'CPUID OSXSAVE policy tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_intel_rtc_ram.c -o build/test-intel-rtc-ram.exe
    if ($LASTEXITCODE -ne 0) { throw 'RTC RAM test build failed' }
    & ./build/test-intel-rtc-ram.exe
    if ($LASTEXITCODE -ne 0) { throw 'RTC RAM tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_intel_spi_clock.c -o build/test-intel-spi-clock.exe
    if ($LASTEXITCODE -ne 0) { throw 'SPI clock test build failed' }
    & ./build/test-intel-spi-clock.exe
    if ($LASTEXITCODE -ne 0) { throw 'SPI clock tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_intel_spi_descriptor.c -o build/test-intel-spi-descriptor.exe
    if ($LASTEXITCODE -ne 0) { throw 'SPI descriptor test build failed' }
    & ./build/test-intel-spi-descriptor.exe
    if ($LASTEXITCODE -ne 0) { throw 'SPI descriptor tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_intel_gcs.c -o build/test-intel-gcs.exe
    if ($LASTEXITCODE -ne 0) { throw 'Intel GCS test build failed' }
    & ./build/test-intel-gcs.exe
    if ($LASTEXITCODE -ne 0) { throw 'Intel GCS tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_intel_rcba.c -o build/test-intel-rcba.exe
    if ($LASTEXITCODE -ne 0) { throw 'Intel RCBA test build failed' }
    & ./build/test-intel-rcba.exe
    if ($LASTEXITCODE -ne 0) { throw 'Intel RCBA tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_intel_spi_rom.c -o build/test-intel-spi-rom.exe
    if ($LASTEXITCODE -ne 0) { throw 'Intel SPI ROM test build failed' }
    & ./build/test-intel-spi-rom.exe
    if ($LASTEXITCODE -ne 0) { throw 'Intel SPI ROM tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_invariant_tsc.c -o build/test-invariant-tsc.exe
    if ($LASTEXITCODE -ne 0) { throw 'Invariant TSC test build failed' }
    & ./build/test-invariant-tsc.exe
    if ($LASTEXITCODE -ne 0) { throw 'Invariant TSC tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_msi_message.c src/msi_message.c -o build/test-msi-message.exe
    if ($LASTEXITCODE -ne 0) { throw 'MSI message test build failed' }
    & ./build/test-msi-message.exe
    if ($LASTEXITCODE -ne 0) { throw 'MSI message tests failed' }
    & python tools/generate_dsdt.py --check
    if ($LASTEXITCODE -ne 0) { throw 'Generated firmware header is stale' }
    & python tools/prepare_tpm_profile.py
    if ($LASTEXITCODE -ne 0) { throw 'TPM profile preparation failed' }
    & .venv-tools/Scripts/cmake.exe --build downloads/tpm-native-build --target Tpm_CoreLib Tpm_PlatformLib -j 8
    if ($LASTEXITCODE -ne 0) { throw 'Pinned TPM dependency build failed; see docs/tpm-engine-build.md' }
    $t = 'downloads/ms-tpm-20-ref/TPMCmd'
    $gpuSources = @(
        'devices/i915/babymega_i915_identity.c',
        'devices/i915/atlas_i915_identity.c',
        'src/amd_gpu_probe.c','src/amd_gpu_apertures.c','src/amd_gpu_nbio.c','src/amd_gpu_regs.c',
        'src/amd_stoney_pci.c','src/amd_stoney_nbio.c','src/amd_stoney_dce.c',
        'src/amd_stoney_sdma.c','src/amd_stoney_sdma_ih_bridge.c','src/amd_stoney_smu.c',
        'src/amd_stoney_ih.c','src/amd_ih_controller.c','src/amd_ih_transport.c',
        'src/amd_sdma.c','src/amd_sdma_ring.c','src/pci_memory_bar.c'
    )
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude -Idevices/amdgpu tests/test_amd_stoney_pci.c src/amd_stoney_pci.c src/amd_stoney_nbio.c src/amd_stoney_dce.c src/amd_stoney_sdma.c src/amd_stoney_sdma_ih_bridge.c src/amd_stoney_smu.c src/amd_stoney_ih.c src/amd_ih_controller.c src/amd_ih_transport.c src/amd_sdma.c src/amd_sdma_ring.c src/pci_memory_bar.c -o build/test-amd-stoney-pci.exe
    if ($LASTEXITCODE -ne 0) { throw 'AMD Stoney PCI test build failed' }
    & ./build/test-amd-stoney-pci.exe
    if ($LASTEXITCODE -ne 0) { throw 'AMD Stoney PCI tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_amd_stoney_nbio.c src/amd_stoney_nbio.c -o build/test-amd-stoney-nbio.exe
    if ($LASTEXITCODE -ne 0) { throw 'AMD Stoney NBIO test build failed' }
    & ./build/test-amd-stoney-nbio.exe
    if ($LASTEXITCODE -ne 0) { throw 'AMD Stoney NBIO tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude -Idevices/amdgpu tests/test_amd_stoney_ih.c src/amd_stoney_ih.c -o build/test-amd-stoney-ih.exe
    if ($LASTEXITCODE -ne 0) { throw 'AMD Stoney IH test build failed' }
    & ./build/test-amd-stoney-ih.exe
    if ($LASTEXITCODE -ne 0) { throw 'AMD Stoney IH tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude -Idevices/amdgpu tests/test_amd_stoney_sdma.c src/amd_stoney_sdma.c src/amd_stoney_sdma_ih_bridge.c src/amd_ih_controller.c src/amd_ih_transport.c src/amd_sdma.c src/amd_sdma_ring.c -o build/test-amd-stoney-sdma.exe
    if ($LASTEXITCODE -ne 0) { throw 'AMD Stoney SDMA test build failed' }
    & ./build/test-amd-stoney-sdma.exe
    if ($LASTEXITCODE -ne 0) { throw 'AMD Stoney SDMA tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_amd_stoney_dce.c src/amd_stoney_dce.c -o build/test-amd-stoney-dce.exe
    if ($LASTEXITCODE -ne 0) { throw 'AMD Stoney DCE test build failed' }
    & ./build/test-amd-stoney-dce.exe
    if ($LASTEXITCODE -ne 0) { throw 'AMD Stoney DCE tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_amd_stoney_firmware.c src/amd_stoney_firmware.c -o build/test-amd-stoney-firmware.exe
    if ($LASTEXITCODE -ne 0) { throw 'AMD Stoney firmware manifest test build failed' }
    & ./build/test-amd-stoney-firmware.exe
    if ($LASTEXITCODE -ne 0) { throw 'AMD Stoney firmware manifest tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_amd_stoney_smu.c src/amd_stoney_smu.c -o build/test-amd-stoney-smu.exe
    if ($LASTEXITCODE -ne 0) { throw 'AMD Stoney SMU test build failed' }
    & ./build/test-amd-stoney-smu.exe
    if ($LASTEXITCODE -ne 0) { throw 'AMD Stoney SMU tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude -Idevices/amdgpu tests/test_amd_vfct.c src/amd_vfct.c -o build/test-amd-vfct.exe
    if ($LASTEXITCODE -ne 0) { throw 'AMD VFCT test build failed' }
    & ./build/test-amd-vfct.exe
    if ($LASTEXITCODE -ne 0) { throw 'AMD VFCT tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude -Idevices/amdgpu tests/test_amd_atom_bios.c src/amd_atom_bios.c -o build/test-amd-atom-bios.exe
    if ($LASTEXITCODE -ne 0) { throw 'AMD ATOM BIOS test build failed' }
    & ./build/test-amd-atom-bios.exe
    if ($LASTEXITCODE -ne 0) { throw 'AMD ATOM BIOS tests failed' }
    $gpuSources += 'src/gen8_ppgtt.c'
    $gpuSources += 'devices/virtio_gpu/virtio_gpu_edid.c'
    $gpuSources += @('src/kbl_display_domain.c','src/kbl_vblank_timeline.c','src/kbl_power_well.c','src/kbl_plane_latch.c','src/kbl_plane_fetch.c')
    $gpuSources += 'src/gen9_fences.c'
    $gpuSources += 'src/gen9_forcewake.c'
    $gpuSources += 'src/kbl_dpll_route.c'
    $gpuSources += 'src/eve_opregion.c'
    $ahciSources = @(
        'devices/ahci/link_ahci_profile.c','devices/ahci/ahci_hba.c','devices/ahci/ahci_pci.c',
        'devices/ahci/pch_sata_ports.c','devices/ahci/sata_phy.c',
        'devices/ahci/sata_handshake.c','devices/ahci/sata_oob.c','devices/ahci/ahci_port.c',
        'devices/ahci/ahci_engine.c','devices/ahci/ahci_issue.c','devices/ahci/ahci_nondata.c',
        'devices/ahci/ahci_control.c','devices/ahci/ahci_dma_read.c','devices/ahci/ahci_pio.c',
        'devices/ahci/ahci_command.c','devices/ahci/ahci_prdt.c','devices/ahci/ahci_receive.c',
        'devices/ahci/ahci_interrupt.c','devices/ahci/ata_device.c','devices/ahci/ata_disk.c'
    )
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_ahci_reset_chain.c src/ahci_hba.c src/ahci_pci.c src/pch_sata_ports.c src/pci_memory_bar.c src/sata_phy.c src/sata_handshake.c src/sata_oob.c src/ahci_port.c src/ahci_engine.c src/ahci_issue.c src/ahci_nondata.c src/ahci_control.c src/ahci_dma_read.c src/ahci_pio.c src/ahci_command.c src/ahci_prdt.c src/ahci_receive.c src/ahci_interrupt.c src/ata_device.c src/ata_disk.c src/disk_backend.c src/boot.c -o build/test-ahci-reset-chain.exe
    if ($LASTEXITCODE -ne 0) { throw "AHCI reset chain build failed" }
    & ./build/test-ahci-reset-chain.exe
    if ($LASTEXITCODE -ne 0) { throw "AHCI reset chain test failed" }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude -Idevices/ahci -Idevices/pci tests/test_link_ahci_profile.c devices/ahci/link_ahci_profile.c devices/ahci/ahci_hba.c devices/ahci/ahci_pci.c devices/ahci/pch_sata_ports.c src/pci_memory_bar.c devices/ahci/sata_phy.c devices/ahci/sata_handshake.c devices/ahci/sata_oob.c devices/ahci/ahci_port.c devices/ahci/ahci_engine.c devices/ahci/ahci_issue.c devices/ahci/ahci_nondata.c devices/ahci/ahci_control.c devices/ahci/ahci_dma_read.c devices/ahci/ahci_pio.c devices/ahci/ahci_command.c devices/ahci/ahci_prdt.c devices/ahci/ahci_receive.c devices/ahci/ahci_interrupt.c devices/ahci/ata_device.c devices/ahci/ata_disk.c devices/storage/disk_backend.c src/boot.c -o build/test-link-ahci-profile.exe
    if ($LASTEXITCODE -ne 0) { throw 'Link AHCI PCI profile build failed' }
    & ./build/test-link-ahci-profile.exe
    if ($LASTEXITCODE -ne 0) { throw 'Link AHCI PCI profile test failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude -Idevices/ahci -Idevices/pci tests/test_whp_ahci.c @ahciSources src/pci_memory_bar.c devices/storage/disk_backend.c src/boot.c src/legacy.c devices/pci/msi_message.c -lwinhvplatform -lwinhvemulation -o build/test-whp-ahci-link.exe
    if ($LASTEXITCODE -ne 0) { throw 'WHP Link AHCI synthetic guest build failed' }
    & ./build/test-whp-ahci-link.exe
    if ($LASTEXITCODE -ne 0) { throw 'WHP Link AHCI synthetic guest failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_ahci_retry.c src/ahci_hba.c src/ahci_pci.c src/pch_sata_ports.c src/pci_memory_bar.c src/sata_phy.c src/sata_handshake.c src/sata_oob.c src/ahci_port.c src/ahci_engine.c src/ahci_issue.c src/ahci_nondata.c src/ahci_control.c src/ahci_dma_read.c src/ahci_pio.c src/ahci_command.c src/ahci_prdt.c src/ahci_receive.c src/ahci_interrupt.c src/ata_device.c src/ata_disk.c src/disk_backend.c src/boot.c -o build/test-ahci-retry.exe
    if ($LASTEXITCODE -ne 0) { throw 'AHCI retry build failed' }
    & ./build/test-ahci-retry.exe
    if ($LASTEXITCODE -ne 0) { throw 'AHCI retry test failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_ahci_pci_retry.c src/ahci_hba.c src/ahci_pci.c src/pch_sata_ports.c src/pci_memory_bar.c src/sata_phy.c src/sata_handshake.c src/sata_oob.c src/ahci_port.c src/ahci_engine.c src/ahci_issue.c src/ahci_nondata.c src/ahci_control.c src/ahci_dma_read.c src/ahci_pio.c src/ahci_command.c src/ahci_prdt.c src/ahci_receive.c src/ahci_interrupt.c src/ata_device.c src/ata_disk.c src/disk_backend.c src/boot.c -o build/test-ahci-pci-retry.exe
    if ($LASTEXITCODE -ne 0) { throw 'PCI retry build failed' }
    & ./build/test-ahci-pci-retry.exe
    if ($LASTEXITCODE -ne 0) { throw 'PCI retry test failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tools/whp_link_bar_probe.c src/ahci_hba.c src/ahci_pci.c src/pch_sata_ports.c src/pci_memory_bar.c src/sata_phy.c src/sata_handshake.c src/sata_oob.c src/ahci_port.c src/ahci_engine.c src/ahci_issue.c src/ahci_nondata.c src/ahci_control.c src/ahci_dma_read.c src/ahci_pio.c src/ahci_command.c src/ahci_prdt.c src/ahci_receive.c src/ahci_interrupt.c src/ata_device.c src/ata_disk.c src/disk_backend.c src/boot.c -lwinhvplatform -o build/whp-link-bar-probe.exe
    if ($LASTEXITCODE -ne 0) { throw 'Original BAR probe build failed' }
    & python tests/test_link_bar_callback.py
    if ($LASTEXITCODE -ne 0) { throw 'Original BAR probe failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror tools/whp_link_domain_probe.c -lwinhvplatform -o build/whp-link-domain-probe.exe
    if ($LASTEXITCODE -ne 0) { throw 'Original domain probe build failed' }
    & python tests/test_link_domain_callback.py
    if ($LASTEXITCODE -ne 0) { throw 'Original domain probe failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tools/whp_link_resources_probe.c src/ahci_hba.c src/ahci_pci.c src/pch_sata_ports.c src/pci_memory_bar.c src/sata_phy.c src/sata_handshake.c src/sata_oob.c src/ahci_port.c src/ahci_engine.c src/ahci_issue.c src/ahci_nondata.c src/ahci_control.c src/ahci_dma_read.c src/ahci_pio.c src/ahci_command.c src/ahci_prdt.c src/ahci_receive.c src/ahci_interrupt.c src/ata_device.c src/ata_disk.c src/disk_backend.c src/boot.c -lwinhvplatform -o build/whp-link-resources-probe.exe
    if ($LASTEXITCODE -ne 0) { throw 'Original resources probe build failed' }
    & python tests/test_link_resources_callback.py
    if ($LASTEXITCODE -ne 0) { throw 'Original resources probe failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_ahci_capabilities.c src/ahci_hba.c src/ahci_pci.c src/pch_sata_ports.c src/pci_memory_bar.c src/sata_phy.c src/sata_handshake.c src/sata_oob.c src/ahci_port.c src/ahci_engine.c src/ahci_issue.c src/ahci_nondata.c src/ahci_control.c src/ahci_dma_read.c src/ahci_pio.c src/ahci_command.c src/ahci_prdt.c src/ahci_receive.c src/ahci_interrupt.c src/ata_device.c src/ata_disk.c src/disk_backend.c src/boot.c -o build/test-ahci-capabilities.exe
    if ($LASTEXITCODE -ne 0) { throw 'PCI capabilities build failed' }
    & ./build/test-ahci-capabilities.exe
    if ($LASTEXITCODE -ne 0) { throw 'PCI capabilities test failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_ahci_bar_discovery.c src/ahci_hba.c src/ahci_pci.c src/pch_sata_ports.c src/pci_memory_bar.c src/sata_phy.c src/sata_handshake.c src/sata_oob.c src/ahci_port.c src/ahci_engine.c src/ahci_issue.c src/ahci_nondata.c src/ahci_control.c src/ahci_dma_read.c src/ahci_pio.c src/ahci_command.c src/ahci_prdt.c src/ahci_receive.c src/ahci_interrupt.c src/ata_device.c src/ata_disk.c src/disk_backend.c src/boot.c -o build/test-ahci-bar-discovery.exe
    if ($LASTEXITCODE -ne 0) { throw 'PCI BAR discovery build failed' }
    & ./build/test-ahci-bar-discovery.exe
    if ($LASTEXITCODE -ne 0) { throw 'PCI BAR discovery test failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_ahci_status.c src/ahci_hba.c src/ahci_pci.c src/pch_sata_ports.c src/pci_memory_bar.c src/sata_phy.c src/sata_handshake.c src/sata_oob.c src/ahci_port.c src/ahci_engine.c src/ahci_issue.c src/ahci_nondata.c src/ahci_control.c src/ahci_dma_read.c src/ahci_pio.c src/ahci_command.c src/ahci_prdt.c src/ahci_receive.c src/ahci_interrupt.c src/ata_device.c src/ata_disk.c src/disk_backend.c src/boot.c -o build/test-ahci-status.exe
    if ($LASTEXITCODE -ne 0) { throw 'PCI status build failed' }
    & ./build/test-ahci-status.exe
    if ($LASTEXITCODE -ne 0) { throw 'PCI status test failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_ahci_identify.c src/ahci_hba.c src/ahci_pci.c src/pch_sata_ports.c src/pci_memory_bar.c src/sata_phy.c src/sata_handshake.c src/sata_oob.c src/ahci_port.c src/ahci_engine.c src/ahci_issue.c src/ahci_nondata.c src/ahci_control.c src/ahci_dma_read.c src/ahci_pio.c src/ahci_command.c src/ahci_prdt.c src/ahci_receive.c src/ahci_interrupt.c src/ata_device.c src/ata_disk.c src/disk_backend.c src/boot.c -o build/test-ahci-identify.exe
    if ($LASTEXITCODE -ne 0) { throw "ahci_identify build failed" }
    & ./build/test-ahci-identify.exe
    if ($LASTEXITCODE -ne 0) { throw "ahci_identify tests failed" }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_ata_identify.c src/ata_device.c src/ahci_command.c src/ahci_prdt.c src/ata_disk.c src/disk_backend.c src/boot.c -o build/test-ata-identify.exe
    if ($LASTEXITCODE -ne 0) { throw "ata_identify build failed" }
    & ./build/test-ata-identify.exe
    if ($LASTEXITCODE -ne 0) { throw "ata_identify tests failed" }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude -Idevices/acpi tests/test_acpi_pm_timer.c devices/acpi/acpi_pm_timer.c -o build/test-acpi-pm-timer.exe
    if ($LASTEXITCODE -ne 0) { throw 'ACPI PM timer test build failed' }
    & ./build/test-acpi-pm-timer.exe
    if ($LASTEXITCODE -ne 0) { throw 'ACPI PM timer tests failed' }
    & clang -std=c17 -O2 -g -Wall -Wextra -Werror -Iinclude -Idevices/virtio_gpu -Idevices/virtio_net -Idevices/ahci src/windows.c src/kbl_gpu_pci.c src/gen9_gtt_window.c src/gen9_gtt.c src/ec_flash_protect.c src/ec_version.c src/ec_pd_hash.c src/ec_pd_discovery.c src/ec_pd_power.c src/ec_console.c src/ec_panic.c src/ec_pd_identity.c src/ec_motion.c src/ec_eve_profile.c src/ec_events.c src/ec_lpc.c src/ec_host_packet.c src/ec_read_commands.c src/ps2_keyboard.c src/ps2_mouse.c src/win_display.c devices/virtio_gpu/virtio_gpu_control.c devices/virtio_gpu/virtio_gpu_2d.c devices/virtio_gpu/virtio_gpu_pci.c devices/virtio_gpu/virtio_common.c devices/virtio_gpu/virtio_split.c devices/virtio_net/virtio_net.c devices/virtio_net/virtio_net_pci.c devices/net/virtio_npcap_backend.c devices/net/virtio_host_rx.c devices/net/ethernet_rx_filter.c devices/net/windows_nic_link.c src/e1000_bus.c src/e1000_rx_control.c src/e1000_rx_completion.c src/e1000_rx_dma.c src/e1000_tx_completion.c src/e1000_tx_dma.c src/e1000_mdic.c src/e1000_filter.c src/e1000_identity.c src/e1000_eecd.c src/microwire93.c src/e1000_interrupt.c @gpuSources @ahciSources src/uart.c src/boot.c src/legacy.c src/nvme.c src/disk_backend.c src/firmware.c devices/acpi/acpi_pm_timer.c src/amd_spi.c src/spi_nor.c src/dw_i2c.c src/amd_gpio.c src/cr50.c src/cr50_i2c.c src/tpm_engine.c src/tpm_store.c src/tpm_boot.c "-I$t/Platform/include" "-I$t/tpm/include" "-I$t/tpm/include/public" "-I$t/TpmConfiguration" '-Wl,--start-group' downloads/tpm-native-build/Platform/libTpm_PlatformLib.a downloads/tpm-native-build/tpm/src/libTpm_CoreLib.a downloads/tpm-native-build/tpm/cryptolibs/TpmBigNum/libTpm_CryptoLib_TpmBigNum.a downloads/tpm-native-build/tpm/cryptolib_Ossl/libTpm_CryptoLib_Math_Ossl.a downloads/openssl-3.5.9/libcrypto.a '-Wl,--end-group' -lws2_32 -lcrypt32 -ladvapi32 -lbcrypt -lwinpthread -static -lwinhvplatform -lwinhvemulation -luser32 -lgdi32 -liphlpapi -o build/cros-box.exe
    if ($LASTEXITCODE -ne 0) { throw 'Windows build failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_disk_backend.c src/disk_backend.c -o build/test-disk-backend.exe
    if ($LASTEXITCODE -ne 0) { throw 'Disk backend test build failed' }
    & ./build/test-disk-backend.exe
    if ($LASTEXITCODE -ne 0) { throw 'Disk backend tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_sata_oob.c src/sata_oob.c -o build/test-sata-oob.exe
    if ($LASTEXITCODE -ne 0) { throw 'SATA OOB test build failed' }
    & ./build/test-sata-oob.exe
    if ($LASTEXITCODE -ne 0) { throw 'SATA OOB tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_sata_handshake.c src/sata_handshake.c src/sata_oob.c -o build/test-sata-handshake.exe
    if ($LASTEXITCODE -ne 0) { throw 'SATA handshake test build failed' }
    & ./build/test-sata-handshake.exe
    if ($LASTEXITCODE -ne 0) { throw 'SATA handshake tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_sata_phy.c src/sata_phy.c src/sata_handshake.c src/sata_oob.c -o build/test-sata-phy.exe
    if ($LASTEXITCODE -ne 0) { throw 'SATA PHY test build failed' }
    & ./build/test-sata-phy.exe
    if ($LASTEXITCODE -ne 0) { throw 'SATA PHY tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_ahci_prdt.c src/ahci_prdt.c src/boot.c -o build/test-ahci-prdt.exe
    if ($LASTEXITCODE -ne 0) { throw 'AHCI PRDT test build failed' }
    & ./build/test-ahci-prdt.exe
    if ($LASTEXITCODE -ne 0) { throw 'AHCI PRDT tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_ahci_command.c src/ahci_command.c src/ahci_prdt.c src/boot.c -o build/test-ahci-command.exe
    if ($LASTEXITCODE -ne 0) { throw 'AHCI command test build failed' }
    & ./build/test-ahci-command.exe
    if ($LASTEXITCODE -ne 0) { throw 'AHCI command tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_ahci_receive.c src/ahci_receive.c src/boot.c -o build/test-ahci-receive.exe
    if ($LASTEXITCODE -ne 0) { throw 'AHCI receive test build failed' }
    & ./build/test-ahci-receive.exe
    if ($LASTEXITCODE -ne 0) { throw 'AHCI receive tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_ahci_control.c src/ahci_control.c src/ahci_receive.c src/ata_device.c src/ahci_command.c src/ahci_prdt.c src/ata_disk.c src/disk_backend.c src/boot.c -o build/test-ahci-control.exe
    if ($LASTEXITCODE -ne 0) { throw 'AHCI control test build failed' }
    & ./build/test-ahci-control.exe
    if ($LASTEXITCODE -ne 0) { throw 'AHCI control tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_ahci_dma_read.c src/ahci_dma_read.c src/ahci_pio.c src/ahci_command.c src/ahci_prdt.c src/ahci_receive.c src/ahci_interrupt.c src/ata_device.c src/ata_disk.c src/disk_backend.c src/boot.c -o build/test-ahci-dma-read.exe
    if ($LASTEXITCODE -ne 0) { throw 'AHCI DMA read integration build failed' }
    & ./build/test-ahci-dma-read.exe
    if ($LASTEXITCODE -ne 0) { throw 'AHCI DMA read integration failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_ahci_issue.c src/ahci_issue.c src/ahci_nondata.c src/ahci_control.c src/ahci_dma_read.c src/ahci_pio.c src/ahci_command.c src/ahci_prdt.c src/ahci_receive.c src/ata_device.c src/ata_disk.c src/disk_backend.c src/boot.c -o build/test-ahci-issue.exe
    if ($LASTEXITCODE -ne 0) { throw 'AHCI issue integration build failed' }
    & ./build/test-ahci-issue.exe
    if ($LASTEXITCODE -ne 0) { throw 'AHCI issue integration failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_ahci_engine.c src/ahci_engine.c src/ahci_issue.c src/ahci_nondata.c src/ahci_control.c src/ahci_dma_read.c src/ahci_pio.c src/ahci_command.c src/ahci_prdt.c src/ahci_receive.c src/ata_device.c src/ata_disk.c src/disk_backend.c src/boot.c -o build/test-ahci-engine.exe
    if ($LASTEXITCODE -ne 0) { throw 'AHCI engine integration build failed' }
    & ./build/test-ahci-engine.exe
    if ($LASTEXITCODE -ne 0) { throw 'AHCI engine integration failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_ahci_port.c src/ahci_port.c src/ahci_engine.c src/ahci_issue.c src/ahci_nondata.c src/ahci_control.c src/ahci_dma_read.c src/ahci_pio.c src/ahci_command.c src/ahci_prdt.c src/ahci_receive.c src/ahci_interrupt.c src/ata_device.c src/ata_disk.c src/disk_backend.c src/boot.c -o build/test-ahci-port.exe
    if ($LASTEXITCODE -ne 0) { throw 'AHCI port test build failed' }
    & ./build/test-ahci-port.exe
    if ($LASTEXITCODE -ne 0) { throw 'AHCI port tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_ahci_io.c src/ahci_pci.c src/pch_sata_ports.c src/pci_memory_bar.c src/ahci_hba.c src/sata_phy.c src/sata_handshake.c src/sata_oob.c src/ahci_port.c src/ahci_engine.c src/ahci_issue.c src/ahci_nondata.c src/ahci_control.c src/ahci_dma_read.c src/ahci_pio.c src/ahci_command.c src/ahci_prdt.c src/ahci_receive.c src/ahci_interrupt.c src/ata_device.c src/ata_disk.c src/disk_backend.c src/boot.c -o build/test-ahci-io.exe
    if ($LASTEXITCODE -ne 0) { throw 'AHCI indexed I/O build failed' }
    & ./build/test-ahci-io.exe
    if ($LASTEXITCODE -ne 0) { throw 'AHCI indexed I/O tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_ahci_pcs.c src/ahci_pci.c src/pch_sata_ports.c src/pci_memory_bar.c src/ahci_hba.c src/sata_phy.c src/sata_handshake.c src/sata_oob.c src/ahci_port.c src/ahci_engine.c src/ahci_issue.c src/ahci_nondata.c src/ahci_control.c src/ahci_dma_read.c src/ahci_pio.c src/ahci_command.c src/ahci_prdt.c src/ahci_receive.c src/ahci_interrupt.c src/ata_device.c src/ata_disk.c src/disk_backend.c src/boot.c -o build/test-ahci-pcs.exe
    if ($LASTEXITCODE -ne 0) { throw 'AHCI PCS handoff build failed' }
    & ./build/test-ahci-pcs.exe
    if ($LASTEXITCODE -ne 0) { throw 'AHCI PCS handoff tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_ahci_power.c src/ahci_pci.c src/pch_sata_ports.c src/pci_memory_bar.c src/ahci_hba.c src/sata_phy.c src/sata_handshake.c src/sata_oob.c src/ahci_port.c src/ahci_engine.c src/ahci_issue.c src/ahci_nondata.c src/ahci_control.c src/ahci_dma_read.c src/ahci_pio.c src/ahci_command.c src/ahci_prdt.c src/ahci_receive.c src/ahci_interrupt.c src/ata_device.c src/ata_disk.c src/disk_backend.c src/boot.c -o build/test-ahci-power.exe
    if ($LASTEXITCODE -ne 0) { throw 'AHCI power build failed' }
    & ./build/test-ahci-power.exe
    if ($LASTEXITCODE -ne 0) { throw 'AHCI power tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_ahci_mode.c src/ahci_pci.c src/pch_sata_ports.c src/pci_memory_bar.c src/ahci_hba.c src/sata_phy.c src/sata_handshake.c src/sata_oob.c src/ahci_port.c src/ahci_engine.c src/ahci_issue.c src/ahci_nondata.c src/ahci_control.c src/ahci_dma_read.c src/ahci_pio.c src/ahci_command.c src/ahci_prdt.c src/ahci_receive.c src/ahci_interrupt.c src/ata_device.c src/ata_disk.c src/disk_backend.c src/boot.c -o build/test-ahci-mode.exe
    if ($LASTEXITCODE -ne 0) { throw 'AHCI mode build failed' }
    & ./build/test-ahci-mode.exe
    if ($LASTEXITCODE -ne 0) { throw 'AHCI mode tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_ahci_hba.c src/ahci_hba.c src/sata_phy.c src/sata_handshake.c src/sata_oob.c src/ahci_port.c src/ahci_engine.c src/ahci_issue.c src/ahci_nondata.c src/ahci_control.c src/ahci_dma_read.c src/ahci_pio.c src/ahci_command.c src/ahci_prdt.c src/ahci_receive.c src/ahci_interrupt.c src/ata_device.c src/ata_disk.c src/disk_backend.c src/boot.c -o build/test-ahci-hba.exe
    if ($LASTEXITCODE -ne 0) { throw 'AHCI global routing build failed' }
    & ./build/test-ahci-hba.exe
    if ($LASTEXITCODE -ne 0) { throw 'AHCI global routing tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_ahci_pio28.c src/ahci_hba.c src/sata_phy.c src/sata_handshake.c src/sata_oob.c src/ahci_port.c src/ahci_engine.c src/ahci_issue.c src/ahci_nondata.c src/ahci_control.c src/ahci_dma_read.c src/ahci_pio.c src/ahci_command.c src/ahci_prdt.c src/ahci_receive.c src/ahci_interrupt.c src/ata_device.c src/ata_disk.c src/disk_backend.c src/boot.c -o build/test-ahci-pio28.exe
    if ($LASTEXITCODE -ne 0) { throw 'Legacy PIO build failed' }
    & ./build/test-ahci-pio28.exe
    if ($LASTEXITCODE -ne 0) { throw 'Legacy PIO tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_ahci_pci.c src/ahci_pci.c src/pch_sata_ports.c src/pci_memory_bar.c src/ahci_hba.c src/sata_phy.c src/sata_handshake.c src/sata_oob.c src/ahci_port.c src/ahci_engine.c src/ahci_issue.c src/ahci_nondata.c src/ahci_control.c src/ahci_dma_read.c src/ahci_pio.c src/ahci_command.c src/ahci_prdt.c src/ahci_receive.c src/ahci_interrupt.c src/ata_device.c src/ata_disk.c src/disk_backend.c src/boot.c -o build/test-ahci-pci.exe
    if ($LASTEXITCODE -ne 0) { throw 'AHCI PCI bridge build failed' }
    & ./build/test-ahci-pci.exe
    if ($LASTEXITCODE -ne 0) { throw 'AHCI PCI bridge tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_ahci_pci_msi.c src/ahci_pci.c src/pch_sata_ports.c src/pci_memory_bar.c src/ahci_hba.c src/sata_phy.c src/sata_handshake.c src/sata_oob.c src/ahci_port.c src/ahci_engine.c src/ahci_issue.c src/ahci_nondata.c src/ahci_control.c src/ahci_dma_read.c src/ahci_pio.c src/ahci_command.c src/ahci_prdt.c src/ahci_receive.c src/ahci_interrupt.c src/ata_device.c src/ata_disk.c src/disk_backend.c src/boot.c -o build/test-ahci-pci-msi.exe
    if ($LASTEXITCODE -ne 0) { throw 'AHCI PCI MSI build failed' }
    & ./build/test-ahci-pci-msi.exe
    if ($LASTEXITCODE -ne 0) { throw 'AHCI PCI MSI tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_pch_sata_ports.c src/pch_sata_ports.c -o build/test-pch-sata-ports.exe
    if ($LASTEXITCODE -ne 0) { throw 'PCH SATA port test build failed' }
    & ./build/test-pch-sata-ports.exe
    if ($LASTEXITCODE -ne 0) { throw 'PCH SATA port tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_ahci_interrupt.c src/ahci_interrupt.c src/ahci_receive.c src/boot.c -o build/test-ahci-interrupt.exe
    if ($LASTEXITCODE -ne 0) { throw 'AHCI interrupt test build failed' }
    & ./build/test-ahci-interrupt.exe
    if ($LASTEXITCODE -ne 0) { throw 'AHCI interrupt tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_ahci_pio.c src/ahci_pio.c src/ahci_receive.c src/ahci_prdt.c src/boot.c -o build/test-ahci-pio.exe
    if ($LASTEXITCODE -ne 0) { throw 'AHCI PIO test build failed' }
    & ./build/test-ahci-pio.exe
    if ($LASTEXITCODE -ne 0) { throw 'AHCI PIO tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_ata_disk.c src/ata_disk.c src/ahci_prdt.c src/disk_backend.c src/boot.c -o build/test-ata-disk.exe
    if ($LASTEXITCODE -ne 0) { throw 'ATA disk test build failed' }
    & ./build/test-ata-disk.exe
    if ($LASTEXITCODE -ne 0) { throw 'ATA disk tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_ata_device.c src/ata_device.c src/ahci_command.c src/ahci_prdt.c src/ata_disk.c src/disk_backend.c src/boot.c -o build/test-ata-device.exe
    if ($LASTEXITCODE -ne 0) { throw 'ATA device test build failed' }
    & ./build/test-ata-device.exe
    if ($LASTEXITCODE -ne 0) { throw 'ATA device tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_boot.c src/boot.c -o build/test-boot.exe
    if ($LASTEXITCODE -ne 0) { throw 'Boot test build failed' }
    & ./build/test-boot.exe
    if ($LASTEXITCODE -ne 0) { throw 'Boot tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_intel_misc.c src/intel_misc.c -o build/test-intel-misc.exe
    if ($LASTEXITCODE -ne 0) { throw 'Intel CPUID-limit test build failed' }
    & ./build/test-intel-misc.exe
    if ($LASTEXITCODE -ne 0) { throw 'Intel CPUID-limit tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_intel_misc_decode.c src/intel_misc_decode.c -o build/test-intel-misc-decode.exe
    if ($LASTEXITCODE -ne 0) { throw 'Intel MSR fault decoder test build failed' }
    & ./build/test-intel-misc-decode.exe
    if ($LASTEXITCODE -ne 0) { throw 'Intel MSR fault decoder tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_uart.c src/uart.c -o build/test-uart.exe
    if ($LASTEXITCODE -ne 0) { throw 'UART test build failed' }
    & ./build/test-uart.exe
    if ($LASTEXITCODE -ne 0) { throw 'UART tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_legacy.c src/legacy.c -o build/test-legacy.exe
    if ($LASTEXITCODE -ne 0) { throw 'Legacy device test build failed' }
    & ./build/test-legacy.exe
    if ($LASTEXITCODE -ne 0) { throw 'Legacy device tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_amd_gpu_regs.c src/amd_gpu_regs.c -o build/test-amd-gpu-regs.exe
    if ($LASTEXITCODE -ne 0) { throw 'AMD GPU register access test build failed' }
    & ./build/test-amd-gpu-regs.exe
    if ($LASTEXITCODE -ne 0) { throw 'AMD GPU register access tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_amd_clock_mailbox.c src/amd_clock_mailbox.c src/amd_gpu_regs.c -o build/test-amd-clock-mailbox.exe
    if ($LASTEXITCODE -ne 0) { throw 'AMD clock mailbox test build failed' }
    & ./build/test-amd-clock-mailbox.exe
    if ($LASTEXITCODE -ne 0) { throw 'AMD clock mailbox tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude -Idevices/amdgpu tests/test_amd_stoney_clock.c src/amd_stoney_clock.c -o build/test-amd-stoney-clock.exe
    if ($LASTEXITCODE -ne 0) { throw 'AMD Stoney clock test build failed' }
    & ./build/test-amd-stoney-clock.exe
    if ($LASTEXITCODE -ne 0) { throw 'AMD Stoney clock tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_amd_gpu_nbio.c src/amd_gpu_nbio.c src/amd_gpu_regs.c -o build/test-amd-gpu-nbio.exe
    if ($LASTEXITCODE -ne 0) { throw 'AMD GPU NBIO memory test build failed' }
    & ./build/test-amd-gpu-nbio.exe
    if ($LASTEXITCODE -ne 0) { throw 'AMD GPU NBIO memory tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_amd_gpu_gart.c src/amd_gpu_gart.c -o build/test-amd-gpu-gart.exe
    if ($LASTEXITCODE -ne 0) { throw 'AMD GPU GART test build failed' }
    & ./build/test-amd-gpu-gart.exe
    if ($LASTEXITCODE -ne 0) { throw 'AMD GPU GART translation tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_amd_gpu_mmhub.c src/amd_gpu_mmhub.c src/amd_gpu_gart.c src/amd_gpu_regs.c -o build/test-amd-gpu-mmhub.exe
    if ($LASTEXITCODE -ne 0) { throw 'AMD MMHUB test build failed' }
    & ./build/test-amd-gpu-mmhub.exe
    if ($LASTEXITCODE -ne 0) { throw 'AMD MMHUB register tests failed' }
    & python tests/test_ih_original_decoder.py
    if ($LASTEXITCODE -ne 0) { throw 'Original IH decoder oracle failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_e1000_interrupt.c src/e1000_interrupt.c -o build/test-e1000-interrupt.exe
    if ($LASTEXITCODE -ne 0) { throw 'E1000 interrupt build failed' }
    & ./build/test-e1000-interrupt.exe
    if ($LASTEXITCODE -ne 0) { throw 'E1000 interrupt tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Idevices/e1000 tests/test_e1000_host_packet.c devices/e1000/e1000_host_packet.c devices/e1000/e1000_host_link.c -o build/test-e1000-host-packet.exe
    if ($LASTEXITCODE -ne 0) { throw 'E1000 host packet/provider test build failed' }
    & ./build/test-e1000-host-packet.exe
    if ($LASTEXITCODE -ne 0) { throw 'E1000 host packet/provider tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_ethernet_rx_filter.c devices/net/ethernet_rx_filter.c -o build/test-ethernet-rx-filter.exe
    if ($LASTEXITCODE -ne 0) { throw 'Ethernet RX filter build failed' }
    & ./build/test-ethernet-rx-filter.exe
    if ($LASTEXITCODE -ne 0) { throw 'Ethernet RX filter tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Idevices/net -Idevices/e1000 -Idevices/virtio_net tests/test_virtio_host_rx.c devices/net/virtio_host_rx.c devices/net/ethernet_rx_filter.c devices/virtio_net/virtio_net.c -o build/test-virtio-host-rx.exe
    if ($LASTEXITCODE -ne 0) { throw 'VirtIO host RX gate build failed' }
    & ./build/test-virtio-host-rx.exe
    if ($LASTEXITCODE -ne 0) { throw 'VirtIO host RX gate tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror tests/test_windows_nic_link.c devices/net/windows_nic_link.c -liphlpapi -o build/test-windows-nic-link.exe
    if ($LASTEXITCODE -ne 0) { throw 'Windows NIC carrier test build failed' }
    & ./build/test-windows-nic-link.exe
    if ($LASTEXITCODE -ne 0) { throw 'Windows NIC carrier tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude -Idevices/net -Idevices/e1000 -Idevices/virtio_net -Idevices/virtio_gpu tests/test_virtio_npcap_backend.c devices/net/virtio_npcap_backend.c devices/net/virtio_host_rx.c devices/net/ethernet_rx_filter.c devices/net/windows_nic_link.c devices/e1000/e1000_host_packet.c devices/virtio_net/virtio_net.c devices/virtio_net/virtio_net_pci.c devices/virtio_gpu/virtio_common.c devices/virtio_gpu/virtio_split.c src/pci_memory_bar.c -liphlpapi -o build/test-virtio-npcap-backend.exe
    if ($LASTEXITCODE -ne 0) { throw 'VirtIO Npcap backend test build failed' }
    & ./build/test-virtio-npcap-backend.exe
    if ($LASTEXITCODE -ne 0) { throw 'VirtIO Npcap backend tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_e1000_mdic.c src/e1000_mdic.c src/e1000_interrupt.c -o build/test-e1000-mdic.exe
    if ($LASTEXITCODE -ne 0) { throw 'E1000 MDIC build failed' }
    & ./build/test-e1000-mdic.exe
    if ($LASTEXITCODE -ne 0) { throw 'E1000 MDIC tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_e1000_phy_status.c src/e1000_phy_status.c src/e1000_mdic.c src/e1000_interrupt.c -o build/test-e1000-phy-status.exe
    if ($LASTEXITCODE -ne 0) { throw 'E1000 PHY status build failed' }
    & ./build/test-e1000-phy-status.exe
    if ($LASTEXITCODE -ne 0) { throw 'E1000 PHY status tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_microwire93.c src/microwire93.c -o build/test-microwire93.exe
    if ($LASTEXITCODE -ne 0) { throw 'Microwire read model build failed' }
    & ./build/test-microwire93.exe
    if ($LASTEXITCODE -ne 0) { throw 'Microwire read model tests failed' }
    & python tests/test_e1000_original_microwire.py
    if ($LASTEXITCODE -ne 0) { throw 'Original e1000 Microwire oracle failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_e1000_eecd.c src/e1000_eecd.c src/microwire93.c -o build/test-e1000-eecd.exe
    if ($LASTEXITCODE -ne 0) { throw 'E1000 EECD build failed' }
    & ./build/test-e1000-eecd.exe
    if ($LASTEXITCODE -ne 0) { throw 'E1000 EECD tests failed' }
    & python tests/test_e1000_original_microwire.py --controller
    if ($LASTEXITCODE -ne 0) { throw 'Original e1000 EECD oracle failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_e1000_identity.c src/e1000_identity.c src/e1000_eecd.c src/microwire93.c -o build/test-e1000-identity.exe
    if ($LASTEXITCODE -ne 0) { throw 'E1000 identity scan build failed' }
    & ./build/test-e1000-identity.exe
    if ($LASTEXITCODE -ne 0) { throw 'E1000 identity scan tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_e1000_filter.c src/e1000_filter.c -o build/test-e1000-filter.exe
    if ($LASTEXITCODE -ne 0) { throw 'E1000 filter build failed' }
    & ./build/test-e1000-filter.exe
    if ($LASTEXITCODE -ne 0) { throw 'E1000 filter tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_e1000_address_filter.c src/e1000_filter.c -o build/test-e1000-address-filter.exe
    if ($LASTEXITCODE -ne 0) { throw 'E1000 address-filter build failed' }
    & ./build/test-e1000-address-filter.exe
    if ($LASTEXITCODE -ne 0) { throw 'E1000 address-filter tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_e1000_receive.c src/e1000_receive.c src/e1000_filter.c -o build/test-e1000-receive.exe
    if ($LASTEXITCODE -ne 0) { throw 'E1000 receive preparation build failed' }
    & ./build/test-e1000-receive.exe
    if ($LASTEXITCODE -ne 0) { throw 'E1000 receive preparation tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_e1000_rx_dma.c src/e1000_rx_dma.c src/boot.c -o build/test-e1000-rx-dma.exe
    if ($LASTEXITCODE -ne 0) { throw 'E1000 receive DMA build failed' }
    & ./build/test-e1000-rx-dma.exe
    if ($LASTEXITCODE -ne 0) { throw 'E1000 receive DMA tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_e1000_tx_dma.c src/e1000_tx_dma.c src/boot.c -o build/test-e1000-tx-dma.exe
    if ($LASTEXITCODE -ne 0) { throw 'E1000 transmit DMA build failed' }
    & ./build/test-e1000-tx-dma.exe
    if ($LASTEXITCODE -ne 0) { throw 'E1000 transmit DMA tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_e1000_tx_completion.c src/e1000_tx_completion.c src/e1000_tx_dma.c src/e1000_interrupt.c src/boot.c -o build/test-e1000-tx-completion.exe
    if ($LASTEXITCODE -ne 0) { throw 'E1000 transmit completion build failed' }
    & ./build/test-e1000-tx-completion.exe
    if ($LASTEXITCODE -ne 0) { throw 'E1000 transmit completion tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_e1000_loopback.c src/e1000_loopback.c src/e1000_rx_completion.c src/e1000_rx_dma.c src/e1000_tx_completion.c src/e1000_tx_dma.c src/e1000_interrupt.c src/boot.c -o build/test-e1000-loopback.exe
    if ($LASTEXITCODE -ne 0) { throw 'E1000 loopback build failed' }
    & ./build/test-e1000-loopback.exe
    if ($LASTEXITCODE -ne 0) { throw 'E1000 loopback tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_e1000_loopback_peer.c src/e1000_loopback_peer.c src/e1000_loopback.c src/e1000_rx_completion.c src/e1000_rx_dma.c src/e1000_interrupt.c src/boot.c -o build/test-e1000-loopback-peer.exe
    if ($LASTEXITCODE -ne 0) { throw 'E1000 loopback peer build failed' }
    & ./build/test-e1000-loopback-peer.exe
    if ($LASTEXITCODE -ne 0) { throw 'E1000 loopback peer tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_e1000_rx_control.c src/e1000_rx_control.c -o build/test-e1000-rx-control.exe
    if ($LASTEXITCODE -ne 0) { throw 'E1000 RCTL build failed' }
    & ./build/test-e1000-rx-control.exe
    if ($LASTEXITCODE -ne 0) { throw 'E1000 RCTL tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_e1000_rx_completion.c src/e1000_rx_completion.c src/e1000_rx_dma.c src/e1000_interrupt.c src/boot.c -o build/test-e1000-rx-completion.exe
    if ($LASTEXITCODE -ne 0) { throw 'E1000 receive completion build failed' }
    & ./build/test-e1000-rx-completion.exe
    if ($LASTEXITCODE -ne 0) { throw 'E1000 receive completion tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_e1000_fcs.c src/e1000_fcs.c src/e1000_rx_completion.c src/e1000_rx_dma.c src/e1000_interrupt.c src/boot.c -o build/test-e1000-fcs.exe
    if ($LASTEXITCODE -ne 0) { throw 'E1000 FCS build failed' }
    & ./build/test-e1000-fcs.exe
    if ($LASTEXITCODE -ne 0) { throw 'E1000 FCS tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_e1000_rx_bus.c src/e1000_bus.c src/e1000_rx_control.c src/e1000_rx_completion.c src/e1000_rx_dma.c src/e1000_tx_completion.c src/e1000_tx_dma.c src/boot.c src/e1000_mdic.c src/e1000_filter.c src/e1000_identity.c src/e1000_eecd.c src/microwire93.c src/e1000_interrupt.c src/pci_memory_bar.c -o build/test-e1000-rx-bus.exe
    if ($LASTEXITCODE -ne 0) { throw 'E1000 RX bus build failed' }
    & ./build/test-e1000-rx-bus.exe
    if ($LASTEXITCODE -ne 0) { throw 'E1000 RX bus tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_kbl_display_domain.c src/kbl_display_domain.c src/kbl_vblank_timeline.c src/kbl_power_well.c src/kbl_plane_latch.c src/kbl_plane_fetch.c src/gen9_gtt_window.c src/gen9_gtt.c src/boot.c -o build/test-kbl-display-domain.exe
    if ($LASTEXITCODE -ne 0) { throw 'KBL display-domain build failed' }
    & ./build/test-kbl-display-domain.exe
    if ($LASTEXITCODE -ne 0) { throw 'KBL display-domain tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_kbl_power_well.c src/kbl_power_well.c -o build/test-kbl-power-well.exe
    if ($LASTEXITCODE -ne 0) { throw 'KBL power-well build failed' }
    & ./build/test-kbl-power-well.exe
    if ($LASTEXITCODE -ne 0) { throw 'KBL power-well tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_kbl_dpll_route.c src/kbl_dpll_route.c -o build/test-kbl-dpll-route.exe
    if ($LASTEXITCODE -ne 0) { throw 'KBL DPLL routing build failed' }
    & ./build/test-kbl-dpll-route.exe
    if ($LASTEXITCODE -ne 0) { throw 'KBL DPLL routing tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_kbl_vblank_timeline.c src/kbl_vblank_timeline.c src/kbl_plane_latch.c src/kbl_plane_fetch.c src/gen9_gtt_window.c src/gen9_gtt.c src/boot.c -o build/test-kbl-vblank-timeline.exe
    if ($LASTEXITCODE -ne 0) { throw 'KBL vblank timeline build failed' }
    & ./build/test-kbl-vblank-timeline.exe
    if ($LASTEXITCODE -ne 0) { throw 'KBL vblank timeline tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_kbl_plane_latch.c src/kbl_plane_latch.c src/kbl_plane_fetch.c src/gen9_gtt_window.c src/gen9_gtt.c src/boot.c -o build/test-kbl-plane-latch.exe
    if ($LASTEXITCODE -ne 0) { throw 'KBL plane latch build failed' }
    & ./build/test-kbl-plane-latch.exe
    if ($LASTEXITCODE -ne 0) { throw 'KBL plane latch tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_kbl_plane_fetch.c src/kbl_plane_fetch.c src/gen9_gtt_window.c src/gen9_gtt.c src/boot.c -o build/test-kbl-plane-fetch.exe
    if ($LASTEXITCODE -ne 0) { throw 'KBL plane fetch build failed' }
    & ./build/test-kbl-plane-fetch.exe
    if ($LASTEXITCODE -ne 0) { throw 'KBL plane fetch tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_gen9_gtt.c src/gen9_gtt.c src/boot.c -o build/test-gen9-gtt.exe
    if ($LASTEXITCODE -ne 0) { throw 'Gen9 GTT build failed' }
    & ./build/test-gen9-gtt.exe
    if ($LASTEXITCODE -ne 0) { throw 'Gen9 GTT tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_gen9_gtt_window.c src/gen9_gtt_window.c src/gen9_gtt.c src/boot.c -o build/test-gen9-gtt-window.exe
    if ($LASTEXITCODE -ne 0) { throw 'Gen9 GTT window build failed' }
    & ./build/test-gen9-gtt-window.exe
    if ($LASTEXITCODE -ne 0) { throw 'Gen9 GTT window tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_cml_gtt_bus.c src/cml_gtt_bus.c src/pci_memory_bar.c src/gen9_gtt_window.c src/gen9_gtt.c src/boot.c -o build/test-cml-gtt-bus.exe
    if ($LASTEXITCODE -ne 0) { throw 'Comet Lake GTT bus build failed' }
    & ./build/test-cml-gtt-bus.exe
    if ($LASTEXITCODE -ne 0) { throw 'Comet Lake GTT bus tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_gen9_fences.c src/gen9_fences.c -o build/test-gen9-fences.exe
    if ($LASTEXITCODE -ne 0) { throw 'Gen9 fence build failed' }
    & ./build/test-gen9-fences.exe
    if ($LASTEXITCODE -ne 0) { throw 'Gen9 fence tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_gen9_forcewake.c src/gen9_forcewake.c -o build/test-gen9-forcewake.exe
    if ($LASTEXITCODE -ne 0) { throw 'Gen9 forcewake build failed' }
    & ./build/test-gen9-forcewake.exe
    if ($LASTEXITCODE -ne 0) { throw 'Gen9 forcewake tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_cml_graphics_mmio.c src/cml_graphics_mmio.c src/cml_gtt_bus.c src/pci_memory_bar.c src/gen9_fences.c src/gen9_forcewake.c src/gen9_gtt_window.c src/gen9_gtt.c src/boot.c -o build/test-cml-graphics-mmio.exe
    if ($LASTEXITCODE -ne 0) { throw 'Unified Intel graphics MMIO build failed' }
    & ./build/test-cml-graphics-mmio.exe
    if ($LASTEXITCODE -ne 0) { throw 'Unified Intel graphics MMIO tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_kbl_gpu_pci.c src/kbl_gpu_pci.c src/eve_opregion.c src/kbl_display_domain.c src/kbl_vblank_timeline.c src/kbl_power_well.c src/kbl_plane_latch.c src/kbl_plane_fetch.c src/gen8_ppgtt.c src/gen9_fences.c src/gen9_forcewake.c src/kbl_dpll_route.c src/pci_memory_bar.c src/gen9_gtt_window.c src/gen9_gtt.c src/boot.c -o build/test-kbl-gpu-pci.exe
    if ($LASTEXITCODE -ne 0) { throw 'Kaby Lake GPU PCI test build failed' }
    & ./build/test-kbl-gpu-pci.exe
    if ($LASTEXITCODE -ne 0) { throw 'Kaby Lake GPU PCI tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_babymega_i915_identity.c devices/i915/babymega_i915_identity.c -o build/test-babymega-i915-identity.exe
    if ($LASTEXITCODE -ne 0) { throw 'Babymega i915 identity test build failed' }
    & ./build/test-babymega-i915-identity.exe
    if ($LASTEXITCODE -ne 0) { throw 'Babymega i915 identity tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_atlas_i915_identity.c devices/i915/atlas_i915_identity.c -o build/test-atlas-i915-identity.exe
    if ($LASTEXITCODE -ne 0) { throw 'Atlas i915 identity test build failed' }
    & ./build/test-atlas-i915-identity.exe
    if ($LASTEXITCODE -ne 0) { throw 'Atlas i915 identity tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_kbl_host_bridge.c src/kbl_host_bridge.c -o build/test-kbl-host-bridge.exe
    if ($LASTEXITCODE -ne 0) { throw 'Kaby Lake host bridge build failed' }
    & ./build/test-kbl-host-bridge.exe
    if ($LASTEXITCODE -ne 0) { throw 'Kaby Lake host bridge tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_eve_opregion.c src/eve_opregion.c -o build/test-eve-opregion.exe
    if ($LASTEXITCODE -ne 0) { throw 'Eve OpRegion build failed' }
    & ./build/test-eve-opregion.exe
    if ($LASTEXITCODE -ne 0) { throw 'Eve OpRegion tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_gen8_ppgtt.c src/gen8_ppgtt.c src/boot.c -o build/test-gen8-ppgtt.exe
    if ($LASTEXITCODE -ne 0) { throw 'Gen8/9 PPGTT build failed' }
    & ./build/test-gen8-ppgtt.exe
    if ($LASTEXITCODE -ne 0) { throw 'Gen8/9 PPGTT tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_cml_gmadr.c src/cml_gmadr.c src/gen9_fences.c src/gen9_gtt_window.c src/gen9_gtt.c src/pci_memory_bar.c src/boot.c -o build/test-cml-gmadr.exe
    if ($LASTEXITCODE -ne 0) { throw 'Comet Lake GMADR build failed' }
    & ./build/test-cml-gmadr.exe
    if ($LASTEXITCODE -ne 0) { throw 'Comet Lake GMADR tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_cml_igd_memory.c src/cml_igd_memory.c -o build/test-cml-igd-memory.exe
    if ($LASTEXITCODE -ne 0) { throw 'Comet Lake IGD memory build failed' }
    & ./build/test-cml-igd-memory.exe
    if ($LASTEXITCODE -ne 0) { throw 'Comet Lake IGD memory tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_cml_gpu_pci.c src/cml_gpu_pci.c src/cml_graphics_mmio.c src/cml_gmadr.c src/cml_gtt_bus.c src/cml_igd_memory.c src/gen9_gtt_window.c src/gen9_fences.c src/gen9_forcewake.c src/pci_memory_bar.c src/gen9_gtt.c src/boot.c -o build/test-cml-gpu-pci.exe
    if ($LASTEXITCODE -ne 0) { throw 'Comet Lake GPU PCI build failed' }
    & ./build/test-cml-gpu-pci.exe
    if ($LASTEXITCODE -ne 0) { throw 'Comet Lake GPU PCI tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_ivb_gtt.c src/ivb_gtt.c src/boot.c -o build/test-ivb-gtt.exe
    if ($LASTEXITCODE -ne 0) { throw 'Ivy Bridge GTT build failed' }
    & ./build/test-ivb-gtt.exe
    if ($LASTEXITCODE -ne 0) { throw 'Ivy Bridge GTT tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_ivb_gtt_window.c src/ivb_gtt_window.c src/ivb_gtt.c src/boot.c -o build/test-ivb-gtt-window.exe
    if ($LASTEXITCODE -ne 0) { throw 'Ivy Bridge GTT window build failed' }
    & ./build/test-ivb-gtt-window.exe
    if ($LASTEXITCODE -ne 0) { throw 'Ivy Bridge GTT window tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_ivb_gtt_bus.c src/ivb_gtt_bus.c src/pci_memory_bar.c src/ivb_gtt_window.c src/ivb_gtt.c src/boot.c -o build/test-ivb-gtt-bus.exe
    if ($LASTEXITCODE -ne 0) { throw 'Ivy Bridge GTT bus build failed' }
    & ./build/test-ivb-gtt-bus.exe
    if ($LASTEXITCODE -ne 0) { throw 'Ivy Bridge GTT bus tests failed' }
    & python tests/test_ivb_original_pte.py
    if ($LASTEXITCODE -ne 0) { throw 'Original Ivy Bridge PTE encoding check failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_e1000_checksum.c src/e1000_checksum.c src/e1000_receive.c src/e1000_filter.c src/e1000_rx_dma.c src/boot.c -o build/test-e1000-checksum.exe
    if ($LASTEXITCODE -ne 0) { throw 'E1000 packet checksum build failed' }
    & ./build/test-e1000-checksum.exe
    if ($LASTEXITCODE -ne 0) { throw 'E1000 packet checksum tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_e1000_ipv4_checksum.c src/e1000_checksum.c -o build/test-e1000-ipv4-checksum.exe
    if ($LASTEXITCODE -ne 0) { throw 'E1000 IPv4 checksum build failed' }
    & ./build/test-e1000-ipv4-checksum.exe
    if ($LASTEXITCODE -ne 0) { throw 'E1000 IPv4 checksum tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_e1000_ipv6_checksum.c src/e1000_checksum.c -o build/test-e1000-ipv6-checksum.exe
    if ($LASTEXITCODE -ne 0) { throw 'E1000 IPv6 checksum build failed' }
    & ./build/test-e1000-ipv6-checksum.exe
    if ($LASTEXITCODE -ne 0) { throw 'E1000 IPv6 checksum tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_e1000_frame_checksum.c src/e1000_checksum.c -o build/test-e1000-frame-checksum.exe
    if ($LASTEXITCODE -ne 0) { throw 'E1000 frame checksum build failed' }
    & ./build/test-e1000-frame-checksum.exe
    if ($LASTEXITCODE -ne 0) { throw 'E1000 frame checksum tests failed' }
    & python tests/test_e1000_original_rx_checksum.py
    if ($LASTEXITCODE -ne 0) { throw 'Original e1000 checksum consumer failed' }
    & python tests/test_e1000_original_rx_layout.py
    if ($LASTEXITCODE -ne 0) { throw 'Original e1000 receive layout check failed' }
    & python tests/test_e1000_original_filters.py
    if ($LASTEXITCODE -ne 0) { throw 'Original e1000 filter oracle failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_e1000_bus.c src/e1000_bus.c src/e1000_rx_control.c src/e1000_rx_completion.c src/e1000_rx_dma.c src/e1000_tx_completion.c src/e1000_tx_dma.c src/boot.c src/e1000_mdic.c src/e1000_filter.c src/e1000_identity.c src/e1000_eecd.c src/microwire93.c src/e1000_interrupt.c src/pci_memory_bar.c -o build/test-e1000-bus.exe
    if ($LASTEXITCODE -ne 0) { throw 'E1000 bus adapter build failed' }
    & ./build/test-e1000-bus.exe
    if ($LASTEXITCODE -ne 0) { throw 'E1000 bus adapter tests failed' }
    & python tests/test_e1000_original_status.py
    if ($LASTEXITCODE -ne 0) { throw 'Original e1000 STATUS oracle failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_amd_ih_controller.c src/amd_ih_controller.c src/amd_ih_transport.c -o build/test-amd-ih-controller.exe
    if ($LASTEXITCODE -ne 0) { throw 'IH controller build failed' }
    & ./build/test-amd-ih-controller.exe
    if ($LASTEXITCODE -ne 0) { throw 'IH controller tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_amd_sdma_ih_bridge.c src/amd_sdma_ih_bridge.c src/amd_ih_controller.c src/amd_ih_transport.c -o build/test-amd-sdma-ih-bridge.exe
    if ($LASTEXITCODE -ne 0) { throw 'SDMA/IH bridge build failed' }
    & ./build/test-amd-sdma-ih-bridge.exe
    if ($LASTEXITCODE -ne 0) { throw 'SDMA/IH bridge tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude -Idevices/amdgpu tests/test_amd_stoney_sdma_ih_bridge.c src/amd_stoney_sdma_ih_bridge.c src/amd_ih_controller.c src/amd_ih_transport.c -o build/test-amd-stoney-sdma-ih.exe
    if ($LASTEXITCODE -ne 0) { throw 'Stoney SDMA/IH bridge build failed' }
    & ./build/test-amd-stoney-sdma-ih.exe
    if ($LASTEXITCODE -ne 0) { throw 'Stoney SDMA/IH bridge tests failed' }
    & python tests/test_ih_original_dispatch.py
    if ($LASTEXITCODE -ne 0) { throw 'Original IH dispatch oracle failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_amd_ih_transport.c src/amd_ih_transport.c src/amd_sdma.c -o build/test-amd-ih-transport.exe
    if ($LASTEXITCODE -ne 0) { throw 'AMD IH transport build failed' }
    & ./build/test-amd-ih-transport.exe
    if ($LASTEXITCODE -ne 0) { throw 'AMD IH transport tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_amd_gpu_memory.c src/amd_gpu_memory.c src/amd_gpu_mmhub.c src/amd_gpu_gart.c src/amd_sdma.c -o build/test-amd-gpu-memory.exe
    if ($LASTEXITCODE -ne 0) { throw 'AMD GPU memory test build failed' }
    & ./build/test-amd-gpu-memory.exe
    if ($LASTEXITCODE -ne 0) { throw 'AMD GPU memory tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_amd_gpu_invalidate.c src/amd_gpu_memory.c src/amd_gpu_mmhub.c src/amd_gpu_gart.c src/amd_sdma.c -o build/test-amd-gpu-invalidate.exe
    if ($LASTEXITCODE -ne 0) { throw 'AMD GPU invalidation test build failed' }
    & ./build/test-amd-gpu-invalidate.exe
    if ($LASTEXITCODE -ne 0) { throw 'AMD GPU invalidation tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_amd_sdma.c src/amd_sdma.c src/amd_gpu_gart.c -o build/test-amd-sdma.exe
    if ($LASTEXITCODE -ne 0) { throw 'AMD SDMA packet test build failed' }
    & ./build/test-amd-sdma.exe
    if ($LASTEXITCODE -ne 0) { throw 'AMD SDMA packet execution tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_amd_sdma_ring.c src/amd_sdma_ring.c src/amd_sdma.c -o build/test-amd-sdma-ring.exe
    if ($LASTEXITCODE -ne 0) { throw 'AMD SDMA ring test build failed' }
    & ./build/test-amd-sdma-ring.exe
    if ($LASTEXITCODE -ne 0) { throw 'AMD SDMA ring consumption tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_amd_sdma_poll.c src/amd_sdma.c src/amd_sdma_ring.c -o build/test-amd-sdma-poll.exe
    if ($LASTEXITCODE -ne 0) { throw 'AMD SDMA poll test build failed' }
    & ./build/test-amd-sdma-poll.exe
    if ($LASTEXITCODE -ne 0) { throw 'AMD SDMA poll tests failed' }
    $sdmaLinkSources = @('src/amd_gpu_sdma_link.c','src/amd_gpu_memory.c','src/amd_gpu_mmhub.c','src/amd_gpu_gart.c','src/amd_sdma_queue.c','src/amd_sdma_ring.c','src/amd_sdma.c','src/amd_gpu_regs.c','src/amd_gpu_apertures.c','src/amd_gpu_nbio.c','src/pci_memory_bar.c')
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_amd_sdma_queue.c @sdmaLinkSources -o build/test-amd-sdma-queue.exe
    if ($LASTEXITCODE -ne 0) { throw 'AMD SDMA queue register test build failed' }
    & ./build/test-amd-sdma-queue.exe
    if ($LASTEXITCODE -ne 0) { throw 'AMD SDMA queue register tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_amd_gpu_sdma_link.c @sdmaLinkSources -o build/test-amd-gpu-sdma-link.exe
    if ($LASTEXITCODE -ne 0) { throw 'AMD GPU linked SDMA test build failed' }
    & ./build/test-amd-gpu-sdma-link.exe
    if ($LASTEXITCODE -ne 0) { throw 'AMD GPU linked SDMA tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_pci_memory_bar.c src/pci_memory_bar.c -o build/test-pci-memory-bar.exe
    if ($LASTEXITCODE -ne 0) { throw 'PCI memory BAR test build failed' }
    & ./build/test-pci-memory-bar.exe
    if ($LASTEXITCODE -ne 0) { throw 'PCI memory BAR tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_amd_gpu_apertures.c src/amd_gpu_apertures.c src/amd_gpu_nbio.c src/amd_gpu_regs.c src/pci_memory_bar.c -o build/test-amd-gpu-apertures.exe
    if ($LASTEXITCODE -ne 0) { throw 'AMD GPU aperture test build failed' }
    & ./build/test-amd-gpu-apertures.exe
    if ($LASTEXITCODE -ne 0) { throw 'AMD GPU aperture tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_amd_gpu_probe.c @($gpuSources | Where-Object { $_ -notmatch '^src/kbl_' }) -o build/test-amd-gpu-probe.exe
    if ($LASTEXITCODE -ne 0) { throw 'AMD GPU probe test build failed' }
    & ./build/test-amd-gpu-probe.exe
    if ($LASTEXITCODE -ne 0) { throw 'AMD GPU probe tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_amd_mtrr.c src/amd_mtrr.c -o build/test-amd-mtrr.exe
    if ($LASTEXITCODE -ne 0) { throw 'AMD fixed-MTRR test build failed' }
    & ./build/test-amd-mtrr.exe
    if ($LASTEXITCODE -ne 0) { throw 'AMD fixed-MTRR tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_intel_apic_reset.c -o build/test-intel-apic-reset.exe
    if ($LASTEXITCODE -ne 0) { throw 'Intel APIC reset test build failed' }
    & ./build/test-intel-apic-reset.exe
    if ($LASTEXITCODE -ne 0) { throw 'Intel APIC reset tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_x86_firmware.c src/x86_firmware.c -o build/test-x86-firmware.exe
    if ($LASTEXITCODE -ne 0) { throw 'Firmware CPU test build failed' }
    & ./build/test-x86-firmware.exe
    if ($LASTEXITCODE -ne 0) { throw 'Firmware CPU tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_firmware_sse_movd.c src/x86_firmware.c -o build/test-firmware-sse-movd.exe
    if ($LASTEXITCODE -ne 0) { throw 'Firmware SSE2 MOVD test build failed' }
    & ./build/test-firmware-sse-movd.exe
    if ($LASTEXITCODE -ne 0) { throw 'Firmware SSE2 MOVD tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_firmware_muldiv.c src/x86_firmware.c -o build/test-firmware-muldiv.exe
    if ($LASTEXITCODE -ne 0) { throw 'Firmware multiply/divide test build failed' }
    & ./build/test-firmware-muldiv.exe
    if ($LASTEXITCODE -ne 0) { throw 'Firmware multiply/divide tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_firmware_carry.c src/x86_firmware.c -o build/test-firmware-carry.exe
    if ($LASTEXITCODE -ne 0) { throw 'Firmware carry test build failed' }
    & ./build/test-firmware-carry.exe
    if ($LASTEXITCODE -ne 0) { throw 'Firmware carry tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_firmware_io.c src/x86_firmware.c -o build/test-firmware-io.exe
    if ($LASTEXITCODE -ne 0) { throw 'Firmware I/O test build failed' }
    & ./build/test-firmware-io.exe
    if ($LASTEXITCODE -ne 0) { throw 'Firmware I/O tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_firmware_setcc.c src/x86_firmware.c -o build/test-firmware-setcc.exe
    if ($LASTEXITCODE -ne 0) { throw 'Firmware SETcc test build failed' }
    & ./build/test-firmware-setcc.exe
    if ($LASTEXITCODE -ne 0) { throw 'Firmware SETcc tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_firmware_mfence.c src/x86_firmware.c -o build/test-firmware-mfence.exe
    if ($LASTEXITCODE -ne 0) { throw 'Firmware MFENCE test build failed' }
    & ./build/test-firmware-mfence.exe
    if ($LASTEXITCODE -ne 0) { throw 'Firmware MFENCE tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_firmware_sfence.c src/x86_firmware.c -o build/test-firmware-sfence.exe
    if ($LASTEXITCODE -ne 0) { throw 'Firmware SFENCE test build failed' }
    & ./build/test-firmware-sfence.exe
    if ($LASTEXITCODE -ne 0) { throw 'Firmware SFENCE tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_firmware_fence.c src/x86_firmware.c -o build/test-firmware-fence.exe
    if ($LASTEXITCODE -ne 0) { throw 'Firmware fence test build failed' }
    & ./build/test-firmware-fence.exe
    if ($LASTEXITCODE -ne 0) { throw 'Firmware fence tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_firmware_memory.c src/firmware_memory.c src/amd_mtrr.c src/x86_firmware.c -o build/test-firmware-memory.exe
    if ($LASTEXITCODE -ne 0) { throw 'Firmware memory test build failed' }
    & ./build/test-firmware-memory.exe
    if ($LASTEXITCODE -ne 0) { throw 'Firmware memory tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_firmware_resume.c src/firmware_resume.c src/firmware_memory.c src/amd_mtrr.c src/x86_firmware.c -o build/test-firmware-resume.exe
    if ($LASTEXITCODE -ne 0) { throw 'Firmware snapshot test build failed' }
    & ./build/test-firmware-resume.exe
    if ($LASTEXITCODE -ne 0) { throw 'Firmware snapshot tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_amd_pm.c src/amd_pm.c -o build/test-amd-pm.exe
    if ($LASTEXITCODE -ne 0) { throw 'AMD PM1 test build failed' }
    & ./build/test-amd-pm.exe
    if ($LASTEXITCODE -ne 0) { throw 'AMD PM1 tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_amd_mmconf.c src/amd_mmconf.c -o build/test-amd-mmconf.exe
    if ($LASTEXITCODE -ne 0) { throw 'AMD MMIO configuration test build failed' }
    & ./build/test-amd-mmconf.exe
    if ($LASTEXITCODE -ne 0) { throw 'AMD MMIO configuration tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_amd_pstate.c src/amd_pstate.c -o build/test-amd-pstate.exe
    if ($LASTEXITCODE -ne 0) { throw 'AMD P-state timing test build failed' }
    & ./build/test-amd-pstate.exe
    if ($LASTEXITCODE -ne 0) { throw 'AMD P-state timing tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_amd_lapic.c src/amd_lapic.c -o build/test-amd-lapic.exe
    if ($LASTEXITCODE -ne 0) { throw 'AMD local APIC test build failed' }
    & ./build/test-amd-lapic.exe
    if ($LASTEXITCODE -ne 0) { throw 'AMD local APIC tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_amd_smbus.c src/amd_smbus.c -o build/test-amd-smbus.exe
    if ($LASTEXITCODE -ne 0) { throw 'SMBus test build failed' }
    & ./build/test-amd-smbus.exe
    if ($LASTEXITCODE -ne 0) { throw 'SMBus tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_amd_fch_lpc.c src/amd_fch_lpc.c -o build/test-amd-fch-lpc.exe
    if ($LASTEXITCODE -ne 0) { throw 'FCH LPC test build failed' }
    & ./build/test-amd-fch-lpc.exe
    if ($LASTEXITCODE -ne 0) { throw 'FCH LPC tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror tests/test_pci_config_mech1.c devices/pci/pci_config_mech1.c -o build/test-pci-config-mech1.exe
    if ($LASTEXITCODE -ne 0) { throw 'PCI configuration mechanism #1 test build failed' }
    & ./build/test-pci-config-mech1.exe
    if ($LASTEXITCODE -ne 0) { throw 'PCI configuration mechanism #1 tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_firmware_platform.c src/firmware_platform.c src/firmware_resume.c src/x86_firmware.c src/amd_mtrr.c src/firmware_memory.c src/amd_pm.c src/amd_mmconf.c src/amd_pstate.c src/amd_lapic.c src/amd_fch_lpc.c src/amd_spi.c src/spi_nor.c src/firmware_rom.c src/amd_smbus.c devices/pci/pci_config_mech1.c -o build/test-firmware-platform.exe
    if ($LASTEXITCODE -ne 0) { throw 'Firmware platform test build failed' }
    & ./build/test-firmware-platform.exe
    if ($LASTEXITCODE -ne 0) { throw 'Firmware platform tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_firmware_rom.c src/firmware_rom.c src/amd_smbus.c -o build/test-firmware-rom.exe
    if ($LASTEXITCODE -ne 0) { throw 'Firmware ROM prefetch test build failed' }
    & ./build/test-firmware-rom.exe
    if ($LASTEXITCODE -ne 0) { throw 'Firmware ROM prefetch tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_firmware_smbus.c src/firmware_platform.c src/firmware_resume.c src/x86_firmware.c src/amd_mtrr.c src/firmware_memory.c src/amd_pm.c src/amd_mmconf.c src/amd_pstate.c src/amd_lapic.c src/amd_fch_lpc.c src/amd_spi.c src/spi_nor.c src/firmware_rom.c src/amd_smbus.c devices/pci/pci_config_mech1.c -o build/test-firmware-smbus.exe
    if ($LASTEXITCODE -ne 0) { throw 'Firmware SMBus routing build failed' }
    & ./build/test-firmware-smbus.exe
    if ($LASTEXITCODE -ne 0) { throw 'Firmware SMBus routing failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_firmware_spi.c src/firmware_platform.c src/firmware_resume.c src/x86_firmware.c src/amd_mtrr.c src/firmware_memory.c src/amd_pm.c src/amd_mmconf.c src/amd_pstate.c src/amd_lapic.c src/amd_fch_lpc.c src/amd_spi.c src/spi_nor.c src/firmware_rom.c src/amd_smbus.c devices/pci/pci_config_mech1.c -o build/test-firmware-spi.exe
    if ($LASTEXITCODE -ne 0) { throw 'Firmware SPI routing test build failed' }
    & ./build/test-firmware-spi.exe
    if ($LASTEXITCODE -ne 0) { throw 'Firmware SPI routing tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tools/firmware_cpu.c src/firmware_platform.c src/firmware_resume.c src/x86_firmware.c src/amd_mtrr.c src/firmware_memory.c src/amd_pm.c src/amd_mmconf.c src/amd_pstate.c src/amd_lapic.c src/amd_fch_lpc.c src/amd_spi.c src/spi_nor.c src/firmware_rom.c src/amd_smbus.c devices/pci/pci_config_mech1.c -o build/firmware-cpu.exe
    if ($LASTEXITCODE -ne 0) { throw 'Firmware CPU runner build failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_nvme.c src/nvme.c src/disk_backend.c src/boot.c -o build/test-nvme.exe
    if ($LASTEXITCODE -ne 0) { throw 'NVMe test build failed' }
    & ./build/test-nvme.exe
    if ($LASTEXITCODE -ne 0) { throw 'NVMe tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_firmware.c src/firmware.c src/boot.c -o build/test-firmware.exe
    if ($LASTEXITCODE -ne 0) { throw 'Firmware test build failed' }
    & ./build/test-firmware.exe
    if ($LASTEXITCODE -ne 0) { throw 'Firmware tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_firmware_vfct.c src/firmware.c src/boot.c -o build/test-firmware-vfct.exe
    if ($LASTEXITCODE -ne 0) { throw 'VFCT firmware test build failed' }
    & ./build/test-firmware-vfct.exe
    if ($LASTEXITCODE -ne 0) { throw 'VFCT firmware tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_amd_spi.c src/amd_spi.c -o build/test-amd-spi.exe
    if ($LASTEXITCODE -ne 0) { throw 'AMD SPI test build failed' }
    & ./build/test-amd-spi.exe
    if ($LASTEXITCODE -ne 0) { throw 'AMD SPI tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_spi_nor.c src/spi_nor.c src/amd_spi.c -o build/test-spi-nor.exe
    if ($LASTEXITCODE -ne 0) { throw 'SPI NOR test build failed' }
    & ./build/test-spi-nor.exe
    if ($LASTEXITCODE -ne 0) { throw 'SPI NOR tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_dw_i2c.c src/dw_i2c.c -o build/test-dw-i2c.exe
    if ($LASTEXITCODE -ne 0) { throw 'DesignWare I2C test build failed' }
    & ./build/test-dw-i2c.exe
    if ($LASTEXITCODE -ne 0) { throw 'DesignWare I2C tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_amd_gpio.c src/amd_gpio.c -o build/test-amd-gpio.exe
    if ($LASTEXITCODE -ne 0) { throw 'AMD GPIO test build failed' }
    & ./build/test-amd-gpio.exe
    if ($LASTEXITCODE -ne 0) { throw 'AMD GPIO tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_cr50_spi_regs.c src/cr50_spi_regs.c src/cr50_spi.c src/cr50.c src/cr50_i2c.c -o build/test-cr50-spi-regs.exe
    if ($LASTEXITCODE -ne 0) { throw 'Cr50 SPI register adapter build failed' }
    & ./build/test-cr50-spi-regs.exe
    if ($LASTEXITCODE -ne 0) { throw 'Cr50 SPI register adapter tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_cr50_spi.c src/cr50_spi.c -o build/test-cr50-spi.exe
    if ($LASTEXITCODE -ne 0) { throw 'Cr50 SPI framing build failed' }
    & ./build/test-cr50-spi.exe
    if ($LASTEXITCODE -ne 0) { throw 'Cr50 SPI framing tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_cr50.c src/cr50.c src/cr50_i2c.c -o build/test-cr50.exe
    if ($LASTEXITCODE -ne 0) { throw 'Cr50 test build failed' }
    & ./build/test-cr50.exe
    if ($LASTEXITCODE -ne 0) { throw 'Cr50 tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_tpm_store.c src/tpm_store.c -lbcrypt -o build/test-tpm-store.exe
    if ($LASTEXITCODE -ne 0) { throw 'TPM storage test build failed' }
    & ./build/test-tpm-store.exe
    if ($LASTEXITCODE -ne 0) { throw 'TPM storage tests failed' }
} finally { Pop-Location }
