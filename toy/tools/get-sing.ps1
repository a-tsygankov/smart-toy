# Downloads the toy's singing voice for toy-sim on Windows: the CHiAKi DiffSinger
# voicebank (Russian, English and more; about 450 MB, 490 MB unpacked) from its
# official page, https://huggingface.co/chiakic/chiaki-diffsinger.
# It runs on the ONNX Runtime that comes with speech recognition (get-stt.ps1).
# Terms (terms.txt in the voicebank): free, may be used inside an app with
# credit "Vocal: CHiAKi (DiffSinger)"; not to be redistributed on its own, so it
# is downloaded here and never put in git.
# Usage, from the repository root:
#   powershell -ExecutionPolicy Bypass -File toy\tools\get-sing.ps1 [-Dir .toy-sim\sing]
param([string]$Dir = ".toy-sim\sing")
$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue"   # Invoke-WebRequest is much faster without the progress bar

$Version = "v1.8.1"
$Sha256 = "3fed3be7766f8f5c87be031fa808f74b7fdfa87a5db5fc3577839dcb84668ef8"
$Url = "https://huggingface.co/chiakic/chiaki-diffsinger/resolve/$Version/Chiaki.zip"

New-Item -ItemType Directory -Force -Path $Dir | Out-Null
$Dir = (Resolve-Path $Dir).Path
$character = Join-Path $Dir "Chiaki\character.yaml"
if ((Test-Path (Join-Path $Dir "Chiaki\dsconfig.yaml")) -and (Test-Path $character) -and
    (Select-String -Path $character -SimpleMatch $Version -Quiet)) {
    Write-Host "The singing voice (CHiAKi $Version) is already in $Dir"
    exit 0
}
$Tmp = Join-Path $Dir "download"
New-Item -ItemType Directory -Force -Path $Tmp | Out-Null
$zip = Join-Path $Tmp "Chiaki.zip"
Write-Host "Downloading the CHiAKi $Version voicebank (about 450 MB)..."
Invoke-WebRequest -Uri $Url -OutFile $zip
$sum = (Get-FileHash -Algorithm SHA256 $zip).Hash.ToLower()
if ($sum -ne $Sha256) {
    Remove-Item -Recurse -Force $Tmp
    throw "Checksum mismatch for Chiaki.zip ($sum); not installed."
}
foreach ($old in @("Chiaki", "cache")) {   # sung phrases of an older voice go too
    $p = Join-Path $Dir $old
    if (Test-Path $p) { Remove-Item -Recurse -Force $p }
}
Expand-Archive -Path $zip -DestinationPath $Dir
Remove-Item -Recurse -Force $Tmp
Write-Host "The singing voice is ready in $Dir\Chiaki"
