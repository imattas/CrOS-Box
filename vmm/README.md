# CrOS-Box

An independent, experimental ChromeOS-focused virtual machine monitor. Runs on
Linux KVM (including this machine's Ubuntu WSL2). The runtime does not invoke
QEMU, VirtualBox or Brunch. This is an early hardware implementation, **not yet
a usable ChromeOS desktop**.

Current verified milestone: the original Google zork ChromeOS 154 kernel detects
our PCI NVMe controller, reads the original recovery image, mounts ROOT-A and
starts the original `/sbin/init`. Host-side unit and real KVM integration tests
verify these behaviors. The recovery image is opened read-only.

## Build and test

From Ubuntu/WSL in this directory:

```sh
make all test
python3 tests/integration.py
./build/cros-vmm --self-test
./build/cros-vmm --kernel ../images/stock-vmlinuz \
  --disk ../images/chromeos_16805.36.0_zork_recovery_stable-channel_ZorkMPKeys-v15.bin \
  --run-seconds 30
```

Requires Linux x86-64, GCC or Clang, Make, KVM access and Python 3 for integration
tests. Integration tests requiring Google's recovery image explicitly skip if
it is not present. Kernel/device output goes to stdout; VMM diagnostics go to
stderr. Ctrl+C and the execution time limit stop the VM and release its RAM.

## Implemented

- KVM vCPU, RAM, interrupt controller and PIT integration.
- Linux protected-mode boot protocol, E820 map and validated kernel loading.
- Serial console, minimal RTC, PCI configuration mechanism #1.
- Custom NVMe controller: admin queue, one I/O queue pair, identify, bounded PRP
  DMA, namespace reads, completion phase bits, legacy INTx, write rejection.
- Guest address/length validation and tests with malformed DMA and commands.

## Not yet implemented

Chromebook firmware boot, ACPI/EC/VPD platform, writable installed disk,
networking, input and graphics. The stock zork image has AMD graphics drivers,
not VirtIO graphics support. A valid stock desktop needs an actual supported
device model; spoofed PCI IDs do not implement a GPU. No production verified
boot chain, Google security-chip behavior or hardware attestation is claimed.

The stock image currently reaches startup failures for missing Chromebook
configuration and a read-only recovery STATE partition. These are recorded
limitations, not passing desktop tests.

## Layout

- `src/main.c`: KVM lifecycle, CPU setup and initial device bus.
- `src/boot.c`: bounds checking and stock kernel loader.
- `src/nvme.c`: PCI-visible NVMe device and DMA.
- `tests/`: protocol/boundary tests and real guest execution checks.
- `../logs/cros-box-stock-boot.log`: captured integration boot evidence.
- `../sources.json`: original recovery source and recorded checksums.

Protocol references: [Linux KVM API](https://docs.kernel.org/virt/kvm/api.html),
[Linux x86 boot protocol](https://docs.kernel.org/arch/x86/boot.html), and
[Linux NVMe definitions](https://github.com/torvalds/linux/blob/v6.6/include/linux/nvme.h).
The separate parent `scripts/` and Brunch artifacts belong to the earlier,
superseded QEMU experiment and are not used by CrOS-Box.
