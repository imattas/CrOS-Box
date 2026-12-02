CC ?= cc
CFLAGS = -std=c17 -O2 -g -Wall -Wextra -Werror -D_GNU_SOURCE -Iinclude
BUILD = build
.PHONY: all test integration clean
all: $(BUILD)/cros-vmm
$(BUILD)/stop-boundary.so: tests/stop_boundary.c | $(BUILD)
	$(CC) $(CFLAGS) -fPIC -shared $< -ldl -o $@
$(BUILD)/cros-vmm: src/main.c src/boot.c src/nvme.c src/disk_backend.c src/uart.c include/crosvm.h include/nvme.h include/disk_backend.h include/uart.h | $(BUILD)
	$(CC) $(CFLAGS) src/main.c src/boot.c src/nvme.c src/disk_backend.c src/uart.c -o $@
$(BUILD):
	mkdir -p $@
$(BUILD)/test-boot: tests/test_boot.c src/boot.c include/crosvm.h | $(BUILD)
	$(CC) $(CFLAGS) tests/test_boot.c src/boot.c -o $@
$(BUILD)/test-nvme: tests/test_nvme.c src/nvme.c src/disk_backend.c src/boot.c include/nvme.h include/disk_backend.h | $(BUILD)
	$(CC) $(CFLAGS) tests/test_nvme.c src/nvme.c src/disk_backend.c src/boot.c -o $@
$(BUILD)/test-uart: tests/test_uart.c src/uart.c include/uart.h | $(BUILD)
	$(CC) $(CFLAGS) tests/test_uart.c src/uart.c -o $@
$(BUILD)/test-disk-backend: tests/test_disk_backend.c src/disk_backend.c include/disk_backend.h | $(BUILD)
	$(CC) $(CFLAGS) tests/test_disk_backend.c src/disk_backend.c -o $@
$(BUILD)/test-ahci-prdt: tests/test_ahci_prdt.c src/ahci_prdt.c src/boot.c include/ahci_prdt.h include/crosvm.h | $(BUILD)
	$(CC) $(CFLAGS) tests/test_ahci_prdt.c src/ahci_prdt.c src/boot.c -o $@
$(BUILD)/test-ata-disk: tests/test_ata_disk.c src/ata_disk.c src/ahci_prdt.c src/disk_backend.c src/boot.c include/ata_disk.h include/ahci_prdt.h include/disk_backend.h include/crosvm.h | $(BUILD)
	$(CC) $(CFLAGS) tests/test_ata_disk.c src/ata_disk.c src/ahci_prdt.c src/disk_backend.c src/boot.c -o $@
$(BUILD)/test-ahci-command: tests/test_ahci_command.c src/ahci_command.c src/ahci_prdt.c src/boot.c include/ahci_command.h include/ahci_prdt.h include/crosvm.h | $(BUILD)
	$(CC) $(CFLAGS) tests/test_ahci_command.c src/ahci_command.c src/ahci_prdt.c src/boot.c -o $@
$(BUILD)/test-ata-device: tests/test_ata_device.c src/ata_device.c src/ahci_command.c src/ahci_prdt.c src/ata_disk.c src/disk_backend.c src/boot.c include/ata_device.h include/ata_disk.h include/disk_backend.h include/ahci_command.h include/ahci_prdt.h include/crosvm.h | $(BUILD)
	$(CC) $(CFLAGS) tests/test_ata_device.c src/ata_device.c src/ahci_command.c src/ahci_prdt.c src/ata_disk.c src/disk_backend.c src/boot.c -o $@
$(BUILD)/test-ahci-receive: tests/test_ahci_receive.c src/ahci_receive.c src/boot.c include/ahci_receive.h include/crosvm.h | $(BUILD)
	$(CC) $(CFLAGS) tests/test_ahci_receive.c src/ahci_receive.c src/boot.c -o $@
$(BUILD)/test-ahci-control: tests/test_ahci_control.c src/ahci_control.c src/ahci_receive.c src/ata_device.c src/ahci_command.c src/ahci_prdt.c src/ata_disk.c src/disk_backend.c src/boot.c include/ahci_control.h include/ahci_receive.h include/ata_device.h include/ahci_command.h include/ahci_prdt.h include/ata_disk.h include/disk_backend.h include/crosvm.h | $(BUILD)
	$(CC) $(CFLAGS) tests/test_ahci_control.c src/ahci_control.c src/ahci_receive.c src/ata_device.c src/ahci_command.c src/ahci_prdt.c src/ata_disk.c src/disk_backend.c src/boot.c -o $@
$(BUILD)/test-pch-sata-ports: tests/test_pch_sata_ports.c src/pch_sata_ports.c include/pch_sata_ports.h | $(BUILD)
	$(CC) $(CFLAGS) tests/test_pch_sata_ports.c src/pch_sata_ports.c -o $@
$(BUILD)/test-ahci-interrupt: tests/test_ahci_interrupt.c src/ahci_interrupt.c src/ahci_receive.c src/boot.c include/ahci_interrupt.h include/ahci_receive.h include/crosvm.h | $(BUILD)
	$(CC) $(CFLAGS) tests/test_ahci_interrupt.c src/ahci_interrupt.c src/ahci_receive.c src/boot.c -o $@
$(BUILD)/test-ahci-pio: tests/test_ahci_pio.c src/ahci_pio.c src/ahci_receive.c src/ahci_prdt.c src/boot.c include/ahci_pio.h include/ahci_receive.h include/ahci_prdt.h include/crosvm.h | $(BUILD)
	$(CC) $(CFLAGS) tests/test_ahci_pio.c src/ahci_pio.c src/ahci_receive.c src/ahci_prdt.c src/boot.c -o $@
test: $(BUILD)/test-boot $(BUILD)/test-nvme $(BUILD)/test-uart $(BUILD)/test-disk-backend $(BUILD)/test-ahci-prdt $(BUILD)/test-ata-disk $(BUILD)/test-ahci-command $(BUILD)/test-ata-device $(BUILD)/test-ahci-receive $(BUILD)/test-ahci-control $(BUILD)/test-pch-sata-ports $(BUILD)/test-ahci-interrupt $(BUILD)/test-ahci-pio
	./$(BUILD)/test-boot
	./$(BUILD)/test-nvme
	./$(BUILD)/test-uart
	./$(BUILD)/test-disk-backend
	./$(BUILD)/test-ahci-prdt
	./$(BUILD)/test-ata-disk
	./$(BUILD)/test-ahci-command
	./$(BUILD)/test-ata-device
	./$(BUILD)/test-ahci-receive
	./$(BUILD)/test-ahci-control
	./$(BUILD)/test-pch-sata-ports
	./$(BUILD)/test-ahci-interrupt
	./$(BUILD)/test-ahci-pio
clean:
	rm -f $(BUILD)/cros-vmm $(BUILD)/test-boot $(BUILD)/test-nvme $(BUILD)/test-uart $(BUILD)/test-disk-backend $(BUILD)/test-ahci-prdt $(BUILD)/test-ata-disk $(BUILD)/test-ahci-command $(BUILD)/test-ata-device $(BUILD)/test-ahci-receive $(BUILD)/test-ahci-control $(BUILD)/test-pch-sata-ports $(BUILD)/test-ahci-interrupt $(BUILD)/test-ahci-pio $(BUILD)/stop-boundary.so
integration: all $(BUILD)/stop-boundary.so
	python3 tests/integration.py
