param([ValidateSet(2500000,5000000)][int]$LinkBaud=2500000)
$ErrorActionPreference='Stop'
& 'C:/analog/cfs/2.3.0/Tools/python/python.exe' -X utf8 (Join-Path $PSScriptRoot 'build.py') --baud $LinkBaud
if($LASTEXITCODE){throw 'CH582 build failed'}
