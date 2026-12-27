# Starts the local model server (llama.cpp's llama-server, from get-llm.ps1)
# in the background, unless something already listens on its port. Prints the
# process id when it started one, so the caller can stop it later.
# Usage: powershell -ExecutionPolicy Bypass -File toy\tools\start-llm.ps1 [-Port 8080] [-Wait]
#   -Wait  wait until the model is loaded (up to two minutes)
param([int]$Port = 8080, [switch]$Wait)
$ErrorActionPreference = "Stop"
$Root = Resolve-Path (Join-Path $PSScriptRoot "..\..")
$Dir = Join-Path $Root ".toy-sim\llm"
$server = Join-Path $Dir "bin\llama-server.exe"
# The toy's usual model where there are several (smart-toy models use picks another).
$model = Get-ChildItem -Path (Join-Path $Dir "models") -Filter "*.gguf" -ErrorAction SilentlyContinue |
    Sort-Object { $_.Name -ne "gemma-3-4b-it-Q4_K_M.gguf" }, Name | Select-Object -First 1
if (-not (Test-Path $server) -or -not $model) {
    Write-Host "No local model (run toy\tools\get-llm.ps1 for one); toy-sim will use the online providers."
    exit 0
}
$busy = Get-NetTCPConnection -LocalPort $Port -State Listen -ErrorAction SilentlyContinue
if ($busy) {
    Write-Host "Something already listens on port $Port (a model server?); using it."
    exit 0
}
$threads = [Math]::Max(2, [Environment]::ProcessorCount / 2)   # physical cores, roughly
$logFile = Join-Path $Dir "llama-server.log"
# --alias: the name toy-sim prefers; -c: room for the toy's instructions and
# the conversation; --jinja: the model's own chat template.
$srvArgs = @("-m", $model.FullName, "--alias", "smart-toy", "-c", "8192", "--host", "127.0.0.1", "--port", "$Port",
          "-t", "$threads", "--jinja", "-ngl", "99")
# With a GPU build and two graphics devices (a laptop's integrated Intel one and
# an NVIDIA or AMD card), llama.cpp splits the model across both and runs at
# the integrated one's speed: measured 9 s for the toy's first turn instead of
# 3 s on an RTX 2000. Use the discrete card alone when there is one.
$devices = @(& $server --list-devices 2>&1 | ForEach-Object { "$_" } |
    Where-Object { $_ -match "^\s+(\S+):\s+(.+?)\s+\(\d+ MiB" } | ForEach-Object { [pscustomobject]@{ Id = $Matches[1]; Name = $Matches[2] } })
if ($devices.Count -gt 1) {
    $discrete = $devices | Where-Object { $_.Name -match "NVIDIA|GeForce|RTX|Quadro|Radeon RX|Radeon Pro|Arc\(TM\) [AB]" } | Select-Object -First 1
    if ($discrete) {
        $srvArgs += @("--device", $discrete.Id)
        Write-Host "Using $($discrete.Name) ($($discrete.Id)) for the model."
    }
}
$p = Start-Process -FilePath $server -ArgumentList $srvArgs -WindowStyle Hidden -PassThru `
    -RedirectStandardError $logFile -RedirectStandardOutput (Join-Path $Dir "llama-server.out.log")
Write-Host "Started llama-server (pid $($p.Id)) with $($model.Name) on 127.0.0.1:$Port; log in $logFile"
if ($Wait) {
    for ($i = 0; $i -lt 120; $i++) {
        try {
            $h = Invoke-RestMethod -Uri "http://127.0.0.1:$Port/health" -TimeoutSec 2
            if ($h.status -eq "ok") { Write-Host "Model loaded."; break }
        } catch { }
        if ($p.HasExited) { throw "llama-server stopped; see $logFile" }
        Start-Sleep -Seconds 1
    }
}
$p.Id
