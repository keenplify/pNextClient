# Builds the Goldberg emulator (dep/gbe_fork) for Windows and copies the DLL into out/gbe, where
# the install manifest picks it up as steam_api_gbe.dll — the Steam API fallback the steam_api
# proxy loads when Steam is not running. Needs Visual Studio 2026 (the emulator's build scripts
# target vs2026). Run once after checking out the submodule (and again when it advances); the
# install step fails loudly if the file is missing.
$ErrorActionPreference = 'Stop'
Set-Location (Split-Path $PSScriptRoot -Parent)

$gbe = 'dep/gbe_fork'
$premake = Join-Path $gbe 'third-party/common/win/premake/premake5.exe'
if (-not (Test-Path $premake)) {
    throw "premake5.exe not found in $gbe. Check out the submodules first (git submodule update --init --recursive)."
}

Push-Location $gbe
try {
    & .\build_win_premake.bat --deps
    if ($LASTEXITCODE -ne 0) { throw 'Goldberg emulator dependency build failed.' }
    # Protobuf's compiler is memory-hungry; keep the parallel compiler count bounded so the
    # hosted runner (16 GB) does not OOM.
    & .\build_win_premake.bat --j 3
    if ($LASTEXITCODE -ne 0) { throw 'Goldberg emulator build failed.' }
}
finally {
    Pop-Location
}

$artifact = Join-Path $gbe 'build/win/vs2026/release/regular/x86/steam_api.dll'
if (-not (Test-Path $artifact)) {
    # The platform folder name differs between premake versions; find the regular 32-bit build.
    $artifact = Get-ChildItem -Path (Join-Path $gbe 'build/win') -Recurse -Filter 'steam_api.dll' |
        Where-Object { $_.FullName -match 'regular' -and $_.FullName -notmatch 'experimental' -and $_.FullName -match 'x86|Win32' } |
        Select-Object -First 1 -ExpandProperty FullName
}
if (-not $artifact -or -not (Test-Path $artifact)) {
    throw "The build finished but no regular 32-bit steam_api.dll was found under $gbe/build/win."
}
New-Item -ItemType Directory -Force -Path out/gbe | Out-Null
Copy-Item -LiteralPath $artifact -Destination out/gbe/steam_api_gbe.dll
Write-Host 'Built out/gbe/steam_api_gbe.dll'
