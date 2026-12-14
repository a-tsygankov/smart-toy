# Sets up the hosted simulator's deployment in one go: signs in to GitHub and
# Cloudflare, finds the Cloudflare account, gets a deploy token, makes a reviewer
# passcode and stores everything as GitHub Actions secrets of the repository,
# then starts the deploy and prints the simulator's link. Run from anywhere:
#   powershell -ExecutionPolicy Bypass -File web\setup-cloudflare.ps1 [-NoDeploy] [-NewToken] [-NewPasscode]
#
# Needs Node.js (for wrangler) and the GitHub CLI (winget install GitHub.cli).
# Values are read from and saved to setup-secrets.local.ps1 in the repository
# root (never committed), as text, so a second run asks nothing. Tokens and keys
# are never printed; the passcode is, because reviewers need it to sign in.
[CmdletBinding()]
param(
    [string]$Repo = "a-tsygankov/smart-toy",
    [switch]$NoDeploy,     # set the secrets only, do not start the deploy
    [switch]$NewToken,     # ignore a saved deploy token and make a new one
    [switch]$NewPasscode,  # make a new reviewer passcode (old sign-ins stay valid until their cookie expires)
    [string]$Secrets = ""  # secrets file; default setup-secrets.local.ps1 in the repository root
)
# "Continue": Windows PowerShell 5.1 turns a native tool's stderr into errors under "Stop";
# every step checks $LASTEXITCODE or its result and throws itself.
$ErrorActionPreference = "Continue"
$Root = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$Web = Join-Path $Root "web"
if (-not $Secrets) { $Secrets = Join-Path $Root "setup-secrets.local.ps1" }
$OutputEncoding = New-Object System.Text.UTF8Encoding $false   # values piped to gh go as UTF-8
$D1Id = "7428a3c0-846f-4d63-86b9-09b02e0b692c"                  # database_id in web\wrangler.jsonc
$CfApi = "https://api.cloudflare.com/client/v4"

function Step($text) { Write-Host ""; Write-Host "== $text" -ForegroundColor Cyan }
function Ok($text) { Write-Host "   $text" -ForegroundColor Green }
function Note($text) { Write-Host "   $text" }
function Ask-YesNo($question, $default = $true) {
    $hint = if ($default) { "[Y/n]" } else { "[y/N]" }
    $a = Read-Host "   $question $hint"
    if (-not $a) { return $default }
    return $a -match '^(y|yes|д|да)$'
}

# --- setup-secrets.local.ps1: NAME = 'value' lines, read as text, never run ---
$LinePattern = '^\s*(\$(?:env:)?)?([A-Z][A-Z0-9_]*)\s*=\s*([''"])(.*?)\3'
function Read-SecretsFile {
    $map = @{}
    if (Test-Path $Secrets) {
        foreach ($line in [IO.File]::ReadAllLines($Secrets)) {
            if ($line -match $LinePattern) {
                $v = $Matches[4]
                if ($v -and -not ($v.StartsWith("<") -and $v.EndsWith(">")) -and $v -ne "GENERATE") { $map[$Matches[2]] = $v }
            }
        }
    }
    return $map
}
function Save-Secret($name, $value) {
    $lines = New-Object System.Collections.Generic.List[string]
    $prefix = '$env:'
    $bom = $false
    if (Test-Path $Secrets) {
        $bytes = [IO.File]::ReadAllBytes($Secrets)
        $bom = $bytes.Length -ge 3 -and $bytes[0] -eq 0xEF -and $bytes[1] -eq 0xBB -and $bytes[2] -eq 0xBF
        $lines.AddRange([IO.File]::ReadAllLines($Secrets))
        foreach ($l in $lines) { if ($l -match $LinePattern) { $prefix = "$($Matches[1])"; break } }
    }
    if ($value -match "['`"]") { throw "$name must not contain quotes" }
    $quoted = "'" + $value + "'"
    $done = $false
    for ($i = 0; $i -lt $lines.Count; $i++) {
        if ($lines[$i] -match $LinePattern -and $Matches[2] -eq $name) {
            $lines[$i] = "$($Matches[1])$name = $quoted"; $done = $true; break
        }
    }
    if (-not $done) { $lines.Add("$prefix$name = $quoted") }
    [IO.File]::WriteAllLines($Secrets, $lines, (New-Object System.Text.UTF8Encoding $bom))
}

