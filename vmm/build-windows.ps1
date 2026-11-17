$ErrorActionPreference = 'Stop'
Push-Location $PSScriptRoot
try {
    New-Item -ItemType Directory -Force build | Out-Null
    & python tools/generate_dsdt.py --check
    if ($LASTEXITCODE -ne 0) { throw 'Generated firmware header is stale' }
    & clang -std=c17 -O2 -g -Wall -Wextra -Werror -Iinclude src/windows.c src/uart.c src/boot.c src/legacy.c src/nvme.c src/firmware.c src/amd_spi.c src/spi_nor.c src/dw_i2c.c src/amd_gpio.c src/cr50.c src/cr50_i2c.c -lwinhvplatform -lwinhvemulation -o build/cros-box.exe
    if ($LASTEXITCODE -ne 0) { throw 'Windows build failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_boot.c src/boot.c -o build/test-boot.exe
    if ($LASTEXITCODE -ne 0) { throw 'Boot test build failed' }
    & ./build/test-boot.exe
    if ($LASTEXITCODE -ne 0) { throw 'Boot tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_uart.c src/uart.c -o build/test-uart.exe
    if ($LASTEXITCODE -ne 0) { throw 'UART test build failed' }
    & ./build/test-uart.exe
    if ($LASTEXITCODE -ne 0) { throw 'UART tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_legacy.c src/legacy.c -o build/test-legacy.exe
    if ($LASTEXITCODE -ne 0) { throw 'Legacy device test build failed' }
    & ./build/test-legacy.exe
    if ($LASTEXITCODE -ne 0) { throw 'Legacy device tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_nvme.c src/nvme.c src/boot.c -o build/test-nvme.exe
    if ($LASTEXITCODE -ne 0) { throw 'NVMe test build failed' }
    & ./build/test-nvme.exe
    if ($LASTEXITCODE -ne 0) { throw 'NVMe tests failed' }
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_firmware.c src/firmware.c src/boot.c -o build/test-firmware.exe
    if ($LASTEXITCODE -ne 0) { throw 'Firmware test build failed' }
    & ./build/test-firmware.exe
    if ($LASTEXITCODE -ne 0) { throw 'Firmware tests failed' }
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
    & clang -std=c17 -O2 -Wall -Wextra -Werror -Iinclude tests/test_cr50.c src/cr50.c src/cr50_i2c.c -o build/test-cr50.exe
    if ($LASTEXITCODE -ne 0) { throw 'Cr50 test build failed' }
    & ./build/test-cr50.exe
    if ($LASTEXITCODE -ne 0) { throw 'Cr50 tests failed' }
} finally { Pop-Location }
