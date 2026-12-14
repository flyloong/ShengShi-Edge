$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$out = Join-Path $PSScriptRoot 'build'
New-Item -ItemType Directory -Force $out | Out-Null
$vc = 'C:/Program Files/Microsoft Visual Studio/18/Community/VC/Tools/MSVC/14.29.30133'
$sdk = 'C:/Program Files (x86)/Windows Kits/10'
$version = '10.0.26100.0'
$env:INCLUDE = "$vc/include;$sdk/Include/$version/ucrt;$sdk/Include/$version/shared;$sdk/Include/$version/um"
$env:LIB = "$vc/lib/x64;$sdk/Lib/$version/ucrt/x64;$sdk/Lib/$version/um/x64"
$gesture = Join-Path $root 'm4/gesture'
$sources = @("$root/tests/pad_regression.c", "$root/riscv/src/direction_pad.c", "$gesture/gesture.c", "$gesture/gesture_init.c", "$gesture/img_utils.c", "$gesture/rotation.c", "$gesture/tracking.c")
Push-Location $out
try {
    & "$vc/bin/HostX64/x64/cl.exe" /nologo /TC /std:c11 /W3 /I $gesture /I "$root/common" @sources /Fe:pad-regression.exe
    if ($LASTEXITCODE) { throw 'Direction regression build failed' }
    & ./pad-regression.exe
    exit $LASTEXITCODE
} finally {
    Pop-Location
}