function Cf-Get($path, $token) {
    try {
        return Invoke-RestMethod -Uri "$CfApi$path" -Headers @{ Authorization = "Bearer $token" } -Method Get -ErrorAction Stop
    } catch {
        return $null
    }
}
function From-Json($raw) {
    $text = ($raw | Out-String)
    $a = $text.IndexOf("{"); $b = $text.LastIndexOf("}")
    if ($a -lt 0 -or $b -lt $a) { return $null }
    try { return $text.Substring($a, $b - $a + 1) | ConvertFrom-Json } catch { return $null }
}
function Plain($secure) {
    $p = [Runtime.InteropServices.Marshal]::SecureStringToBSTR($secure)
    try { return [Runtime.InteropServices.Marshal]::PtrToStringBSTR($p) } finally { [Runtime.InteropServices.Marshal]::ZeroFreeBSTR($p) }
}

# ------------------------------------------------------------------ 1. tools
Step "Checking tools"
foreach ($tool in @("node", "npm", "gh")) {
    if (-not (Get-Command $tool -ErrorAction SilentlyContinue)) {
        if ($tool -eq "gh") { throw "GitHub CLI not found. Install it with: winget install GitHub.cli   (then open a new PowerShell window)" }
        throw "$tool not found. Install Node.js LTS with: winget install OpenJS.NodeJS.LTS   (then open a new PowerShell window)"
    }
}
# wrangler 4 (its undici) needs zstd in node:zlib: Node 22.19+ or 24+. Node 23.0-23.7 and older 22s lack it.
function Node-Ok {
    node -e "const z=require('zlib');const v=process.versions.node.split('.').map(Number);process.exit(z.createZstdDecompress&&(v[0]>22||(v[0]===22&&v[1]>=19))?0:1)" 2>$null | Out-Null
    return $LASTEXITCODE -eq 0
}
if (-not (Node-Ok)) {
    $v = (node --version)
    Write-Host "   Node.js $v is too old for wrangler (it needs 22.19 or newer, with zstd)." -ForegroundColor Yellow
    if ((Get-Command winget -ErrorAction SilentlyContinue) -and (Ask-YesNo "Install the current Node.js LTS with winget now?")) {
        winget install -e --id OpenJS.NodeJS.LTS --accept-package-agreements --accept-source-agreements | Out-Host
        # pick up the new PATH without opening a new window
        $env:Path = [Environment]::GetEnvironmentVariable("Path", "Machine") + ";" + [Environment]::GetEnvironmentVariable("Path", "User")
    }
    if (-not (Node-Ok)) {
        throw "Node.js $(node --version) is still too old. Install Node.js 24 LTS from https://nodejs.org (or: winget uninstall OpenJS.NodeJS; winget install OpenJS.NodeJS.LTS), open a new PowerShell window and run this script again."
    }
    Ok "Node.js $(node --version)"
}
Push-Location $Web
try {
    if (-not (Test-Path (Join-Path $Web "node_modules\wrangler"))) {
        Note "Installing wrangler (npm ci in web\)..."
        npm ci --no-audit --no-fund | Out-Host
        if ($LASTEXITCODE -ne 0) { throw "npm ci failed" }
    }
    Ok "node, npm, gh and wrangler are here"

    # ------------------------------------------------------------- 2. GitHub
    Step "Signing in to GitHub"
    gh auth status 2>$null | Out-Null
    if ($LASTEXITCODE -ne 0) {
        Note "A browser opens; sign in and allow the GitHub CLI."
        gh auth login --hostname github.com --git-protocol https --web --scopes "repo,workflow" | Out-Host
        if ($LASTEXITCODE -ne 0) { throw "GitHub sign-in failed" }
    }
    gh api "repos/$Repo" --jq .full_name 2>$null | Out-Null
    if ($LASTEXITCODE -ne 0) { throw "This GitHub account cannot see $Repo. Run 'gh auth login' with the owner's account." }
    Ok "GitHub: $Repo is reachable"

    # --------------------------------------------------------- 3. Cloudflare
    Step "Signing in to Cloudflare"
    $saved = Read-SecretsFile
    $whoami = $null
    $envToken = $env:CLOUDFLARE_API_TOKEN
    $env:CLOUDFLARE_API_TOKEN = $null   # whoami must use the browser sign-in, not a token from the shell
    try {
        $raw = npx --no-install wrangler whoami --json 2>$null
        if ($LASTEXITCODE -eq 0) { $whoami = From-Json $raw }
        if (-not $whoami -or -not $whoami.loggedIn) {
            Note "A browser opens; sign in to Cloudflare and press Allow."
            npx --no-install wrangler login | Out-Host
            if ($LASTEXITCODE -ne 0) { throw "Cloudflare sign-in failed" }
            $raw = npx --no-install wrangler whoami --json 2>$null
            $whoami = From-Json $raw
            if (-not $whoami) { throw "Could not read the Cloudflare sign-in (wrangler whoami)" }
        }
    } finally { $env:CLOUDFLARE_API_TOKEN = $envToken }
    $accounts = @($whoami.accounts)
    if ($accounts.Count -eq 0) { throw "This Cloudflare sign-in has no accounts." }
    Ok "Cloudflare: signed in as $($whoami.email)"

    # ------------------------------------------------------------ 4. account
    Step "Choosing the Cloudflare account"
    $account = $accounts | Where-Object { $_.id -eq $saved["CLOUDFLARE_ACCOUNT_ID"] } | Select-Object -First 1
    if (-not $account -and $accounts.Count -eq 1) { $account = $accounts[0] }
    if (-not $account) {
        for ($i = 0; $i -lt $accounts.Count; $i++) { Note "[$($i + 1)] $($accounts[$i].name)  ($($accounts[$i].id))" }
        $n = [int](Read-Host "   Which account hosts the simulator? Number")
        $account = $accounts[$n - 1]
        if (-not $account) { throw "No such account" }
    }
    $AccountId = $account.id
    Ok "Account: $($account.name) ($AccountId)"
    if (-not $saved["CLOUDFLARE_ACCOUNT_ID"]) { Save-Secret "CLOUDFLARE_ACCOUNT_ID" $AccountId }

    # -------------------------------------------------------------- 5. token
    Step "Deploy token (Workers Scripts: Edit, D1: Edit)"
    $token = if ($NewToken) { "" } else { $saved["CLOUDFLARE_DEPLOY_TOKEN"] }
    if ($token -and -not (Cf-Get "/user/tokens/verify" $token)) {
        Note "The saved deploy token no longer works; making a new one."
        $token = ""
    }
    if (-not $token) {
        $perms = '[{"key":"workers_scripts","type":"edit"},{"key":"d1","type":"edit"},{"key":"account_settings","type":"read"}]'
        $url = "https://dash.cloudflare.com/profile/api-tokens?permissionGroupKeys=" + [Uri]::EscapeDataString($perms) +
               "&accountId=*&zoneId=all&name=" + [Uri]::EscapeDataString("smart-toy-sim deploy")
        Note "Cloudflare does not let a script create tokens, so a browser page opens with the token form filled in:"
        Note "  1. check it lists Workers Scripts Edit, D1 Edit and Account Settings Read;"
        Note "  2. under Account Resources pick '$($account.name)' (or All accounts);"
        Note "  3. press Continue to summary, then Create Token, and copy the token."
        Start-Process $url
        while (-not $token) {
            $token = (Plain (Read-Host "   Paste the token here (hidden)" -AsSecureString)).Trim()
            if ($token -and -not (Cf-Get "/user/tokens/verify" $token)) {
                Write-Host "   Cloudflare does not accept that token, try again." -ForegroundColor Yellow
                $token = ""
            }
        }
        Save-Secret "CLOUDFLARE_DEPLOY_TOKEN" $token
    }
    if (-not (Cf-Get "/accounts/$AccountId/workers/scripts" $token)) {
        throw "The token cannot list Workers on '$($account.name)'. Make a new one with -NewToken and give it that account."
    }
    $db = Cf-Get "/accounts/$AccountId/d1/database/$D1Id" $token
    if (-not $db) {
        throw "The token cannot open the D1 database smart-toy-sim ($D1Id) on '$($account.name)'. Either the token lacks D1 Edit (rerun with -NewToken) or the database lives in another account (it is named in web\wrangler.jsonc)."
    }
    Ok "Token works: Workers and the smart-toy-sim database are reachable"
    $sub = Cf-Get "/accounts/$AccountId/workers/subdomain" $token
    $subdomain = if ($sub -and $sub.result) { $sub.result.subdomain } else { "" }
    if (-not $subdomain) {
        Write-Host "   This account has no workers.dev subdomain yet. Open Workers & Pages in the Cloudflare dashboard once to pick one, then rerun." -ForegroundColor Yellow
    }

    # ----------------------------------------------------------- 6. passcode
    Step "Reviewer passcode"
    $passcode = if ($NewPasscode) { "" } else { $saved["SIM_PASSCODE"] }
    if (-not $passcode) {
        $typed = (Read-Host "   Type a passcode for reviewers (no quotes), or press Enter to make one") -replace "['`"]", ""
        if ($typed) { $passcode = $typed.Trim() } else {
            $alphabet = "abcdefghjkmnpqrstuvwxyz23456789"
            $rng = [Security.Cryptography.RandomNumberGenerator]::Create()
            $buf = New-Object byte[] 12
            $rng.GetBytes($buf)
            $chars = $buf | ForEach-Object { $alphabet[$_ % $alphabet.Length] }
            $passcode = (-join $chars[0..3]) + "-" + (-join $chars[4..7]) + "-" + (-join $chars[8..11])
        }
        Save-Secret "SIM_PASSCODE" $passcode
    }
    Ok "Passcode: $passcode   (give it to reviewers with the link)"

    # ------------------------------------------------------ 7. GitHub secrets
    Step "Saving GitHub Actions secrets in $Repo"
    $toSet = [ordered]@{
        CLOUDFLARE_API_TOKEN  = $token
        CLOUDFLARE_ACCOUNT_ID = $AccountId
        SIM_PASSCODE          = $passcode
    }
    foreach ($k in @("GROQ_API_KEY", "GEMINI_API_KEY", "OPENROUTER_API_KEY")) {
        if ($saved[$k]) { $toSet[$k] = $saved[$k] }
    }
    foreach ($name in $toSet.Keys) {
        $toSet[$name] | gh secret set $name --repo $Repo | Out-Null
        if ($LASTEXITCODE -ne 0) { throw "Could not set $name (the GitHub account needs admin rights on $Repo)" }
        Ok "$name set"
    }
    $skipped = @("GROQ_API_KEY", "GEMINI_API_KEY", "OPENROUTER_API_KEY") | Where-Object { -not $toSet.Contains($_) }
    if ($skipped) { Note "Not in the secrets file, so not set: $($skipped -join ', ') (the toy then uses Workers AI only)" }

    # ------------------------------------------------------------- 8. deploy
    if ($NoDeploy) { Step "Done. Deploy later from GitHub: Actions > web > Run workflow"; return }
    Step "Deploying (GitHub Actions workflow 'web' on main)"
    $before = gh api "repos/$Repo/actions/workflows/web.yml/runs?per_page=1" --jq ".workflow_runs[0].id" 2>$null
    gh workflow run web.yml --repo $Repo --ref main | Out-Null
    if ($LASTEXITCODE -ne 0) { throw "Could not start the workflow" }
    $runId = $null
    for ($i = 0; $i -lt 30 -and -not $runId; $i++) {
        Start-Sleep -Seconds 2
        $latest = gh api "repos/$Repo/actions/workflows/web.yml/runs?per_page=1" --jq ".workflow_runs[0].id" 2>$null
        if ($latest -and $latest -ne $before) { $runId = $latest }
    }
    if (-not $runId) { throw "The workflow did not start; look at https://github.com/$Repo/actions" }
    Note "Following https://github.com/$Repo/actions/runs/$runId (takes about 5 minutes)"
    gh run watch $runId --repo $Repo --exit-status --interval 10 | Out-Host
    if ($LASTEXITCODE -ne 0) { throw "The deploy failed; open https://github.com/$Repo/actions/runs/$runId to see why." }
    Step "Done"
    if ($subdomain) {
        Ok "Simulator: https://smart-toy-sim.$subdomain.workers.dev"
    } else {
        Ok "Simulator link is in the run summary: https://github.com/$Repo/actions/runs/$runId"
    }
    Ok "Passcode:  $passcode"
} finally {
    Pop-Location
}
