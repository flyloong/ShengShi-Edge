param([switch]$Probe)
$ErrorActionPreference='Stop'
$receiver = @(Get-PnpDevice -PresentOnly | Where-Object { $_.InstanceId -like 'USB\VID_413D&PID_2107\*' })
if ($receiver.Count -ne 1) { throw 'Connect exactly one VoiceHID RF RX over USB.' }
$parent = (Get-PnpDeviceProperty -InstanceId $receiver[0].InstanceId -KeyName DEVPKEY_Device_Parent).Data
$port = (Get-PnpDeviceProperty -InstanceId $receiver[0].InstanceId -KeyName DEVPKEY_Device_Address).Data
$hubClass = '{f18a0e88-c30c-11d0-8815-00a0c906bed8}'
$hubPrefix = '\\?\' + $parent.Replace('\','#') + '#'
$lines = & pnputil /enum-interfaces /class $hubClass /enabled
$interfaces = @([regex]::Matches(($lines -join "`n"), '(?m)\\\\\?\\[^\r\n]+') |
    ForEach-Object { $_.Value.Trim() } | Where-Object { $_.StartsWith($hubPrefix,[StringComparison]::OrdinalIgnoreCase) })
if ($interfaces.Count -ne 1 -or $port -lt 1) { throw 'Could not identify the receiver USB hub and port.' }
$flags = @()
if ($Probe) { $flags += '--probe' }
& 'C:/analog/cfs/2.3.0/Tools/python/python.exe' -X utf8 (Join-Path $PSScriptRoot 'read_diagnostics.py') $interfaces[0] $port @flags
if ($LASTEXITCODE) { throw 'Receiver diagnostic read failed.' }
