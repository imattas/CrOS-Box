CC ?= cc
CFLAGS = -std=c17 -O2 -g -Wall -Wextra -Werror -D_GNU_SOURCE -Iinclude
BUILD = build
.PHONY: all test clean
all: $(BUILD)/cros-vmm
$(BUILD)/cros-vmm: src/main.c src/boot.c src/nvme.c include/crosvm.h include/nvme.h | $(BUILD)
	$(CC) $(CFLAGS) src/main.c src/boot.c src/nvme.c -o $@
$(BUILD):
	mkdir -p $@
$(BUILD)/test-boot: tests/test_boot.c src/boot.c include/crosvm.h | $(BUILD)
	$(CC) $(CFLAGS) tests/test_boot.c src/boot.c -o $@
$(BUILD)/test-nvme: tests/test_nvme.c src/nvme.c src/boot.c include/nvme.h | $(BUILD)
	$(CC) $(CFLAGS) tests/test_nvme.c src/nvme.c src/boot.c -o $@
test: $(BUILD)/test-boot $(BUILD)/test-nvme
	./$(BUILD)/test-boot
	./$(BUILD)/test-nvme
clean:
	rm -f $(BUILD)/cros-vmm $(BUILD)/test-boot
