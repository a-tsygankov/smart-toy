# Downloads speech recognition for toy-sim on Windows: the sherpa-onnx runtime
# and NVIDIA Parakeet TDT 0.6B v3 (int8, Russian + English, about 490 MB).
# Usage, from the repository root:
#   powershell -ExecutionPolicy Bypass -File toy\tools\get-stt.ps1 [-Dir .toy-sim\stt] [-TinyAsr]
#   -TinyAsr  only the small TinyASR instead (Russian, English, Ukrainian; about 35 MB),
#             into <Dir>\tinyasr. It is compiled here: needs git and Rust (https://rustup.rs).
# toy-sim then finds it in .toy-sim\stt (or pass --stt-dir).
param([string]$Dir = ".toy-sim\stt", [switch]$TinyAsr)
$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue"   # Invoke-WebRequest is much faster without the progress bar

$Version = "v2.0.4"   # must match toy/backends/sim/third_party/sherpa-onnx/c-api.h
$LibName = "sherpa-onnx-$Version-win-x64-shared-MD-Release"
$ModelName = "sherpa-onnx-nemo-parakeet-tdt-0.6b-v3-int8"
$Base = "https://github.com/k2-fsa/sherpa-onnx/releases/download"

New-Item -ItemType Directory -Force -Path $Dir | Out-Null
$Dir = (Resolve-Path $Dir).Path

if ($TinyAsr) {
    # Must match toy/backends/sim/third_party/tinyasr/tinyasr.h and web/listen-files.mjs.
    $Commit = "c2e03f26442ab2e4b9e14c3919a85eede2f86d84"
    $To = Join-Path $Dir "tinyasr"
    $stamp = Join-Path $To "COMMIT"
    if ((Test-Path (Join-Path $To "tinyasr.dll")) -and (Test-Path $stamp) -and ((Get-Content $stamp -Raw).Trim() -eq $Commit)) {
        Write-Host "TinyASR is ready in $To"
        exit 0
    }
    foreach ($tool in "git", "cargo") {
        if (-not (Get-Command $tool -ErrorAction SilentlyContinue)) { throw "TinyASR is compiled here and needs $tool (Rust: https://rustup.rs)" }
    }
    function Run([string]$Program, [string[]]$Arguments) {
        & $Program @Arguments
        if ($LASTEXITCODE -ne 0) { throw "$Program failed ($LASTEXITCODE)" }
    }
    function Expand-Gzip([string]$From, [string]$Into) {
        $in = [IO.File]::OpenRead($From)
        $gz = New-Object IO.Compression.GzipStream($in, [IO.Compression.CompressionMode]::Decompress)
        $out = [IO.File]::Create($Into)
        try { $gz.CopyTo($out) } finally { $out.Dispose(); $gz.Dispose(); $in.Dispose() }
    }
    $New = "$To.new"
    $Src = Join-Path ([IO.Path]::GetTempPath()) ("tinyasr-" + [guid]::NewGuid())
    New-Item -ItemType Directory -Path $Src | Out-Null
    try {
        Write-Host "Downloading TinyASR (about 35 MB)..."
        Run git @("-C", $Src, "init", "-q")
        Run git @("-C", $Src, "remote", "add", "origin", "https://github.com/dkaraush/tinyasr.git")
        # The repository holds the models of 75 languages: take only what is needed.
        Run git @("-C", $Src, "sparse-checkout", "set", "--no-cone", "/Cargo.toml", "/LICENSE", "/README.md", "/src/", "/include/",
            "/models/en-ru-uk.tzf.gz", "/models/silero_vad.onnx.gz")
        Run git @("-C", $Src, "fetch", "-q", "--depth", "1", "--filter=blob:none", "origin", $Commit)
        Run git @("-C", $Src, "checkout", "-q", "FETCH_HEAD")
        Write-Host "Compiling TinyASR..."
        Push-Location $Src
        try { Run cargo @("rustc", "--quiet", "--release", "--features", "c-api", "--lib", "--crate-type", "cdylib", "--target-dir", (Join-Path $Src "target")) } finally { Pop-Location }
        # Complete before it takes the place of the one that works.
        if (Test-Path $New) { Remove-Item -Recurse -Force $New }
        New-Item -ItemType Directory -Path $New | Out-Null
        Expand-Gzip (Join-Path $Src "models\en-ru-uk.tzf.gz") (Join-Path $New "en-ru-uk.tzf")
        Expand-Gzip (Join-Path $Src "models\silero_vad.onnx.gz") (Join-Path $New "silero_vad.onnx")
        Copy-Item (Join-Path $Src "LICENSE"), (Join-Path $Src "target\release\tinyasr.dll"),
            (Join-Path $PSScriptRoot "..\backends\sim\third_party\tinyasr\LICENSE.silero-vad") $New
        Set-Content -Path (Join-Path $New "COMMIT") -Value $Commit
        if (Test-Path $To) { Remove-Item -Recurse -Force $To }
        Move-Item $New $To
    } finally {
        Remove-Item -Recurse -Force $Src
        if (Test-Path $New) { Remove-Item -Recurse -Force $New }
    }
    Write-Host "TinyASR is ready in $To. Start toy-sim with --stt tinyasr"
    exit 0
}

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
