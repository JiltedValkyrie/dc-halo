# Builds KallistiOS. Reads KOS_BASE/KOS_CC_BASE from env or config\config.local.
$root = Split-Path -Parent $PSScriptRoot
$cfg = Join-Path $root "config\config.local"
if (Test-Path $cfg) {
    foreach ($l in Get-Content $cfg) { if ($l -match '^(KOS_BASE|KOS_CC_BASE|MSYS2_ROOT)=(.+)$' -and -not (Test-Path "env:$($Matches[1])")) { Set-Item "env:$($Matches[1])" $Matches[2] } }
}
if (-not $env:KOS_BASE -or -not $env:KOS_CC_BASE) { throw "KOS_BASE / KOS_CC_BASE not set" }
$msys = if ($env:MSYS2_ROOT) { $env:MSYS2_ROOT } else { "C:\msys64" }
$bash = Join-Path $msys "usr\bin\bash.exe"
$env:MSYSTEM = "MINGW64"; $env:CHERE_INVOKING = "1"; $env:LANG = "C"
$script = (& $bash -lc "cygpath -u '$PSScriptRoot\build-kos.sh'")
& $bash -lc "bash '$script'"
exit $LASTEXITCODE
