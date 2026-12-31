param(
    [string]$SysPath = "$PSScriptRoot\..\build\camra\bin\camra.sys",
    [string]$OutPath = "$PSScriptRoot\..\camra-external\vendor\camra\camra_driver.hpp",
    [string]$CertPath = "$PSScriptRoot\..\build\driver\camra_test.cer",
    [string]$Namespace = 'camra',
    [string]$Prefix = 'driver'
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
[void]$sb.AppendLine("namespace $Namespace {")
[void]$sb.AppendLine("    constexpr std::uint64_t ${Prefix}_size = $size;")
[void]$sb.AppendLine("    constexpr std::uint8_t ${Prefix}_bytes[] = {")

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

if (Test-Path $CertPath) {
    $cer = [System.IO.File]::ReadAllBytes((Resolve-Path $CertPath))
    $csb = [System.Text.StringBuilder]::new()
    [void]$csb.AppendLine('#pragma once')
    [void]$csb.AppendLine('#include <cstdint>')
    [void]$csb.AppendLine('')
    [void]$csb.AppendLine('namespace camra {')
    [void]$csb.AppendLine("    constexpr std::uint32_t test_cert_size = $($cer.Length);")
    [void]$csb.AppendLine('    constexpr std::uint8_t test_cert_der[] = {')
    $line = [System.Text.StringBuilder]::new()
    for ($i = 0; $i -lt $cer.Length; $i++) {
        if ($i % 12 -eq 0) { [void]$line.Clear(); [void]$line.Append('        ') }
        [void]$line.Append(('0x{0:X2}, ' -f $cer[$i]))
        if ($i % 12 -eq 11 -or $i -eq $cer.Length - 1) {
            [void]$csb.AppendLine($line.ToString().TrimEnd())
        }
    }
    [void]$csb.AppendLine('    };')
    [void]$csb.AppendLine('}')
    $certHeader = (Split-Path -Parent $OutPath) + '\camra_test_cert.hpp'
    [System.IO.File]::WriteAllText($certHeader, $csb.ToString(), [System.Text.UTF8Encoding]::new($false))
    Write-Host "embedded cert $($cer.Length) bytes -> $certHeader"
}
