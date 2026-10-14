# Builds the Dreamcast sh-elf toolchain via MSYS2. Reads KOS_BASE from env or config\config.local.
# Optional: MSYS2_ROOT (default C:\msys64), TOOLCHAIN_PATH (msys path, default /opt/toolchains/dc/sh-elf)
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
$cfg = Join-Path $root "config\config.local"
if (-not $env:KOS_BASE -and (Test-Path $cfg)) {
    foreach ($l in Get-Content $cfg) { if ($l -match '^(KOS_BASE|MSYS2_ROOT|TOOLCHAIN_PATH)=(.+)$') { Set-Item "env:$($Matches[1])" $Matches[2] } }
}
if (-not $env:KOS_BASE) { throw "KOS_BASE not set (env or config\config.local)" }
$msys = if ($env:MSYS2_ROOT) { $env:MSYS2_ROOT } else { "C:\msys64" }
$bash = Join-Path $msys "usr\bin\bash.exe"
if (-not (Test-Path $bash)) { throw "MSYS2 not found at $msys. Install it or set MSYS2_ROOT." }
$env:MSYSTEM = "MINGW64"
$env:CHERE_INVOKING = "1"
$ErrorActionPreference = "Continue"  # native stderr (pacman warnings) must not abort
$env:LANG = "C"
$script = (& $bash -lc "cygpath -u '$PSScriptRoot\build-toolchain.sh'")
& $bash -lc "bash '$script'"
exit $LASTEXITCODE
