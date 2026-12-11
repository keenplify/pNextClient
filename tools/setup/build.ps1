# Builds output\CounterStrike-pNextClient-Setup.exe. Needs Rust with the i686-pc-windows-msvc
# target and Inno Setup 6 (pass -Compiler when ISCC.exe is not in the default per-user location).
param([string]$Compiler = (Join-Path $env:LOCALAPPDATA 'Programs\Inno Setup 6\ISCC.exe'))
$ErrorActionPreference = 'Stop'
Push-Location $PSScriptRoot
try {
    cargo build --release --locked
    if ($LASTEXITCODE -ne 0) { throw 'The program did not build.' }
    & $Compiler /Q setup.iss
    if ($LASTEXITCODE -ne 0) { throw 'The installer did not build.' }
    Get-FileHash -Algorithm SHA256 output\CounterStrike-pNextClient-Setup.exe | Format-List Path, Hash
} finally {
    Pop-Location
}
