param(
    [switch]$Clean,
    [switch]$IncludeBlobs,
    [switch]$IncludeUmdCache,
    [string]$Image = "pspdev/pspdev:latest"
)

$ErrorActionPreference = "Stop"
$RepoRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path

# Verifica se o Docker Desktop esta rodando
$null = docker info --format '{{.ServerVersion}}' 2>$null
if ($LASTEXITCODE -ne 0) {
    Write-Error "Docker daemon nao esta em execucao. Abra o Docker Desktop e tente novamente."
    exit 1
}

$Target = if ($Clean) { "clean" } else { "" }
$PluginDir = "pspstates_v2_src/src/pspstates_v2_src"

if ($IncludeBlobs) {
    foreach ($blobDir in @("$PluginDir/save_processing_data_src", "$PluginDir/load_processing_data_src")) {
        Write-Host ">> Buildando blob $blobDir via Docker ($Image)..." -ForegroundColor Cyan
        if ($Target) {
            docker run --rm -v "${RepoRoot}:/workspace" -w "/workspace/$blobDir" $Image make $Target
        } else {
            docker run --rm -v "${RepoRoot}:/workspace" -w "/workspace/$blobDir" $Image make
        }
        if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    }
}

Write-Host ">> Compilando ShadowStates ($PluginDir) via Docker ($Image)..." -ForegroundColor Cyan
if ($Target) {
    docker run --rm -v "${RepoRoot}:/workspace" -w "/workspace/$PluginDir" $Image make $Target
} else {
    docker run --rm -v "${RepoRoot}:/workspace" -w "/workspace/$PluginDir" $Image make
}
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

if ($IncludeUmdCache) {
    $UmdDir = "pspstates_v2_src/src/umdcache_src"
    Write-Host ">> Compilando umdcache ($UmdDir) via Docker ($Image)..." -ForegroundColor Cyan
    if ($Target) {
        docker run --rm -v "${RepoRoot}:/workspace" -w "/workspace/$UmdDir" $Image make $Target
    } else {
        docker run --rm -v "${RepoRoot}:/workspace" -w "/workspace/$UmdDir" $Image make
    }
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}

$Prx = Join-Path $RepoRoot "pspstates_v2_src\src\pspstates_v2_src\pspstates.prx"
if (-not $Clean -and (Test-Path $Prx)) {
    Write-Host ">> Build concluido: $Prx" -ForegroundColor Green
}
