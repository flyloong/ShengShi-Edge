param([string]$BaselineGestureFile)
$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$out=Join-Path $PSScriptRoot 'build'
New-Item -ItemType Directory -Force $out | Out-Null
$vc='C:/Program Files/Microsoft Visual Studio/18/Community/VC/Tools/MSVC/14.29.30133'
$kit='C:/Program Files (x86)/Windows Kits/10'
$env:INCLUDE="$vc/include;$kit/Include/10.0.26100.0/ucrt;$kit/Include/10.0.26100.0/shared;$kit/Include/10.0.26100.0/um"
$env:LIB="$vc/lib/x64;$kit/Lib/10.0.26100.0/ucrt/x64;$kit/Lib/10.0.26100.0/um/x64"
$env:PATH="$vc/bin/HostX64/x64;$env:PATH"
$gesture=Join-Path $root 'm4/gesture'
$main=Join-Path $gesture 'gesture.c'
if($BaselineGestureFile) { $main=(Resolve-Path $BaselineGestureFile).Path }
Push-Location $out
try {
 & "$vc/bin/HostX64/x64/cl.exe" /nologo /TC /std:c11 /W3 /I $gesture /I "$root/common" "$root/tests/gesture_regression.c" "$root/riscv/src/motion_keys.c" $main "$gesture/gesture_init.c" "$gesture/img_utils.c" "$gesture/rotation.c" "$gesture/tracking.c" /Fe:regression.exe
 if($LASTEXITCODE) { throw 'Compile failed' }
 & ./regression.exe
 exit $LASTEXITCODE
} finally { Pop-Location }
