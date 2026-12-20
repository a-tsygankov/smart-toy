# Starts the toy simulator with everything on: the saved child profile and
# memories (.toy-sim), microphone recognition, the local model if get-llm.ps1
# downloaded one, the online LLMs (keys from the
# environment or setup-secrets.local.ps1, read as text, never printed) and the
# saved voice. Run from anywhere:
#   powershell -ExecutionPolicy Bypass -File toy\tools\run-sim.ps1 [-Voice piper-denis] [-Pitch 5] [-Lang en] [-Forget] [-NoLocalLlm] [more toy-sim options]
# Uses the newest toy-sim.exe under build\ (build\toy\Release, build\toy-voices\Release, ...).
[CmdletBinding(PositionalBinding = $false)]
param(
    [string]$Voice = "",   # a voice id from --list-voices; empty = the saved choice
    [string]$Lang = "",    # ru or en; empty = the saved profile's language
    [switch]$Forget,       # forget the child and start the introduction again
    [switch]$NoLocalLlm,   # do not start the local model server (get-llm.ps1)
    [string]$Pitch = "",   # semitones for every voice, -4..12 (default 3, saved); [ and ] in the window
    [Parameter(ValueFromRemainingArguments = $true)][string[]]$Rest
)
$ErrorActionPreference = "Stop"
$Root = Resolve-Path (Join-Path $PSScriptRoot "..\..")
Set-Location $Root   # toy-sim finds .toy-sim\ (memory, voices, recognition) and the secrets file here

$exe = Get-ChildItem -Path (Join-Path $Root "build") -Recurse -Filter "toy-sim.exe" -ErrorAction SilentlyContinue |
    Where-Object { $_.FullName -match "\\Release\\" } | Sort-Object LastWriteTime -Descending | Select-Object -First 1
if (-not $exe) { throw "toy-sim.exe not found under build\. Build it first (see toy\README.md)." }

$simArgs = @("--preset", "gc9a01", "--scale", "2", "--llm", "auto")
if ($Voice) { $simArgs += @("--voice", $Voice) }
if ($Lang) { $simArgs += @("--lang", $Lang) }
if ($Forget) { $simArgs += "--forget" }
if ($Pitch) { $simArgs += @("--pitch", $Pitch) }
if ($Rest) { $simArgs += $Rest }

# The local model (toy\tools\get-llm.ps1), if downloaded: started now and
# stopped when the simulator closes. toy-sim asks it first, then the online
# providers; it loads the model in the background meanwhile.
$llmPid = $null
if (-not $NoLocalLlm) { $llmPid = & (Join-Path $PSScriptRoot "start-llm.ps1") | Select-Object -Last 1 }

Write-Host "Starting $($exe.FullName) $($simArgs -join ' ')"
try {
    & $exe.FullName @simArgs
} finally {
    if ($llmPid) { Stop-Process -Id $llmPid -ErrorAction SilentlyContinue }
}
