param([string]$BuildDir = 'build-release', [switch]$AcquisitionOnly, [switch]$SpiDma, [switch]$SlowSpi, [switch]$LowRate)
$ErrorActionPreference = 'Stop'
# Prefer PATH; use the STM32Cube bundle inventory if tools were not exported.
foreach ($tool in @('gnu-tools-for-stm32','cmake','ninja')) {
    $exe = @{ 'gnu-tools-for-stm32'='arm-none-eabi-gcc.exe'; cmake='cmake.exe'; ninja='ninja.exe' }[$tool]
    if (-not (Get-Command $exe -ErrorAction SilentlyContinue)) {
        foreach ($root in @('D:\STM32CubeBundles', "$env:LOCALAPPDATA\stm32cube\bundles")) {
            $match = Get-ChildItem -LiteralPath "$root\$tool" -Filter $exe -Recurse -ErrorAction SilentlyContinue | Select-Object -First 1
            if ($match) { $env:PATH = "$($match.DirectoryName);$env:PATH"; break }
        }
    }
}
Push-Location (Split-Path $PSScriptRoot)
try {
    python tools/check_config.py
    if ($LASTEXITCODE) { throw 'Configuration consistency check failed' }
    $diagnosticOption = if ($AcquisitionOnly) { 'ON' } else { 'OFF' }
    $spiDmaOption = if ($SpiDma) { 'ON' } else { 'OFF' }
    $slowSpiOption = if ($SlowSpi) { 'ON' } else { 'OFF' }
    $lowRateOption = if ($LowRate) { 'ON' } else { 'OFF' }
    cmake -S . -B $BuildDir -G Ninja '-DCMAKE_TOOLCHAIN_FILE=cmake/arm-none-eabi.cmake' '-DCMAKE_BUILD_TYPE=Release' "-DAPP_DIAGNOSTIC_NO_FIFO_TX=$diagnosticOption" "-DAPP_DIAGNOSTIC_SPI_DMA=$spiDmaOption" "-DAPP_DIAGNOSTIC_SPI_SLOW=$slowSpiOption" "-DAPP_LOW_RATE=$lowRateOption"
    if ($LASTEXITCODE) { throw 'CMake configure failed' }
    cmake --build $BuildDir
    if ($LASTEXITCODE) { throw 'Firmware build failed' }
} finally { Pop-Location }
