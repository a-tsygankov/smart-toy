# Downloads a small local language model for toy-sim on Windows, so the toy
# understands the child and plays games without the internet and without keys.
# toy-sim asks it first and falls back to the online providers (Groq, Gemini,
# ...) when it is not running or too slow.
#
# Two ways, both serve the same OpenAI-compatible API on this computer:
#   llamacpp  (default when Ollama is not installed) llama.cpp's llama-server,
#             portable, in .toy-sim\llm (nothing installed, no admin rights):
#             the llama.cpp Windows build from GitHub (~30 MB) and the model
#             file from Hugging Face. run-sim.ps1 starts llama-server on :8080.
#   ollama    (default when `ollama` is on PATH) pulls the model into Ollama
#             and names the toy's copy "smart-toy" with an 8k context.
#             Install Ollama with: winget install Ollama.Ollama
#
# Model: Google Gemma 3 4B instruct, 4-bit (about 2.5 GB on disk, 4 GB of
# memory). It speaks Russian best among models that run on a laptop CPU
# (about 10-15 words a second; much faster with a GPU and -Gpu vulkan).
# Gemma terms of use: https://ai.google.dev/gemma/terms
#
# Usage, from anywhere:
#   powershell -ExecutionPolicy Bypass -File toy\tools\get-llm.ps1 [-Engine auto|llamacpp|ollama]
#       [-Gpu cpu|vulkan|cuda] [-Check]
#   -Gpu     which llama.cpp build: cpu (default, works everywhere), vulkan (most
#            GPUs, including integrated ones), cuda (NVIDIA)
#   -Tag     a llama.cpp release tag such as b7000 (default: the latest release)
#   -NoModel the llama.cpp server only (smart-toy models install downloads the model)
#   -Check   only say what is present; download nothing (exit 1 if missing)
param(
    [ValidateSet("auto", "llamacpp", "ollama")][string]$Engine = "auto",
    [ValidateSet("cpu", "vulkan", "cuda")][string]$Gpu = "cpu",
    [string]$Tag = "",
    [switch]$NoModel,
    [switch]$Check
)
$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue"   # Invoke-WebRequest is much faster without the progress bar
$Root = Resolve-Path (Join-Path $PSScriptRoot "..\..")
Set-Location $Root

$Dir = Join-Path $Root ".toy-sim\llm"
$ModelFile = "gemma-3-4b-it-Q4_K_M.gguf"
$ModelUrl = "https://huggingface.co/ggml-org/gemma-3-4b-it-GGUF/resolve/main/$ModelFile"
$OllamaBase = "gemma3:4b"
$Alias = "smart-toy"   # must match kLocalModelAlias in toy/brain/include/toy/brain/llm.hpp

$ollama = Get-Command ollama -ErrorAction SilentlyContinue
if ($Engine -eq "auto") { $Engine = if ($ollama) { "ollama" } else { "llamacpp" } }

if ($Engine -eq "ollama") {
    if (-not $ollama) { throw "Ollama is not installed. Install it (winget install Ollama.Ollama) or use -Engine llamacpp." }
    $have = (& ollama list) -match "^$Alias(:latest)?\s"
    if ($Check) {
        if ($have) { Write-Host "  ok       Ollama model $Alias"; exit 0 }
        Write-Host "  MISSING  Ollama model $Alias (get-llm.ps1)"; exit 1
    }
    if (-not $have) {
        Write-Host "Pulling $OllamaBase into Ollama (about 3.3 GB)..."
        & ollama pull $OllamaBase
        if ($LASTEXITCODE -ne 0) { throw "ollama pull failed" }
        $mf = Join-Path $env:TEMP "smart-toy.Modelfile"
        # The toy's instructions are about 2,000 tokens; Ollama's default context may be smaller.
        Set-Content -Path $mf -Encoding ascii -Value "FROM $OllamaBase`nPARAMETER num_ctx 8192`nPARAMETER temperature 0.4"
        & ollama create $Alias -f $mf
        if ($LASTEXITCODE -ne 0) { throw "ollama create failed" }
        Remove-Item $mf
    }
    Write-Host "Ollama has $Alias. Keep Ollama running (it starts with Windows by default); toy-sim finds it on :11434."
    exit 0
}

