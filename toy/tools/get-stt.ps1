# Downloads speech recognition for toy-sim on Windows: the sherpa-onnx runtime
# and NVIDIA Parakeet TDT 0.6B v3 (int8, Russian + English, about 490 MB).
# Usage, from the repository root:
#   powershell -ExecutionPolicy Bypass -File toy\tools\get-stt.ps1 [-Dir .toy-sim\stt]
# toy-sim then finds it in .toy-sim\stt (or pass --stt-dir).
param([string]$Dir = ".toy-sim\stt")
$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue"   # Invoke-WebRequest is much faster without the progress bar

$Version = "v2.0.4"   # must match toy/backends/sim/third_party/sherpa-onnx/c-api.h
$LibName = "sherpa-onnx-$Version-win-x64-shared-MD-Release"
$ModelName = "sherpa-onnx-nemo-parakeet-tdt-0.6b-v3-int8"
$Base = "https://github.com/k2-fsa/sherpa-onnx/releases/download"

New-Item -ItemType Directory -Force -Path $Dir | Out-Null
$Dir = (Resolve-Path $Dir).Path
$Tmp = Join-Path $Dir "download"
New-Item -ItemType Directory -Force -Path $Tmp | Out-Null

if (-not (Test-Path (Join-Path $Dir "lib\sherpa-onnx-c-api.dll"))) {
    Write-Host "Downloading sherpa-onnx $Version runtime..."
    $archive = Join-Path $Tmp "$LibName.tar.bz2"
    Invoke-WebRequest -Uri "$Base/$Version/$LibName.tar.bz2" -OutFile $archive
    tar -xjf $archive -C $Tmp
    New-Item -ItemType Directory -Force -Path (Join-Path $Dir "lib") | Out-Null
    Copy-Item (Join-Path $Tmp "$LibName\lib\*.dll") (Join-Path $Dir "lib") -Force
}

if (-not (Test-Path (Join-Path $Dir "model\tokens.txt"))) {
    Write-Host "Downloading the Parakeet v3 model (about 490 MB)..."
    $archive = Join-Path $Tmp "$ModelName.tar.bz2"
    Invoke-WebRequest -Uri "$Base/asr-models/$ModelName.tar.bz2" -OutFile $archive
    tar -xjf $archive -C $Tmp
    $model = Join-Path $Dir "model"
    if (Test-Path $model) { Remove-Item -Recurse -Force $model }
    Move-Item (Join-Path $Tmp $ModelName) $model
}

Remove-Item -Recurse -Force $Tmp
Write-Host "Speech recognition is ready in $Dir"
