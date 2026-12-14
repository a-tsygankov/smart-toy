# Downloads the toy-sim's neural voices on Windows, for sherpa-onnx:
#   Supertonic 3 (int8, 31 languages incl. Russian and English, 10 voices)  ~130 MB
#   Piper Russian voices: Irina, Denis, Dmitri, Ruslan                       ~65 MB each
#   eSpeak NG (from Piper's Windows release) to turn text into Piper's phonemes
# and the sherpa-onnx runtime too, if get-stt has not fetched it yet.
# Usage, from the repository root:
#   powershell -ExecutionPolicy Bypass -File toy\tools\get-tts.ps1 [-Dir .toy-sim\tts] [-Voices irina,denis,dmitri,ruslan] [-NoSupertonic]
# toy-sim then lists them (--list-voices) and V / F4 in the window switch voices.
# Licences differ per voice: see toy/README.md ("The toy's voice").
param(
    [string]$Dir = ".toy-sim\tts",
    [string]$SttDir = ".toy-sim\stt",
    [string[]]$Voices = @("irina", "denis", "dmitri", "ruslan"),
    [switch]$NoSupertonic
)
$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue"   # Invoke-WebRequest is much faster without the progress bar

$Version = "v2.0.4"   # must match toy/backends/sim/third_party/sherpa-onnx/c-api.h (same as get-stt)
$Base = "https://github.com/k2-fsa/sherpa-onnx/releases/download"
$Supertonic = "sherpa-onnx-supertonic-3-tts-int8-2026-05-11"
$PiperRelease = "https://github.com/rhasspy/piper/releases/download/2023.11.14-2/piper_windows_amd64.zip"

New-Item -ItemType Directory -Force -Path $Dir, $SttDir | Out-Null
$Dir = (Resolve-Path $Dir).Path
$SttDir = (Resolve-Path $SttDir).Path
$Tmp = Join-Path $Dir "download"
New-Item -ItemType Directory -Force -Path $Tmp | Out-Null

function Get-Archive([string]$Url, [string]$Name) {
    $file = Join-Path $Tmp $Name
    Invoke-WebRequest -Uri $Url -OutFile $file
    return $file
}

# sherpa-onnx runtime: shared with speech recognition.
if (-not (Test-Path (Join-Path $SttDir "lib\sherpa-onnx-c-api.dll"))) {
    $lib = "sherpa-onnx-$Version-win-x64-shared-MD-Release"
    Write-Host "Downloading sherpa-onnx $Version runtime..."
    $a = Get-Archive "$Base/$Version/$lib.tar.bz2" "$lib.tar.bz2"
    tar -xjf $a -C $Tmp
    New-Item -ItemType Directory -Force -Path (Join-Path $SttDir "lib") | Out-Null
    Copy-Item (Join-Path $Tmp "$lib\lib\*.dll") (Join-Path $SttDir "lib") -Force
}

if (-not $NoSupertonic -and -not (Test-Path (Join-Path $Dir "supertonic-3\voice.bin"))) {
    Write-Host "Downloading Supertonic 3 (about 130 MB)..."
    $a = Get-Archive "$Base/tts-models/$Supertonic.tar.bz2" "$Supertonic.tar.bz2"
    tar -xjf $a -C $Tmp
    $dest = Join-Path $Dir "supertonic-3"
    if (Test-Path $dest) { Remove-Item -Recurse -Force $dest }
    Move-Item (Join-Path $Tmp $Supertonic) $dest
}

foreach ($v in $Voices) {
    $name = "vits-piper-ru_RU-$v-medium"
    $dest = Join-Path $Dir "piper-ru_RU-$v-medium"
    if (Test-Path (Join-Path $dest "tokens.txt")) { continue }
    Write-Host "Downloading Piper voice $v (about 65 MB)..."
    $a = Get-Archive "$Base/tts-models/$name.tar.bz2" "$name.tar.bz2"
    tar -xjf $a -C $Tmp
    $src = Join-Path $Tmp $name
    # sherpa-onnx 2.x ignores the bundled espeak-ng-data; one shared copy is kept below.
    if (Test-Path (Join-Path $src "espeak-ng-data")) { Remove-Item -Recurse -Force (Join-Path $src "espeak-ng-data") }
    if (Test-Path $dest) { Remove-Item -Recurse -Force $dest }
    Move-Item $src $dest
}

if ($Voices.Count -gt 0 -and -not (Test-Path (Join-Path $Dir "espeak-ng\espeak-ng.dll"))) {
    Write-Host "Downloading eSpeak NG from Piper's Windows release (about 22 MB)..."
    $a = Get-Archive $PiperRelease "piper_windows_amd64.zip"
    Expand-Archive -Path $a -DestinationPath (Join-Path $Tmp "piper") -Force
    $dest = Join-Path $Dir "espeak-ng"
    if (Test-Path $dest) { Remove-Item -Recurse -Force $dest }
    New-Item -ItemType Directory -Force -Path $dest | Out-Null
    Copy-Item (Join-Path $Tmp "piper\piper\espeak-ng.dll") $dest
    Copy-Item -Recurse (Join-Path $Tmp "piper\piper\espeak-ng-data") $dest
}

Remove-Item -Recurse -Force $Tmp
Write-Host "Voices are ready in $Dir. Try: build\toy\Release\toy-sim.exe --list-voices"
