# One command for everything toy-sim speaks and listens with on Windows.
# None of it is in git (it all lives in .toy-sim\, which is ignored): a fresh
# clone runs this once.
#   speech recognition: sherpa-onnx runtime + Parakeet TDT 0.6B v3   (get-stt.ps1, ~520 MB)
#   neural voices:      Supertonic 3, Piper Irina/Denis/Dmitri/Ruslan,
#                       eSpeak NG for Piper's phonemes                (get-tts.ps1, ~420 MB)
#   local LLM:          Gemma 3 4B for llama.cpp or Ollama          (get-llm.ps1, ~2.5 GB)
#   singing voice:      CHiAKi DiffSinger voicebank (RU + EN)       (get-sing.ps1, ~450 MB; needs get-stt for ONNX Runtime)
#   Windows voices:     checked only; Russian ones are added in Windows Settings
# Both download scripts skip what is already there, so running this again is cheap.
# Usage, from anywhere:
#   powershell -ExecutionPolicy Bypass -File toy\tools\get-models.ps1 [-Check] [-NoStt] [-NoTts] [-NoLlm] [-NoSing] [-Gpu cpu|vulkan|cuda]
#   -Check  only report what is present and what is missing; download nothing
#   -Gpu    which llama.cpp build get-llm.ps1 fetches (default cpu; vulkan for most graphics cards)
param(
    [switch]$Check,
    [switch]$NoStt,
    [switch]$NoTts,
    [switch]$NoLlm,
    [switch]$NoSing,
    [ValidateSet("cpu", "vulkan", "cuda")][string]$Gpu = "cpu"
)
$ErrorActionPreference = "Stop"
$Root = Resolve-Path (Join-Path $PSScriptRoot "..\..")
Set-Location $Root   # the download scripts and toy-sim both use .toy-sim\ under the repository root

if (-not $Check) {
    if (-not $NoStt) { & (Join-Path $PSScriptRoot "get-stt.ps1") }
    if (-not $NoTts) { & (Join-Path $PSScriptRoot "get-tts.ps1") }
    if (-not $NoLlm) { & (Join-Path $PSScriptRoot "get-llm.ps1") -Gpu $Gpu }
    if (-not $NoSing) { & (Join-Path $PSScriptRoot "get-sing.ps1") }
}

$missing = 0
function Report([string]$What, [string]$Path, [string]$Fix) {
    if (Test-Path (Join-Path $Root $Path)) {
        Write-Host ("  ok       {0}" -f $What)
    } else {
        Write-Host ("  MISSING  {0}  ({1})" -f $What, $Fix)
        $script:missing++
    }
}

Write-Host ""
Write-Host "Models in $Root\.toy-sim:"
Report "sherpa-onnx runtime"           ".toy-sim\stt\lib\sherpa-onnx-c-api.dll"              "get-stt.ps1"
Report "Parakeet v3 (recognition)"     ".toy-sim\stt\model\tokens.txt"                       "get-stt.ps1"
Report "CHiAKi singing voice (DiffSinger)" ".toy-sim\sing\Chiaki\dsconfig.yaml"     "get-sing.ps1"
Report "Supertonic 3 (10 voices)"      ".toy-sim\tts\supertonic-3\voice.bin"                 "get-tts.ps1"
foreach ($v in "irina", "denis", "dmitri", "ruslan") {
    Report "Piper $v"                  ".toy-sim\tts\piper-ru_RU-$v-medium\tokens.txt"       "get-tts.ps1"
}
Report "eSpeak NG (Piper phonemes)"    ".toy-sim\tts\espeak-ng\espeak-ng.dll"                "get-tts.ps1"
# The local LLM is optional (online providers work without it): Ollama's copy or llama.cpp's.
if ((Get-Command ollama -ErrorAction SilentlyContinue) -and ((& ollama list) -match "^smart-toy(:latest)?\s")) {
    Write-Host "  ok       local LLM (Ollama smart-toy)"
} elseif ((Test-Path (Join-Path $Root ".toy-sim\llm\bin\llama-server.exe")) -and
          (Test-Path (Join-Path $Root ".toy-sim\llm\models\gemma-3-4b-it-Q4_K_M.gguf"))) {
    Write-Host "  ok       local LLM (llama.cpp + Gemma 3 4B)"
} else {
    Write-Host "  missing  local LLM (optional; get-llm.ps1)"
}

# Windows voices: toy-sim uses both the classic SAPI voices and the OneCore ones.
$ru = @()
foreach ($key in "HKLM:\SOFTWARE\Microsoft\Speech\Voices\Tokens", "HKLM:\SOFTWARE\Microsoft\Speech_OneCore\Voices\Tokens") {
    if (-not (Test-Path $key)) { continue }
    foreach ($t in Get-ChildItem $key) {
        $attr = Join-Path $t.PSPath "Attributes"
        if (-not (Test-Path $attr)) { continue }
        $a = Get-ItemProperty $attr
        if ($a.Language -match "(^|;)419($|;)") { $ru += $a.Name }   # 419 = ru-RU
    }
}
$ru = $ru | Sort-Object -Unique
if ($ru) {
    Write-Host ("  ok       Windows Russian voices: {0}" -f ($ru -join ", "))
} else {
    Write-Host "  MISSING  Windows Russian voice (optional fallback). Add it in Settings > Time & language >"
    Write-Host "           Language & region > Add a language > Russian, with 'Text-to-speech' ticked; or, as admin:"
    Write-Host "           Add-WindowsCapability -Online -Name Language.TextToSpeech~~~ru-RU~0.0.1.0"
}

Write-Host ""
if ($missing -gt 0) {
    Write-Host "$missing item(s) missing. Run without -Check to download them."
    if ($Check) { exit 1 }
} else {
    Write-Host "Everything is in place. Try: toy\tools\run-sim.ps1, or toy-sim.exe --list-voices"
}
