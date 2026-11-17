"""Hash inputs, binaries and logs for the current native Windows experiment."""
import datetime
import hashlib
import json
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[2]

def digest(path):
    h = hashlib.sha256()
    with path.open('rb') as f:
        while chunk := f.read(1024 * 1024): h.update(chunk)
    return {'bytes': path.stat().st_size, 'sha256': h.hexdigest()}

def main():
    paths = ['images/chromeos_16805.36.0_zork_recovery_stable-channel_ZorkMPKeys-v15.bin',
             'images/stock-vmlinuz', 'images/stock-recovery-vmlinuz',
             'images/gumboz-stock-ap.bin', 'images/gumboz-stock-ec.bin',
             'vmm/build/cros-box.exe', 'vmm/include/dsdt.h',
             'vmm/src/windows.c', 'vmm/tools/generate_dsdt.py',
             'vmm/tools/install_guest.py', 'vmm/tests/test_nvram_guest.py',
             'vmm/tools/inspect_installed.py', 'images/installed-kern-a-vmlinuz',
             'vmm/tests/test_installed_boot.py',
             'vmm/src/amd_spi.c', 'vmm/src/spi_nor.c', 'vmm/tests/test_flash_guest.py',
             'logs/nvram-flash-read.log', 'logs/nvram-flash-write.log',
             'logs/nvram-flash-persisted.log', 'logs/nvram-tpm-discovery.log',
             'vmm/test-windows.ps1', 'vmm/tests/test_tpm_discovery.py',
             'vmm/tools/create_flash.py',
             'vmm/src/dw_i2c.c', 'vmm/include/dw_i2c.h', 'vmm/tests/test_dw_i2c.c',
             'vmm/src/amd_gpio.c', 'vmm/include/amd_gpio.h', 'vmm/tests/test_amd_gpio.c',
             'vmm/src/cr50.c', 'vmm/src/cr50_i2c.c', 'vmm/include/cr50.h', 'vmm/tests/test_cr50.c',
             'downloads/pinned-cr50-tpm_registers.c',
             'vmm/tests/tpm_reference_smoke.c', 'vmm/test-tpm-reference.ps1',
             'vmm/build/tpm-reference-smoke.exe',
             'downloads/ms-tpm-20-ref/TPMCmd/tpm/cryptolibs/Ossl/include/Ossl/BnToOsslMath.h',
             'downloads/openssl-3.5.9/crypto/bn/bn_local.h',
             'downloads/openssl-3.5.9/libcrypto.a',
             'downloads/tpm-native-build/tpm/src/libTpm_CoreLib.a',
             'downloads/tpm-native-build/Platform/libTpm_PlatformLib.a',
             'vmm/src/tpm_engine.c', 'vmm/src/tpm_store.c',
             'vmm/include/tpm_engine.h', 'vmm/include/tpm_store.h',
             'vmm/tests/test_tpm_engine.c', 'vmm/tests/test_tpm_store.c',
             'vmm/test-tpm-engine.ps1', 'vmm/tools/prepare_tpm_profile.py',
             'vmm/tools/boot_installed_tpm.py', 'logs/tpm-profile.json',
             'downloads/ms-tpm-20-ref/TPMCmd/TpmConfiguration/TpmConfiguration/TpmProfile_Common.h',
             'downloads/ms-tpm-20-ref/TPMCmd/TpmConfiguration/TpmConfiguration/TpmProfile_Misc.h',
             'downloads/google-tpm2-cr50/Implementation.h',
             'logs/installed-tpm-command.json', 'logs/cros-box-installed-tpm.log',
             'logs/cros-box-installed-tpm-profile1-failure.log', 'logs/nvram-tpm-engine.log',
             'vmm/tools/probe_installed_services.py', 'vmm/tools/inspect_graphics.py',
             'vmm/tools/extract_gpu_roms.py', 'logs/installed-service-probe.log',
             'logs/installed-service-probe-command.json', 'logs/stock-graphics-inventory.json',
             'logs/gpu-roms.json', 'images/gumboz-pci1002-15d8-c1.rom',
             'images/gumboz-pci1002-15dd-c4.rom',
             'downloads/release154-minigbm_helpers.c', 'downloads/release154-minigbm_helpers.h',
             'logs/tpm-native-build.log', 'logs/tpm-platform-build.log',
             'downloads/pinned-tpm-chip.c', 'downloads/pinned-acpi-device.c',
             'downloads/pinned-acpi_device.h',
             'vmm/src/legacy.c', 'vmm/tests/test_legacy.c',
             'downloads/pinned-drivers-pinctrl-pinctrl-amd.c',
             'downloads/pinned-drivers-pinctrl-pinctrl-amd.h',
             'downloads/pinned-amdblocks-gpio_defs.h', 'downloads/pinned-i8259.c',
             'downloads/pinned-i2c-designware-core.h',
             'downloads/pinned-i2c-designware-master.c',
             'downloads/pinned-src-soc-amd-picasso-acpi-sb_fch.asl',
             'downloads/pinned-src-mainboard-google-zork-mainboard.c',
             'logs/installed-boot-inputs.json', 'logs/installed-boot-command.json',
             'downloads/pinned-kernel-tpm_tis_i2c_cr50.c',
             'downloads/pinned-src-mainboard-google-zork-Kconfig.name',
             'downloads/pinned-src-mainboard-google-zork-variants-baseboard-devicetree_dalboz.cb',
             'logs/gumboz-config.raw', 'logs/nvram-write.log', 'logs/nvram-read.log',
             'logs/cros-box-install-no-bios.log', 'logs/cros-box-install.log',
             'logs/cros-box-installed-normal.log']
    paths.append('logs/cros-box-installed-reboot-failure.log')
    record = {
        'recorded_utc': datetime.datetime.now(datetime.timezone.utc).isoformat(),
        'revision': subprocess.check_output(['git', 'rev-parse', 'HEAD'], cwd=ROOT, text=True).strip(),
        'working_tree': subprocess.check_output(['git', 'status', '--short'], cwd=ROOT, text=True),
        'recovery': json.loads((ROOT / 'sources.json').read_text())['recovery'],
        'board_profile': {'board': 'zork', 'variant': 'gumboz', 'sku': 1518796801,
                          'crosid_config_index': 230, 'firmware_manifest_key': 'gumboz',
                          'acpi_hid': 'GOOG0016', 'expected_tpm': 'Cr50 I2C transport with optional persistent reference TPM2 engine',
                          'bundled_coreboot_revision': 'e6103af7ae',
                          'bundled_firmware_version': '13434.771.0'},
        'devices': {'host': 'Windows WHP', 'cpu_count': 1, 'ram_mib': 512,
                    'reset': 'Port 0x64 byte 0xfe: recreate hardware and direct-loader boot; no firmware execution',
                    'note': 'Both NVMe controllers for installation; only writable slot 2 for installed diagnostic boot.',
                    'nvme': [{'bdf': '00:01.0', 'bar': '0xe0000000', 'irq': 6, 'read_only': True},
                             {'bdf': '00:02.0', 'bar': '0xe0010000', 'irq': 13, 'read_only': False}],
                    'vbnv': {'dev_nvram_offset': 42, 'physical_cmos_offset': 56, 'bytes': 16},
                    'i2c3': {'hid': 'AMDI0010', 'uid': 3, 'mmio': '0xfedc5000', 'irq': 11,
                             'original_driver_bound': True, 'slave_backend': 'separate Cr50 I2C slave at 0x50'},
                    'gpio': {'hid': 'AMD0030', 'uid': 0, 'mmio': '0xfed81500', 'irq': 7,
                             'original_driver_bound': True, 'cr50_interrupt_exchange_proven': True},
                    'tpm': {'hid': 'GOOG0005', 'address': '0x50', 'ready_gpio': 3,
                            'original_driver_identity_read': True,
                            'command_engine': 'MS TPM2 ee21db0a941decd3cac67925ea3310873af60ab3, CrOS-Box profile v2',
                            'max_command_response_bytes': 2048, 'rsa_max_bits': 2048,
                            'entropy': 'Windows BCryptGenRandom system-preferred RNG',
                            'nv_bytes': 16384, 'state_format': 'CrOSBoxTPMNVv2',
                            'initialized_with_attachment': True,
                            'original_tpmc_commands_proven': ['getversion', 'selftestfull', 'getrandom']},
                    'gpu': 'not implemented'},
        'installation': {
            'boot_path': 'direct recovery kernel loader; no firmware execution',
            'boot_arguments': 'console=ttyS0,115200 nokaslr noapic pci=conf1 root=/dev/nvme0n1p3 ro rdinit=/bin/sh cros_secure=1',
            'guest_command': 'chromeos-install --dst /dev/nvme1n1 --yes --target_bios secure',
            'target': 'images/cros-box-installed.img',
            'nvram': 'images/cros-box-installed.img.nvram'},
        'flash_probe': {
            'option': '--flash-readonly images/gumboz-stock-ap.bin',
            'experimental_lpc': '00:14.3 1022:790e rev51',
            'experimental_smbus': '00:14.0 1022:790b rev59',
            'jedec': 'ef4018 (compatible virtual part, not verified physical Gumboz part)',
            'spi_mmio': '0xfec10000', 'rom_mapping': '0xff000000, 16MiB, read-only',
            'bulk_read_path': 'mapped ROM; SPI used for discovery/status',
            'persistent_writable_flash': True,
            'writable_option': '--flash-state FILE (separate VM state)',
            'physical_wp_pin': False,
            'power_loss_atomicity': False},
        'security_claims': {'firmware_interface_compatibility': 'partial; see tests and board evidence',
                            'installation_complete': False,
                            'desktop_booted': False,
                            'verified_boot_signature_enforcement': False,
                            'hardware_backed_tpm_security': False,
                            'software_tpm_command_clear_persistence_tested': True,
                            'tpm_clear_lifecycle_complete': False},
        'artifacts': {p: digest(ROOT / p) for p in paths if (ROOT / p).is_file()},
        'absent_artifacts': [p for p in paths if not (ROOT / p).is_file()],
    }
    path = ROOT / 'logs/reproducibility.json'
    path.parent.mkdir(exist_ok=True)
    path.write_text(json.dumps(record, indent=2) + '\n')
    print(path)

if __name__ == '__main__': main()
