param([string]$CfsRoot = 'C:\analog\cfs\2.3.0', [ValidateSet(115200,230400,460800,921600)][int]$Baud=921600)
$ErrorActionPreference = 'Stop'
$projectRoot = [IO.Path]::GetFullPath($PSScriptRoot)
$buildPath = [IO.Path]::GetFullPath((Join-Path $projectRoot 'm4\build'))
if ($buildPath -ne (Join-Path $projectRoot 'm4\build')) { throw 'Unexpected build directory' }
# The SDK loader computes the RISC-V flash origin from an ARM-only link.
# Clean generated outputs so an old ARM map can never produce a stale RV origin.
if (Test-Path -LiteralPath $buildPath) { Remove-Item -LiteralPath $buildPath -Recurse -Force }
$oldPath = $env:PATH
try {
    $env:PATH = "$CfsRoot\Tools\gcc\arm-none-eabi\bin;$CfsRoot\Tools\gcc\riscv-none-elf\bin;$CfsRoot\Tools\git\usr\bin;$CfsRoot;$oldPath"
    $sdk = "$CfsRoot/SDK/MAX".Replace('\','/')
    $build = $buildPath.Replace('\','/')
    & "$CfsRoot\make.exe" -C "$projectRoot\m4" -j1 "MAXIM_PATH=$sdk" BOARD=FTHR_RevA PROJECT=m4 "UART_BAUD=$Baud" "BUILD_DIR=$build" _OS=windows SHELL=cmd.exe release
    if ($LASTEXITCODE) { throw "Dual-core build failed: $LASTEXITCODE" }
    & "$CfsRoot\Tools\python\python.exe" "$projectRoot\tools\verify_build.py" "$projectRoot" "$CfsRoot"
    if ($LASTEXITCODE) { throw 'ELF validation failed' }
} finally { $env:PATH = $oldPath }
