# Generates the test-signing certificate expected by driver_link.cmd / driver_link_kd.cmd:
#   build\driver\camra_test.pfx (password camra-test-6767)
#   build\driver\camra_test.cer
# Run from the repo root (PowerShell). Trusting the cert for test signing requires
# an elevated shell (writes to LocalMachine stores).
param(
    [string]$Password = 'camra-test-6767',
    [string]$Subject  = 'CN=camra test signing',
    [switch]$Trust
)

$ErrorActionPreference = 'Stop'

$root = Split-Path -Parent $PSScriptRoot
$dir  = Join-Path $root 'build\driver'
New-Item -ItemType Directory -Force -Path $dir | Out-Null

$cert = New-SelfSignedCertificate -Type CodeSigningCert `
    -Subject $Subject -CertStoreLocation Cert:\CurrentUser\My `
    -KeyExportPolicy Exportable -KeyLength 2048 -HashAlgorithm SHA256 `
    -NotAfter (Get-Date).AddYears(5)

$pfxPath = Join-Path $dir 'camra_test.pfx'
$cerPath = Join-Path $dir 'camra_test.cer'
$sec = ConvertTo-SecureString $Password -AsPlainText -Force

Export-PfxCertificate -Cert $cert -FilePath $pfxPath -Password $sec | Out-Null
Export-Certificate  -Cert $cert -FilePath $cerPath | Out-Null

Write-Host "created $pfxPath (password: $Password)"
Write-Host "created $cerPath"

if ($Trust) {
    $isAdmin = ([Security.Principal.WindowsPrincipal] [Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole(
        [Security.Principal.WindowsBuiltInRole]::Administrator)
    if (-not $isAdmin) {
        Write-Warning 'not running elevated - skipping LocalMachine store import'
    } else {
        Import-Certificate -FilePath $cerPath -CertStoreLocation Cert:\LocalMachine\Root | Out-Null
        Import-Certificate -FilePath $cerPath -CertStoreLocation Cert:\LocalMachine\TrustedPublisher | Out-Null
        Write-Host 'trusted in LocalMachine\Root and LocalMachine\TrustedPublisher'
    }
}
