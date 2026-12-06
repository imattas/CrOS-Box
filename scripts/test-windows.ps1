$ErrorActionPreference = 'Stop'
Push-Location (Split-Path -Parent $PSScriptRoot)
try {
    & .venv-tools/Scripts/python.exe tests/test_extract_recovery_shar.py
    if ($LASTEXITCODE -ne 0) { throw 'Static legacy recovery firmware extraction test failed' }
    & python tests/test_prepare_writable_diagnostic_target.py
    if ($LASTEXITCODE -ne 0) { throw 'Writable diagnostic-target GPT regression failed' }
    & .venv-tools/Scripts/python.exe tests/test_all_board_recovery_fetch.py
    if ($LASTEXITCODE -ne 0) { throw 'All-board recovery acquisition tests failed' }
    & .venv-tools/Scripts/python.exe tests/test_recovery_firmware_index.py
    if ($LASTEXITCODE -ne 0) { throw 'Recovery firmware metadata index tests failed' }
    & .venv-tools/Scripts/python.exe tests/test_platform_module_inventory.py
    if ($LASTEXITCODE -ne 0) { throw 'Platform module inventory tests failed' }
    & .venv-tools/Scripts/python.exe tests/test_inventory_board_identity.py
    if ($LASTEXITCODE -ne 0) { throw 'Board identity inventory tests failed' }
    & .venv-tools/Scripts/python.exe tests/test_initramfs_inventory.py
    if ($LASTEXITCODE -ne 0) { throw 'Initramfs inventory failure handling tests failed' }
    & .venv-tools/Scripts/python.exe tests/test_kernel_config_fallback.py
    if ($LASTEXITCODE -ne 0) { throw 'Read-only recovery kernel config fallback tests failed' }
    & .venv-tools/Scripts/python.exe tests/test_audit_kernel_gpu_config.py
    if ($LASTEXITCODE -ne 0) { throw 'Recovery GPU firmware-config audit tests failed' }
    $requiredImages = @(
        'chromeos_16805.36.0_zork_recovery_stable-channel_ZorkMPKeys-v15.bin',
        'all-board-recoveries/zork/chromeos_16883.23.0_zork_recovery_beta-channel_ZorkMPKeys-v15.bin',
        'all-board-recoveries/atlas/chromeos_16883.23.0_atlas_recovery_beta-channel_AtlasMPKeys-v10.bin',
        'all-board-recovery-firmware/atlas-beta-16883.23/atlas/ap.bin',
        'cros-box-zork-16883.23-beta-install.img',
        'cros-box-zork-16883.23-beta-install.img.nvram',
        'cros-box-zork-16883.23-beta-install.img.tpm-v2',
        'zork-16883.23-beta-installed-kern-a-vmlinuz',
        'stock-vmlinuz', 'stock-recovery-vmlinuz', 'gumboz-stock-ap.bin',
        'cros-box-installed.img', 'cros-box-installed.img.tpm-v2',
        'cros-box-fresh-20261117.img', 'cros-box-fresh-20261117.img.tpm-v2', 'fresh-20261117-kern-a-vmlinuz',
        'recovery-firmware/coral-stable/santa/ap.bin',
        'recovery-firmware/coral-stable/babymega/ap.bin',
        'all-board-recoveries/coral/chromeos_16883.23.0_coral_recovery_beta-channel_CoralMPKeys-v28.bin',
        'nautilus-kern-b-vmlinuz', 'nautilus-installed-diagnostic.img',
        'all-board-recoveries/nautilus/chromeos_15886.44.0_nautilus_recovery_stable-channel_mp-v5.bin',
        'all-board-recovery-firmware/nautilus/15886.44.0/nautilus/ap.bin',
        'all-board-recoveries/nami/chromeos_16883.23.0_nami_recovery_beta-channel_NamiMPKeys-v13.bin',
        'all-board-recoveries/nautilus/chromeos_16883.23.0_nautilus_recovery_beta-channel_NautilusMPKeys-v10.bin',
        'all-board-recoveries/volteer/chromeos_16883.10.0_volteer_recovery_beta-channel_VolteerMPKeys-v15.bin'
    )
    foreach ($name in $requiredImages) {
        if (-not (Test-Path -LiteralPath (Join-Path 'images' $name) -PathType Leaf)) {
            throw "Required regression artifact is missing: images/$name"
        }
    }
    foreach ($name in @(
        'nami-16883.23-writable-diagnostic.img',
        'nami-16883.23-writable-diagnostic.img.diagnostic-state.json'
    )) {
        if (-not (Test-Path -LiteralPath (Join-Path 'build' $name) -PathType Leaf)) {
            throw "Required writable Nami diagnostic artifact is missing: build/$name (see docs/nami-writable-diagnostic-target.md)"
        }
    }
    New-Item -ItemType Directory -Force logs | Out-Null
    & .venv-tools/Scripts/python.exe tests/test_graphics_inventory.py
    if ($LASTEXITCODE -ne 0) { throw 'Read-only recovery graphics inventory tests failed' }
    & .venv-tools/Scripts/python.exe tests/test_all_board_coverage.py
    if ($LASTEXITCODE -ne 0) { throw 'All-board recovery coverage report tests failed' }
    & python tests/test_probe_installed_services.py
    if ($LASTEXITCODE -ne 0) { throw 'Installed ChromeOS UI diagnostic collector tests failed' }
    & python tests/test_prepare_writable_diagnostic_target.py
    if ($LASTEXITCODE -ne 0) { throw 'Writable diagnostic target GPT/STATE builder tests failed' }
    & python tests/test_dsdt_pci_routes.py
    if ($LASTEXITCODE -ne 0) { throw 'Generated DSDT PCI interrupt route regression failed' }
    & powershell -NoProfile -ExecutionPolicy Bypass -File scripts/build-windows.ps1
    if ($LASTEXITCODE -ne 0) { throw 'Native build or C tests failed' }
    & python tests/test_gen9_original_pte.py
    if ($LASTEXITCODE -ne 0) { throw 'Original Hatch GGTT encoder regression failed' }
    & python tests/test_gen9_original_insert.py
    if ($LASTEXITCODE -ne 0) { throw 'Original Hatch GGTT insert regression failed' }
    & python tests/test_cml_original_stolen.py
    if ($LASTEXITCODE -ne 0) { throw 'Original Hatch CML stolen discovery regression failed' }
    & python tests/test_original_fence_model.py
    if ($LASTEXITCODE -ne 0) { throw 'Original Hatch fence model regression failed' }
    & python tools/check_gen9_tiling.py
    if ($LASTEXITCODE -ne 0) { throw 'Original Hatch tiling oracle regression failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tools/link_firmware_cpu.c src/x86_firmware.c -o build/link-firmware-cpu.exe
    if ($LASTEXITCODE -ne 0) { throw 'Link software firmware fixture build failed' }
    & python tests/test_link_firmware_tsc.py
    if ($LASTEXITCODE -ne 0) { throw 'Link original firmware timestamp regression failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror tests/test_whp_memory.c -lwinhvplatform -o build/test-whp-memory.exe
    if ($LASTEXITCODE -ne 0) { throw 'WHP memory mapping test build failed' }
    & python -c "import subprocess; subprocess.run(['build/test-whp-memory.exe'], check=True, timeout=10)"
    if ($LASTEXITCODE -ne 0) { throw 'WHP memory mapping tests failed' }
    & python tests/test_ovmf_reset_probe.py --fetch
    if ($LASTEXITCODE -ne 0) { throw 'Pinned OVMF WHP reset-vector execution regression failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_link_boot_scratch.c -o build/test-link-boot-scratch.exe
    if ($LASTEXITCODE -ne 0) { throw 'Link scratchpad test build failed' }
    & build/test-link-boot-scratch.exe
    if ($LASTEXITCODE -ne 0) { throw 'Link scratchpad tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror tools/whp_link_reset_probe.c -lwinhvplatform -o build/whp-link-reset-probe.exe
    if ($LASTEXITCODE -ne 0) { throw 'Link reset probe build failed' }
    & python tests/test_link_reset_scratch.py
    if ($LASTEXITCODE -ne 0) { throw 'Link reset scratchpad integration failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror tools/whp_link_subsystem_probe.c -lwinhvplatform -o build/whp-link-subsystem-probe.exe
    if ($LASTEXITCODE -ne 0) { throw 'Original Link callback probe build failed' }
    & python tests/test_link_subsystem_callback.py
    if ($LASTEXITCODE -ne 0) { throw 'Original Link callback execution test failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tools/whp_apic_delivery_probe.c src/msi_message.c -lwinhvplatform -o build/whp-apic-delivery-probe.exe
    if ($LASTEXITCODE -ne 0) { throw 'WHP MSI delivery probe build failed' }
    & python -c @'
import subprocess
exe = 'build/whp-apic-delivery-probe.exe'
subprocess.run([exe], check=True, timeout=10)
try:
    result = subprocess.run([exe, '--no-eoi'], capture_output=True, timeout=3)
except subprocess.TimeoutExpired as error:
    output = error.stdout or b''
    assert b'stage=2 ' in output and b'stage=3 ' not in output, output
else:
    raise AssertionError(('Missing-EOI control unexpectedly terminated', result.returncode, result.stdout))
print('WHP decoded MSI delivery and bounded missing-EOI control passed')
'@
    if ($LASTEXITCODE -ne 0) { throw 'WHP MSI delivery probe failed' }
    & clang -DTEST_IH_TRANSPORT -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tools/whp_apic_delivery_probe.c src/msi_message.c src/amd_ih_transport.c src/amd_sdma.c -lwinhvplatform -o build/whp-ih-transport-probe.exe
    if ($LASTEXITCODE -ne 0) { throw 'WHP IH transport probe build failed' }
    & python -c @'
import subprocess
exe = 'build/whp-ih-transport-probe.exe'
subprocess.run([exe], check=True, timeout=10)
try:
    result = subprocess.run([exe, '--no-eoi'], capture_output=True, timeout=3)
except subprocess.TimeoutExpired as error:
    output = error.stdout or b''
    assert b'IH published=64 delivered=2' in output and b'stage=3 ' not in output, output
else:
    raise AssertionError(('Missing-EOI IH control unexpectedly terminated', result.returncode, result.stdout))
print('SDMA TRAP / IH DMA / WHP ISR and missing-EOI control passed (synthetic guest)')
'@
    if ($LASTEXITCODE -ne 0) { throw 'WHP IH transport delivery tests failed' }
    & clang -DTEST_IH_TRANSPORT -DTEST_IH_CONTROLLER -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tools/whp_apic_delivery_probe.c src/msi_message.c src/amd_ih_transport.c src/amd_ih_controller.c src/amd_sdma_ih_bridge.c src/amd_sdma.c src/amd_sdma_ring.c src/amd_sdma_queue.c -lwinhvplatform -o build/whp-ih-controller-probe.exe
    if ($LASTEXITCODE -ne 0) { throw 'WHP IH controller probe build failed' }
    & python -c @'
import subprocess
exe = 'build/whp-ih-controller-probe.exe'
subprocess.run([exe], check=True, timeout=10)
try:
    result = subprocess.run([exe, '--no-eoi'], capture_output=True, timeout=3)
except subprocess.TimeoutExpired as error:
    output = error.stdout or b''
    assert b'IH published=64 delivered=2' in output and b'stage=3 ' not in output, output
else:
    raise AssertionError(('Missing-EOI controller unexpectedly terminated', result.returncode, result.stdout))
result = subprocess.run([exe, '--no-ih-ack'], capture_output=True, timeout=10)
assert result.returncode == 1, result
assert b'IH event not accepted' in result.stderr, result
assert b'IH published=32 delivered=1' in result.stdout and b'IH published=64' not in result.stdout, result
assert b'stage=3 ' not in result.stdout, result
result = subprocess.run([exe, '--fail-fence'], capture_output=True, timeout=10)
assert result.returncode == 1 and b'IH event not accepted' in result.stderr, result
assert b'IH published=' not in result.stdout and b'stage=2 ' not in result.stdout, result
print('Queued SDMA fence/TRAP, IH guest acknowledgement, missing-ack/missing-EOI and failed-fence controls passed (synthetic guest)')
'@
    if ($LASTEXITCODE -ne 0) { throw 'WHP IH controller tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tools/whp_ahci_msi_probe.c src/msi_message.c src/ahci_interrupt.c -lwinhvplatform -o build/whp-ahci-msi-probe.exe
    if ($LASTEXITCODE -ne 0) { throw 'WHP AHCI MSI probe build failed' }
    & python -c @'
import subprocess
exe = 'build/whp-ahci-msi-probe.exe'
subprocess.run([exe], check=True, timeout=10)
try:
    result = subprocess.run([exe, '--no-eoi'], capture_output=True, timeout=3)
except subprocess.TimeoutExpired as error:
    output = error.stdout or b''
    assert b'stage=2 ' in output and b'stage=3 ' not in output, output
else:
    raise AssertionError(('AHCI missing-EOI control unexpectedly terminated', result.returncode, result.stdout))
print('WHP AHCI IS-driven MSI and bounded missing-EOI control passed')
'@
    if ($LASTEXITCODE -ne 0) { throw 'WHP AHCI MSI probe failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude -Idevices/ahci tests/test_whp_ahci.c devices/ahci/link_ahci_profile.c src/msi_message.c src/legacy.c src/ahci_pci.c src/pch_sata_ports.c src/pci_memory_bar.c src/ahci_hba.c src/sata_phy.c src/sata_handshake.c src/sata_oob.c src/ahci_port.c src/ahci_engine.c src/ahci_issue.c src/ahci_nondata.c src/ahci_control.c src/ahci_dma_read.c src/ahci_pio.c src/ahci_command.c src/ahci_prdt.c src/ahci_receive.c src/ahci_interrupt.c src/ata_device.c src/ata_disk.c src/disk_backend.c src/boot.c -lwinhvplatform -lwinhvemulation -o build/test-whp-ahci.exe
    if ($LASTEXITCODE -ne 0) { throw 'WHP AHCI integration test build failed' }
    & python -c "import subprocess; subprocess.run(['build/test-whp-ahci.exe'], check=True, timeout=15)"
    if ($LASTEXITCODE -ne 0) { throw 'Synthetic WHP AHCI integration tests failed' }
    & python -c @'
import subprocess
try:
    result = subprocess.run(['build/test-whp-ahci.exe', '--msi-no-eoi'], capture_output=True, timeout=3)
except subprocess.TimeoutExpired as error:
    output = error.stdout or b''
    assert b'MSI submitted=2 handler_count=1' in output and b'msi-route=1 io=' not in output, output
else:
    raise AssertionError(('Configured AHCI MSI missing-EOI control unexpectedly terminated', result.returncode, result.stdout))
print('Guest-configured AHCI MSI missing-EOI control passed')
'@
    if ($LASTEXITCODE -ne 0) { throw 'Guest-configured AHCI MSI negative control failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror tests/test_whp_msr_actions.c -lwinhvplatform -o build/test-whp-msr-actions.exe
    if ($LASTEXITCODE -ne 0) { throw 'WHP MSR capability test build failed' }
    & python -c "import subprocess; subprocess.run(['build/test-whp-msr-actions.exe'], check=True, timeout=10)"
    if ($LASTEXITCODE -ne 0) { throw 'WHP MSR capability test failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror tools/whp_cpuid_state_probe.c -lwinhvplatform -o build/whp-cpuid-state-probe.exe
    if ($LASTEXITCODE -ne 0) { throw 'CPUID state probe build failed' }
    & python tests/test_cpuid_osxsave_native.py
    if ($LASTEXITCODE -ne 0) { throw 'Native CPUID OSXSAVE policy comparison failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror tools/whp_amd_contract_probe.c -lwinhvplatform -o build/whp-amd-contract-probe.exe
    if ($LASTEXITCODE -ne 0) { throw 'AMD CPU policy probe build failed' }
    & python tests/test_eve_cpu_policy.py
    if ($LASTEXITCODE -ne 0) { throw 'Original Eve CPU policy and recovery regression failed' }
    & python tests/test_eve_virtio_pci.py
    if ($LASTEXITCODE -ne 0) { throw 'Original Eve VirtIO PCI discovery regression failed' }
    & python tests/test_eve_initramfs_modules.py
    if ($LASTEXITCODE -ne 0) { throw 'Original Eve initramfs/module packaging regression failed' }
    & python tests/test_eve_virtio_driver.py
    if ($LASTEXITCODE -ne 0) { throw 'Original Eve VirtIO module-to-command diagnostic failed' }
    & python tests/test_eve_virtio_2d.py
    & python tests/test_gpu_capability_matrix.py
    if ($LASTEXITCODE -ne 0) { throw 'Original Eve VirtIO 2D initialization diagnostic failed' }
    & python tests/test_eve_kbl_gpu.py
    if ($LASTEXITCODE -ne 0) { throw 'Original Eve Kaby Lake GPU PCI-boundary regression failed' }
    & python tests/test_eve_identity.py
    if ($LASTEXITCODE -ne 0) { throw 'Original Eve ROM identity and configuration regression failed' }
    & python tests/test_nautilus_identity.py
    if ($LASTEXITCODE -ne 0) { throw 'Original Nautilus ROM identity and configuration regression failed' }
    & python tests/test_nautilus_virtio_display.py
    if ($LASTEXITCODE -ne 0) { throw 'Original Nautilus VirtIO module and frecon scanout regression failed' }
    & python tests/test_nami_virtio_net_guest.py
    if ($LASTEXITCODE -ne 0) { throw 'Original Nami VirtIO-net driver integration regression failed' }
    & python tests/test_nautilus_e1000_guest.py
    if ($LASTEXITCODE -ne 0) { throw 'Original Nautilus e1000 driver integration regression failed' }
    & python tests/test_volteer_e1000_guest.py
    if ($LASTEXITCODE -ne 0) { throw 'Original Volteer e1000 driver integration regression failed' }
    & python tests/test_nami_writable_normal_init.py
    if ($LASTEXITCODE -ne 0) { throw 'Original Nami writable normal-init integration regression failed' }
    & python tests/test_nami_virtio_display.py
    if ($LASTEXITCODE -ne 0) { throw 'Original Nami VirtIO display/frecon integration regression failed' }
    & python tests/test_eve_normal_startup.py
    if ($LASTEXITCODE -ne 0) { throw 'Original Eve normal-init driver loading regression failed' }
    & python tests/test_eve_display.py
    if ($LASTEXITCODE -ne 0) { throw 'Original Eve Windows scanout regression failed' }
    & python tests/test_ps2_original_keymap.py
    if ($LASTEXITCODE -ne 0) { throw 'Original atkbd keymap comparison failed' }
    & python tests/test_eve_aux_contract.py
    if ($LASTEXITCODE -ne 0) { throw 'Original Eve AUX controller contract failed' }
    & python tests/test_ec_packet_original.py
    if ($LASTEXITCODE -ne 0) { throw 'Original EC packet differential tests failed' }
    & python tests/test_eve_ec_inventory.py
    if ($LASTEXITCODE -ne 0) { throw 'Original Eve EC inventory tests failed' }
    & python tests/test_ec_eve_profile.py
    if ($LASTEXITCODE -ne 0) { throw 'Original Eve EC image binding regression failed' }
    & python tests/test_ec_pd_hash_original.py
    if ($LASTEXITCODE -ne 0) { throw 'Original EC PD hash comparison failed' }
    & python tests/test_ec_version_original.py
    if ($LASTEXITCODE -ne 0) { throw 'Original EC version comparison failed' }
    & python tests/test_ec_flash_info_original.py
    if ($LASTEXITCODE -ne 0) { throw 'Original EC flash geometry comparison failed' }
    & python tests/test_ec_userspace_original.py
    if ($LASTEXITCODE -ne 0) { throw 'Original EC userspace regression failed' }
    & python tests/test_ec_pd_discovery_original.py
    if ($LASTEXITCODE -ne 0) { throw 'Original EC PD discovery comparison failed' }
    & python tests/test_ec_pd_power_original.py
    if ($LASTEXITCODE -ne 0) { throw 'Original EC PD power comparison failed' }
    & python tests/test_ec_console_original.py
    if ($LASTEXITCODE -ne 0) { throw 'Original EC console comparison failed' }
    & python tests/test_ec_panic_original.py
    if ($LASTEXITCODE -ne 0) { throw 'Original panic comparison failed' }
    & python tests/test_ec_pd_identity_original.py
    if ($LASTEXITCODE -ne 0) { throw 'Original PD identity comparison failed' }
    & python tests/test_ec_motion_original.py
    if ($LASTEXITCODE -ne 0) { throw 'Original EC motion comparison failed' }
    & python tests/test_ec_events_original.py
    if ($LASTEXITCODE -ne 0) { throw 'Original EC event-mask comparison failed' }
    & python tests/test_ec_dispatch_original.py
    if ($LASTEXITCODE -ne 0) { throw 'Original EC machine-code dispatch comparison failed' }
    & python tests/test_ec_lpc_original.py
    if ($LASTEXITCODE -ne 0) { throw 'Original Eve EC LPC negotiation regression failed' }
    & python tests/test_ec_read_commands.py
    if ($LASTEXITCODE -ne 0) { throw 'Original Eve EC read-command tests failed' }
    & python tests/test_eve_keyboard.py
    if ($LASTEXITCODE -ne 0) { throw 'Original Eve PS/2 evdev regression failed' }
    & python tests/test_eve_mouse.py
    if ($LASTEXITCODE -ne 0) { throw 'Original Eve PS/2 mouse evdev regression failed' }
    & python tests/test_eve_console.py
    if ($LASTEXITCODE -ne 0) { throw 'Original Eve visible console input regression failed' }
    & python tests/test_eve_tpm_polling.py
    if ($LASTEXITCODE -ne 0) { throw 'Original Eve Cr50 polling regression failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror tests/test_whp_xsave.c -lwinhvplatform -o build/test-whp-xsave.exe
    if ($LASTEXITCODE -ne 0) { throw 'WHP XSAVE test build failed' }
    & python -c "import subprocess; subprocess.run(['build/test-whp-xsave.exe'], check=True, timeout=10)"
    if ($LASTEXITCODE -ne 0) { throw 'WHP XSAVE test failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror tests/test_whp_exception_delivery.c -lwinhvplatform -o build/test-whp-exception-delivery.exe
    if ($LASTEXITCODE -ne 0) { throw 'WHP exception delivery test build failed' }
    & python -c "import subprocess; subprocess.run(['build/test-whp-exception-delivery.exe'], check=True, timeout=10)"
    if ($LASTEXITCODE -ne 0) { throw 'WHP exception delivery tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -I include tests/test_whp_fetch.c src/whp_fetch.c -lwinhvplatform -o build/test-whp-fetch.exe
    if ($LASTEXITCODE -ne 0) { throw 'WHP instruction fetch test build failed' }
    & python -c "import subprocess; subprocess.run(['build/test-whp-fetch.exe'], check=True, timeout=10)"
    if ($LASTEXITCODE -ne 0) { throw 'WHP instruction fetch tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -I include tests/test_whp_intel_misc.c src/intel_misc.c src/intel_misc_decode.c src/whp_fetch.c -lwinhvplatform -o build/test-whp-intel-misc.exe
    if ($LASTEXITCODE -ne 0) { throw 'WHP Intel misc integration test build failed' }
    & python -c "import subprocess; subprocess.run(['build/test-whp-intel-misc.exe'], check=True, timeout=10)"
    if ($LASTEXITCODE -ne 0) { throw 'WHP Intel misc integration tests failed' }
    & powershell -NoProfile -ExecutionPolicy Bypass -File scripts/test-tpm-engine.ps1
    if ($LASTEXITCODE -ne 0) { throw 'Native TPM engine lifecycle tests failed' }
    & powershell -NoProfile -ExecutionPolicy Bypass -File scripts/test-vboot-native.ps1
    if ($LASTEXITCODE -ne 0) { throw 'Native vboot signature verification tests failed' }
    & python tools/inspect_installed.py
    if ($LASTEXITCODE -ne 0) { throw 'Installed partition inspection failed' }
    foreach ($test in @('test_guest_output.py', 'test_create_disk.py', 'test_install_runner.py', 'test_kernel_selection.py', 'test_i915_candidate_audit.py', 'test_coral_gpu_identity_evidence.py', 'test_virtio_candidate_ranking.py', 'test_cpu_profile_registry.py', 'test_latest_zork_beta.py', 'test_atom_inventory.py', 'test_atom_control_flow.py', 'test_gpu_rom_selection.py', 'test_firmware_stage_inventory.py', 'test_firmware_cpu.py', 'test_gpu_probe_guest.py', 'windows_integration.py', 'test_nvram_guest.py',
                       'test_flash_guest.py', 'test_tpm_discovery.py', 'test_signature_guest.py', 'test_installed_boot.py', 'test_fresh_installed.py', 'test_reserved_boot.py', 'test_link_loader.py', 'test_link_msr_stop.py', 'test_link_root_binding.py', 'test_recovery_boot_binding.py', 'test_recovery_kernel_verifier.py', 'test_santa_vbt.py')) {
        $testPath = Join-Path 'tests' $test
        if ($test -in @('test_firmware_stage_inventory.py', 'test_i915_candidate_audit.py')) {
            & .venv-tools/Scripts/python.exe $testPath
        } else {
            & python $testPath
        }
        if ($LASTEXITCODE -ne 0) { throw "Regression failed: $test" }
    }
    Write-Output 'All native Windows compatibility regressions passed. This does not certify a working desktop or Verified Boot.'
} finally { Pop-Location }
