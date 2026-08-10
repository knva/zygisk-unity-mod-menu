[CmdletBinding()]
param(
    [string]$AndroidSdkRoot,
    [string]$JavaHome,
    [switch]$SkipLicenses
)

$ErrorActionPreference = 'Stop'
$repoRoot = Split-Path -Parent $PSScriptRoot

if ([string]::IsNullOrWhiteSpace($AndroidSdkRoot)) {
    if (-not [string]::IsNullOrWhiteSpace($env:ANDROID_SDK_ROOT)) {
        $AndroidSdkRoot = $env:ANDROID_SDK_ROOT
    } elseif (-not [string]::IsNullOrWhiteSpace($env:ANDROID_HOME)) {
        $AndroidSdkRoot = $env:ANDROID_HOME
    } elseif (-not [string]::IsNullOrWhiteSpace($env:LOCALAPPDATA)) {
        $AndroidSdkRoot = Join-Path $env:LOCALAPPDATA 'Android\Sdk'
    } else {
        throw 'Android SDK path is not set. Pass -AndroidSdkRoot or set ANDROID_SDK_ROOT.'
    }
}

$AndroidSdkRoot = [System.IO.Path]::GetFullPath($AndroidSdkRoot)
if (-not (Test-Path -LiteralPath $AndroidSdkRoot -PathType Container)) {
    throw "Android SDK directory does not exist: $AndroidSdkRoot"
}

$sdkManagerCandidates = @(
    (Join-Path $AndroidSdkRoot 'cmdline-tools\latest\bin\sdkmanager.bat'),
    (Join-Path $AndroidSdkRoot 'cmdline-tools\bin\sdkmanager.bat'),
    (Join-Path $AndroidSdkRoot 'tools\bin\sdkmanager.bat')
)
$sdkManager = $sdkManagerCandidates |
    Where-Object { Test-Path -LiteralPath $_ -PathType Leaf } |
    Select-Object -First 1
if ([string]::IsNullOrWhiteSpace($sdkManager)) {
    throw "sdkmanager.bat was not found under $AndroidSdkRoot. Install Android SDK Command-line Tools first."
}

if ([string]::IsNullOrWhiteSpace($JavaHome)) {
    $javaHomeCandidates = @($env:JAVA_HOME)
    if (-not [string]::IsNullOrWhiteSpace($env:ProgramFiles)) {
        $javaHomeCandidates += Join-Path $env:ProgramFiles 'Android\Android Studio\jbr'
    }
    $JavaHome = $javaHomeCandidates |
        Where-Object { -not [string]::IsNullOrWhiteSpace($_) -and (Test-Path -LiteralPath (Join-Path $_ 'bin\java.exe') -PathType Leaf) } |
        Select-Object -First 1
}

if (-not [string]::IsNullOrWhiteSpace($JavaHome)) {
    $javaExecutable = Join-Path $JavaHome 'bin\java.exe'
    if (-not (Test-Path -LiteralPath $javaExecutable -PathType Leaf)) {
        throw "JDK executable was not found under -JavaHome: $JavaHome"
    }
    $env:JAVA_HOME = $JavaHome
    $env:Path = "$(Join-Path $JavaHome 'bin');$env:Path"
} else {
    $javaCommand = Get-Command java.exe -ErrorAction SilentlyContinue
    if ($null -eq $javaCommand) {
        throw 'JDK 17 was not found. Install JDK 17 or pass -JavaHome to a JDK 17 directory.'
    }
    $javaExecutable = $javaCommand.Source
}

$javaVersion = (& $javaExecutable -version 2>&1 | Out-String).Trim()
if ($javaVersion -notmatch 'version\s+"17\.') {
    throw "JDK 17 is required. Detected: $javaVersion"
}

$env:ANDROID_SDK_ROOT = $AndroidSdkRoot
$env:ANDROID_HOME = $AndroidSdkRoot

$packages = @(
    'platform-tools',
    'platforms;android-32',
    'ndk;25.2.9519653',
    'cmake;3.22.1'
)

Write-Host "Using Android SDK: $AndroidSdkRoot"
Write-Host "Using sdkmanager: $sdkManager"
if (-not $SkipLicenses) {
    Write-Host 'Accepting available Android SDK licenses...'
    $licenseAnswers = 1..100 | ForEach-Object { 'y' }
    $licenseAnswers | & $sdkManager "--sdk_root=$AndroidSdkRoot" '--licenses' | Out-Host
    if ($LASTEXITCODE -ne 0) {
        throw "sdkmanager license step failed with exit code $LASTEXITCODE"
    }
}

Write-Host 'Installing required Android packages...'
& $sdkManager "--sdk_root=$AndroidSdkRoot" '--install' @packages
if ($LASTEXITCODE -ne 0) {
    throw "sdkmanager failed with exit code $LASTEXITCODE"
}

$sdkProperty = $AndroidSdkRoot.Replace('\', '/')
$localPropertiesPath = Join-Path $repoRoot 'local.properties'
$utf8NoBom = New-Object System.Text.UTF8Encoding($false)
[System.IO.File]::WriteAllText($localPropertiesPath, "sdk.dir=$sdkProperty`r`n", $utf8NoBom)

Write-Host "Wrote $localPropertiesPath"
Write-Host 'Local Android debug environment is ready.'
