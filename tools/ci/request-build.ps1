# Starts the Build workflow on GitHub for one ref. Nothing builds on push, so this
# is how a build is requested. Requires the GitHub CLI, signed in.
param(
    # Branch or tag to build. Defaults to the current branch.
    [string]$Ref = "",
    # Wait for the run to finish and exit non-zero if it fails.
    [switch]$Watch
)

$ErrorActionPreference = "Stop"
Set-StrictMode -Version Latest

$repositoryRoot = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)

if (-not (Get-Command gh -ErrorAction SilentlyContinue)) {
    throw "The GitHub CLI (gh) is required."
}

if ([string]::IsNullOrWhiteSpace($Ref)) {
    $Ref = git -C $repositoryRoot rev-parse --abbrev-ref HEAD
    if ($LASTEXITCODE -ne 0 -or $Ref -eq "HEAD") {
        throw "Could not determine the current branch; pass -Ref."
    }
}

# Name origin explicitly: in a fork, gh otherwise resolves to the parent repository.
$repository = gh repo view (git -C $repositoryRoot remote get-url origin) --json nameWithOwner --jq .nameWithOwner
if ($LASTEXITCODE -ne 0) { throw "Could not determine the GitHub repository." }

# The workflow builds what is on GitHub, not the local checkout.
$local = git -C $repositoryRoot rev-parse --verify --quiet "refs/heads/$Ref"
$remote = git -C $repositoryRoot ls-remote origin "refs/heads/$Ref" | ForEach-Object { ($_ -split "\s+")[0] }
if ($local -and $remote -and $local -ne $remote) {
    Write-Warning "Local $Ref ($($local.Substring(0, 7))) differs from origin ($($remote.Substring(0, 7))). Push first to build your local commits."
}

$started = (Get-Date).ToUniversalTime().AddSeconds(-5)
gh workflow run build.yml --repo $repository --ref $Ref
if ($LASTEXITCODE -ne 0) { throw "Could not start the Build workflow for $Ref." }

$run = $null
for ($attempt = 0; $attempt -lt 15 -and -not $run; $attempt++) {
    Start-Sleep -Seconds 2
    $run = gh run list --repo $repository --workflow build.yml --branch $Ref --event workflow_dispatch `
        --limit 5 --json databaseId,url,createdAt |
        ConvertFrom-Json |
        Where-Object { ([datetime]$_.createdAt).ToUniversalTime() -ge $started } |
        Select-Object -First 1
}
if (-not $run) { throw "The build was requested, but its run did not appear. Check the Actions tab." }

Write-Host "Build started for ${Ref}: $($run.url)"

if ($Watch) {
    gh run watch $run.databaseId --repo $repository --exit-status
    exit $LASTEXITCODE
}
