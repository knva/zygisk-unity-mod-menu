[CmdletBinding()]
param(
    [string]$AndroidSdkRoot,
    [string]$JavaHome,
    [switch]$SkipSetup,
    [switch]$SkipLicenses,
    [switch]$Clean
)

$ErrorActionPreference = 'Stop'
$repoRoot = Split-Path -Parent $PSScriptRoot
Set-Location -LiteralPath $repoRoot

if (-not $SkipSetup) {
    $setupScript = Join-Path $PSScriptRoot 'setup-local-debug.ps1'
    $setupArgs = @{}
    if (-not [string]::IsNullOrWhiteSpace($AndroidSdkRoot)) {
        $setupArgs.AndroidSdkRoot = $AndroidSdkRoot
    }
    if (-not [string]::IsNullOrWhiteSpace($JavaHome)) {
        $setupArgs.JavaHome = $JavaHome
    }
    if ($SkipLicenses) {
        $setupArgs.SkipLicenses = $true
    }
    & $setupScript @setupArgs
    if ($LASTEXITCODE -ne 0) {
        throw "Local Android environment setup failed with exit code $LASTEXITCODE"
    }
}

if (-not (Test-Path -LiteralPath (Join-Path $repoRoot 'local.properties') -PathType Leaf)) {
    throw 'local.properties is missing. Run setup-local-debug.ps1 first or omit -SkipSetup.'
}

if ($Clean) {
    $nativeBuildDir = Join-Path $repoRoot 'module\.cxx'
    if (Test-Path -LiteralPath $nativeBuildDir) {
        Remove-Item -LiteralPath $nativeBuildDir -Recurse -Force
    }
    & (Join-Path $repoRoot 'gradlew.bat') 'clean' '--no-daemon'
    if ($LASTEXITCODE -ne 0) {
        throw "Gradle clean failed with exit code $LASTEXITCODE"
    }
}

Write-Host 'Building debug Magisk module...'
& (Join-Path $repoRoot 'gradlew.bat') 'zipDebug' '--no-daemon' '--stacktrace'
if ($LASTEXITCODE -ne 0) {
    throw "Gradle debug build failed with exit code $LASTEXITCODE"
}

$debugZips = @(Get-ChildItem -LiteralPath (Join-Path $repoRoot 'out') -Filter '*-debug.zip' -File -ErrorAction SilentlyContinue)
if ($debugZips.Count -eq 0) {
    throw 'Gradle completed but no debug module ZIP was found in out.'
}

Write-Host 'Debug module generated:'
$debugZips | ForEach-Object { Write-Host "  $($_.FullName)" }
