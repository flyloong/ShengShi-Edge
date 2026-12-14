param([string]$CfsRoot = 'C:\analog\cfs\2.3.0')
$ErrorActionPreference='Stop'
$elf=(Join-Path $PSScriptRoot 'm4\build\m4.elf').Replace('\','/')
if (!(Test-Path -LiteralPath $elf)) { throw 'Run build.ps1 first.' }
& "$CfsRoot\Tools\python\python.exe" "$PSScriptRoot\tools\verify_build.py" "$PSScriptRoot" "$CfsRoot"
if ($LASTEXITCODE) { throw 'Image validation failed; not flashing.' }
& "$CfsRoot\Tools\openocd\bin\openocd.exe" -s "$CfsRoot\Tools\openocd\share\openocd\scripts" -f interface/cmsis-dap.cfg -f target/max78000.cfg -c "program {$elf} verify reset exit"
if ($LASTEXITCODE) { throw 'OpenOCD programming/verification failed.' }
