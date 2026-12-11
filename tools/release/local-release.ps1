# Builds a Windows release of this fork on this machine and, with -Publish, uploads it
# as a GitHub release without running GitHub Actions. The release notes carry the
# [local-release] marker, which the Release workflow skips.
#
# A local release has the Windows archive, its PDBs and a release manifest. It has no
# Linux archive, no installer and no build provenance attestation; publish through
# GitHub Actions (a release without the marker) when those are needed.
param(
    # Release tag, for example 2.6.0-16c.1. Must not exist yet.
    [Parameter(Mandatory = $true)]
    [string]$Tag,
    # Create the GitHub release and upload the files. Without it the files are only built.
    [switch]$Publish,
    # Publish as a draft.
    [switch]$Draft,
    # Also build and run the unit tests before packaging.
    [switch]$Test
)

$ErrorActionPreference = "Stop"
Set-StrictMode -Version Latest

if ($Tag -notmatch '^v?\d+\.\d+\.\d+(?:[-.][0-9A-Za-z]+)*$') {
    throw "Invalid tag '$Tag'. Use a form such as 2.6.0-16c.1."
}

$repositoryRoot = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
Set-Location $repositoryRoot

function Invoke-Checked {
    param([string]$What, [scriptblock]$Command)
    & $Command
    if ($LASTEXITCODE -ne 0) { throw "$What failed (exit code $LASTEXITCODE)." }
}

$cmakeCommand = Get-Command cmake -ErrorAction SilentlyContinue
$cmake = if ($cmakeCommand) {
    $cmakeCommand.Source
} else {
    @(
        "C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe",
        "C:\Program Files\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe",
        "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
    ) | Where-Object { Test-Path -LiteralPath $_ } | Select-Object -First 1
}
if (-not $cmake) { throw "CMake 3.21 or newer is required." }
$ctest = Join-Path (Split-Path -Parent $cmake) "ctest.exe"
$python = (Get-Command python -ErrorAction SilentlyContinue)?.Source
if (-not $python) { throw "Python 3 is required for the provenance gate." }

# Release from exactly what the default branch has on GitHub.
if (git status --porcelain --untracked-files=no) { throw "The working tree has uncommitted changes." }
$branch = git rev-parse --abbrev-ref HEAD
if ($branch -ne "main") { throw "Releases are built from main; the current branch is $branch." }
Invoke-Checked "Fetching origin" { git fetch origin --tags --quiet }
$commit = git rev-parse HEAD
if ($commit -ne (git rev-parse origin/main)) { throw "HEAD does not match origin/main. Push or pull first." }
git rev-parse --verify --quiet "refs/tags/$Tag" | Out-Null
if ($LASTEXITCODE -eq 0) { throw "Tag $Tag already exists." }
if (git submodule status | Where-Object { $_ -match '^[-+U]' }) {
    throw "Submodules are missing or not at the recorded commits. Run: git submodule update --init --recursive"
}

$output = Join-Path $repositoryRoot "build\local-release\$Tag"
if (Test-Path -LiteralPath $output) { Remove-Item -LiteralPath $output -Recurse -Force }
$install = Join-Path $output "install"
New-Item -ItemType Directory -Force -Path $install | Out-Null

if (-not (Test-Path -LiteralPath "vcpkg\vcpkg.exe")) {
    Invoke-Checked "Bootstrapping vcpkg" { & ".\vcpkg\bootstrap-vcpkg.bat" -disableMetrics }
}

# The provenance gate reads the CMake file API reply, which has to be requested before configuring.
New-Item -ItemType File -Force -Path "build\vs2022\.cmake\api\v1\query\codemodel-v2" | Out-Null
Invoke-Checked "Configuring" { & $cmake --preset vs2022 "-DNEXTCLIENT_INSTALL_DIR=$($install.Replace('\', '/'))" }
Invoke-Checked "Building" { & $cmake --build --preset vs2022-release --target BUILD_ALL --parallel }
Invoke-Checked "Provenance gate" {
    & $python nextclient/goldsrc_abi/tools/provenance.py --build-dir build/vs2022 --config Release `
        --allowlist .github/provenance-allowlist.json --report (Join-Path $output "provenance-report.json")
}

if ($Test) {
    Invoke-Checked "Configuring tests" { & $cmake --preset vs2022-tests }
    Invoke-Checked "Building tests" { & $cmake --build --preset vs2022-tests-release --parallel }
    Invoke-Checked "Tests" { & $ctest --test-dir build/vs2022-tests -C Release --output-on-failure }
}

$clientMini = Join-Path $install "cstrike\cl_dlls\client_mini.dll"
if (-not (Test-Path -LiteralPath (Join-Path $install "cstrike.exe")) -or -not (Test-Path -LiteralPath $clientMini)) {
    throw "The install directory is incomplete."
}

$archiveName = "NextClient-$Tag.zip"
$pdbName = "NextClient-$Tag-pdb.zip"
$manifestName = "NextClient-$Tag.release.json"
$archive = Join-Path $output $archiveName
$pdbArchive = Join-Path $output $pdbName
Compress-Archive -Path (Join-Path $install "*") -DestinationPath $archive -CompressionLevel Optimal
Compress-Archive -Path "out\pdb\Release\*.pdb" -DestinationPath $pdbArchive -CompressionLevel Optimal

# What a consumer needs to pin this exact release: the launcher downloads the archive
# and checks these values, and the 1.6 Competitive helper records them next to its pin.
$manifest = [ordered]@{
    schemaVersion    = 1
    # origin by name: in a fork, gh otherwise resolves to the parent repository
    repository       = (gh repo view (git remote get-url origin) --json nameWithOwner --jq .nameWithOwner)
    tag              = $Tag
    commit           = $commit
    archiveName      = $archiveName
    archiveSha256    = (Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash.ToLowerInvariant()
    archiveSizeBytes = (Get-Item -LiteralPath $archive).Length
    clientMiniSha256 = (Get-FileHash -LiteralPath $clientMini -Algorithm SHA256).Hash.ToLowerInvariant()
}
if ($LASTEXITCODE -ne 0 -or -not $manifest.repository) { throw "Could not determine the GitHub repository." }
$manifestPath = Join-Path $output $manifestName
[System.IO.File]::WriteAllText($manifestPath, (($manifest | ConvertTo-Json) + "`n"))

Write-Host ""
Write-Host "Built $Tag from $commit"
Write-Host "  $archive"
Write-Host "  $pdbArchive"
Write-Host "  $manifestPath"

if (-not $Publish) {
    Write-Host "Not published. Run again with -Publish to create the GitHub release."
    exit 0
}

$notes = "Built locally from $commit.`n`nWindows only: no Linux archive, installer or build provenance attestation.`n`n[local-release]"
$arguments = @(
    "release", "create", $Tag, $archive, $pdbArchive, $manifestPath,
    "--repo", $manifest.repository, "--target", $commit, "--title", "NextClient $Tag", "--notes", $notes
)
if ($Draft) { $arguments += "--draft" }
Invoke-Checked "Publishing the release" { & gh @arguments }
Write-Host "Published https://github.com/$($manifest.repository)/releases/tag/$Tag"
