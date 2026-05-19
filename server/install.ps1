# install.ps1 — set up a venv and install the Cardputer STT server.
# Windows PowerShell. Run from the server\ directory.

$ErrorActionPreference = "Stop"

$here = Split-Path -Parent $MyInvocation.MyCommand.Path
Set-Location $here

$py = $env:PYTHON
if (-not $py) { $py = "python" }

try {
    $verLine = & $py -c "import sys; print('%d.%d' % sys.version_info[:2])"
} catch {
    Write-Error "Could not run '$py'. Set `$env:PYTHON to a python.exe path."
}

if ($verLine -notmatch '^3\.(11|12|13)$') {
    Write-Error "Need Python 3.11+ (got $verLine). Set `$env:PYTHON to a newer interpreter."
}

if (-not (Test-Path .venv)) {
    Write-Host "Creating .venv with $py ..."
    & $py -m venv .venv
}

& .\.venv\Scripts\Activate.ps1
python -m pip install --upgrade pip

# Detect CUDA (nvidia-smi present) — choose float16 compute on GPU, fall back
# to int8 on CPU otherwise. The user can still override with --compute-type.
$cuda = $false
try {
    & nvidia-smi -L *> $null
    if ($LASTEXITCODE -eq 0) { $cuda = $true }
} catch { }

if ($cuda) {
    Write-Host "CUDA detected: faster-whisper will use GPU+float16 by default."
} else {
    Write-Warning "No CUDA detected: server will run on CPU with int8 (slower)."
}

python -m pip install -e ".[dev]"

Write-Host ""
Write-Host "Installed. To run:"
Write-Host ""
Write-Host "    .\.venv\Scripts\Activate.ps1"
$tokenCmd = "python -c `"import secrets; print(secrets.token_hex(24))`""
Write-Host "    `$token = $tokenCmd"
Write-Host "    python -m server --token `$token --model small"
