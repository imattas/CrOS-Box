# Nami e1000 guest integration

## Original module bind probe

An unchanged Nami Beta 16883.23 recovery image was attached read-only and
booted with its extracted original KERN-B. The verified signed `dm=` table
was retained, substituting the KERN-A partition GUID established by the
recovery binding audit. The only diagnostic guest command was an `init=/bin/sh`
script that mounted proc, sysfs, and devtmpfs, ran `/sbin/modprobe -v e1000`,
printed the recent kernel log, and then kept PID 1 alive with `sleep`.
No guest files or partitions were modified.

Image: `images/all-board-recoveries/nami/chromeos_16883.23.0_nami_recovery_beta-channel_NamiMPKeys-v13.bin`

- Recovery image SHA-256: `61df07820402f72b49d4186c36b8ee0a9df8f289b09d4115b1b5dccc650ba24e`
- Original kernel: Linux `5.4.302-23889-g53878e86bcb0`
- Kernel SHA-256: `019b61871b74cd5246137b2b6ca3cec972e862474beb2d36cda855598a8f6353`
- Captured output: [`logs/nami-16883.23-e1000-modprobe.log`](../logs/nami-16883.23-e1000-modprobe.log)
- Log SHA-256: `67e5f836b566163e7f05e4a32e9e0df78d8302ee77dd31f65fd994747d32c241`

The original module was loaded from the matching root filesystem under
LoadPin. Linux allowed it to bind to PCI `00:04.0` (`8086:100e`), enabled the
device, and logged `eth0` with MAC `02:00:00:10:00:00` and the Intel PRO/1000
network connection name. CrOS-Box recorded e1000 MMIO reads and writes at
BAR0 `0xd2100000`; none were marked unsupported. The guest stayed running
until the configured time limit. The recovery image hash was unchanged after
the run.

This is guest integration evidence that the stock Nami e1000 module can load,
bind, and create a network interface against this virtual PCI/MMIO model. It
does not establish interface-up state, carrier, packet transmission or
reception, DHCP, internet access, sign-in, or normal-boot autoload. The VMM
reports that its host packet backend is absent. The run used a diagnostic
shell and is not evidence of normal ChromeOS startup or a graphical desktop.

The captured trace includes repeated reads from BAR0 offset `0x8` and repeated
reads and writes at offset `0x10` following device setup. They were handled by
the model, but this run does not establish why those accesses repeat or prove
subsequent network functionality. No separate unsupported e1000 MMIO access
was observed before the run timeout.

## Host packet-backend availability

A 2026-12-04 host check found the active 10GbE adapter, but Npcap/WinPcap and
`wpcap.dll` are not installed on this Windows system. No capture driver was
installed and no partial live-network guest run was started. Therefore the
Nami guest's original VirtIO-net integration remains component/guest-driver
evidence only; it has not reached DHCP or internet access. The separate Npcap
E1000 receive path remains explicitly stopped because live Npcap packet
metadata does not establish received-frame FCS provenance or the complete
82540 receive-filter/completion contract. Npcap's [live packet API](https://npcap.com/guide/wpcap/pcap.html)
reports captured and original packet lengths, while its [savefile format](https://npcap.com/guide/wpcap/pcap-savefile.html)
defines FCS length as unknown when the file metadata does not indicate it; that
does not provide a universal live-adapter FCS assertion.
