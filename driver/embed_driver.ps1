param(
    [string]$SysPath = "$PSScriptRoot\..\build\camra\bin\camra.sys",
    [string]$OutPath = "$PSScriptRoot\..\rocky-external\vendor\rose\camra_driver.hpp"
)

$ErrorActionPreference = 'Stop'

if (-not (Test-Path $SysPath)) {
    Write-Error "driver image not found: $SysPath"
    exit 1
}

$bytes = [System.IO.File]::ReadAllBytes((Resolve-Path $SysPath))
$size = $bytes.Length

$sb = [System.Text.StringBuilder]::new()
[void]$sb.AppendLine('#pragma once')
[void]$sb.AppendLine('#include <cstdint>')
[void]$sb.AppendLine('')
[void]$sb.AppendLine('namespace rose {')
[void]$sb.AppendLine("    constexpr std::uint64_t driver_size = $size;")
[void]$sb.AppendLine('    constexpr std::uint8_t driver_bytes[] = {')

$line = [System.Text.StringBuilder]::new()
for ($i = 0; $i -lt $size; $i++) {
    if ($i % 12 -eq 0) { [void]$line.Clear(); [void]$line.Append('        ') }
    [void]$line.Append(('0x{0:X2}, ' -f $bytes[$i]))
    if ($i % 12 -eq 11 -or $i -eq $size - 1) {
        [void]$sb.AppendLine($line.ToString().TrimEnd())
    }
}

[void]$sb.AppendLine('    };')
[void]$sb.AppendLine('}')

$dir = Split-Path -Parent $OutPath
if (-not (Test-Path $dir)) { New-Item -ItemType Directory -Force -Path $dir | Out-Null }

[System.IO.File]::WriteAllText($OutPath, $sb.ToString(), [System.Text.UTF8Encoding]::new($false))
Write-Host "embedded $size bytes -> $OutPath"
