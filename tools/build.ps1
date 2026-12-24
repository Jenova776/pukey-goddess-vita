# Compila o VPK (build\pukey_vita.vpk). Caminhos: variaveis de ambiente ou local.env (modelo em local.env.example):
#   VITASDK   raiz do VitaSDK      PK_MSYS2  raiz do MSYS2 (padrao C:\msys64), com cmake e ninja do UCRT64
param(
    [switch]$Clean
)

$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $PSScriptRoot
$BuildDir = Join-Path $Root "build"

if ($Clean -and (Test-Path $BuildDir)) {
    Remove-Item $BuildDir -Recurse -Force
}

$cfg = Join-Path $Root "local.env"
if (Test-Path $cfg) {
    foreach ($l in Get-Content $cfg) {
        if ($l -match '^\s*(\w+)\s*=\s*"?(.*?)"?\s*$' -and $Matches[2] -and -not [Environment]::GetEnvironmentVariable($Matches[1])) {
            [Environment]::SetEnvironmentVariable($Matches[1], $Matches[2])
        }
    }
}
$Msys = if ($env:PK_MSYS2) { $env:PK_MSYS2 } else { "C:\msys64" }
$Bash = Join-Path $Msys "usr\bin\bash.exe"
if (-not (Test-Path $Bash)) { Write-Error "MSYS2 not found in $Msys (set PK_MSYS2)"; exit 1 }
if (-not $env:VITASDK) { Write-Error "Set VITASDK (VitaSDK folder)"; exit 1 }

$env:MSYSTEM = "UCRT64"
$env:CHERE_INVOKING = "1"

# O PowerShell 5.1 remove aspas internas de argumentos nativos; por isso o comando fica em build.sh
$p = $Root.Replace([char]92, [char]47)
if ($p -match '^([A-Za-z]):(.*)$') { $p = "/" + $Matches[1].ToLower() + $Matches[2] }
& $Bash -l ($p + "/tools/build.sh")
if ($LASTEXITCODE -ne 0) {
    Write-Error "Build failed with exit code $LASTEXITCODE"
    exit $LASTEXITCODE
}

$warn = Select-String -Path (Join-Path $BuildDir "build_output.txt") -Pattern "warning:" -SimpleMatch
if ($warn) {
    Write-Host "`n[WARN] $($warn.Count) warning(s) - project rule: 0 warnings" -ForegroundColor Yellow
}

$vpk = Join-Path $BuildDir "pukey_vita.vpk"
if (Test-Path $vpk) {
    Write-Host "`n[OK] Built VPK: $vpk ($((Get-Item $vpk).Length) bytes)" -ForegroundColor Green
}