# llama.cpp, portable.
$server = Join-Path $Dir "bin\llama-server.exe"
$model = Join-Path $Dir "models\$ModelFile"
if ($Check) {
    $ok = 0
    if (Test-Path $server) { Write-Host "  ok       llama.cpp server" } else { Write-Host "  MISSING  llama.cpp server (get-llm.ps1)"; $ok = 1 }
    if (Test-Path $model) { Write-Host "  ok       Gemma 3 4B (local LLM)" } else { Write-Host "  MISSING  Gemma 3 4B (get-llm.ps1)"; $ok = 1 }
    exit $ok
}
New-Item -ItemType Directory -Force -Path (Join-Path $Dir "bin"), (Join-Path $Dir "models") | Out-Null

if (-not (Test-Path $server)) {
    $hdr = @{ "User-Agent" = "smart-toy-get-llm" }
    # GitHub answers 403 after 60 anonymous questions an hour from one address,
    # which shared machines (CI) reach; a token, if there is one, lifts that.
    $token = if ($env:GH_TOKEN) { $env:GH_TOKEN } else { $env:GITHUB_TOKEN }
    if ($token) { $hdr["Authorization"] = "Bearer $token" }
    # Asset names look like llama-b7000-bin-win-cpu-x64.zip, -vulkan-x64, -cuda-12.4-x64.
    $pattern = "^llama-.*-bin-win-$Gpu(-[0-9.]+)?-x64\.zip$"
    if ($Tag) {
        $releases = @(Invoke-RestMethod -Uri "https://api.github.com/repos/ggml-org/llama.cpp/releases/tags/$Tag" -Headers $hdr)
    } else {
        # Not releases/latest: llama.cpp marks its b#### builds as pre-releases,
        # so "latest" is a release with no builds at all (v1.2.0 in December
        # 2026). Take the newest release that has the build.
        # Windows PowerShell 5.1 returns a JSON array as one object; ForEach-Object unrolls it.
        $releases = @(Invoke-RestMethod -Uri "https://api.github.com/repos/ggml-org/llama.cpp/releases?per_page=20" -Headers $hdr |
            ForEach-Object { $_ })
    }
    $release = $null; $asset = $null
    foreach ($r in $releases) {
        # The b#### builds are all marked pre-release, so only drafts are skipped.
        if ($r.draft) { continue }
        $asset = $r.assets | Where-Object { $_.name -match $pattern } | Select-Object -First 1
        if ($asset) { $release = $r; break }
    }
    if (-not $asset) { throw "No Windows $Gpu x64 build in llama.cpp release(s) $(($releases.tag_name) -join ', '). Try another -Gpu or -Tag." }
    Write-Host "Downloading llama.cpp $($release.tag_name) ($($asset.name))..."
    $zip = Join-Path $Dir $asset.name
    Invoke-WebRequest -Uri $asset.browser_download_url -OutFile $zip
    Expand-Archive -Path $zip -DestinationPath (Join-Path $Dir "bin") -Force
    Remove-Item $zip
    if ($Gpu -eq "cuda") {
        # The CUDA build needs the matching CUDA runtime DLLs, published next to it.
        $cudaVer = if ($asset.name -match "-cuda-([0-9.]+)-x64\.zip$") { $Matches[1] } else { "" }
        $rt = $release.assets | Where-Object { $_.name -eq "cudart-llama-bin-win-cuda-$cudaVer-x64.zip" } | Select-Object -First 1
        if ($rt) {
            $zip = Join-Path $Dir $rt.name
            Invoke-WebRequest -Uri $rt.browser_download_url -OutFile $zip
            Expand-Archive -Path $zip -DestinationPath (Join-Path $Dir "bin") -Force
            Remove-Item $zip
        }
    }
    # Some releases keep the programs in a subfolder.
    if (-not (Test-Path $server)) {
        $found = Get-ChildItem -Path (Join-Path $Dir "bin") -Recurse -Filter "llama-server.exe" | Select-Object -First 1
        if (-not $found) { throw "llama-server.exe is not in $($asset.name)" }
        Get-ChildItem -Path $found.DirectoryName | Move-Item -Destination (Join-Path $Dir "bin") -Force
    }
    Set-Content -Path (Join-Path $Dir "bin\VERSION.txt") -Value "$($release.tag_name) $Gpu"
}

if (-not $NoModel -and -not (Test-Path $model)) {
    Write-Host "Downloading Gemma 3 4B ($ModelFile, about 2.5 GB)..."
    $part = "$model.part"
    Invoke-WebRequest -Uri $ModelUrl -OutFile $part
    Move-Item $part $model -Force
}

if ($NoModel) { Write-Host "llama.cpp is ready in $Dir."; exit 0 }
Write-Host "The local model is ready in $Dir."
Write-Host "run-sim.ps1 starts it; by hand: toy\tools\start-llm.ps1"
