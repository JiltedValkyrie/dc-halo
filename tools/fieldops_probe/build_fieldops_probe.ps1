# FIELD OPS hardware probe: one unnumbered test image (out\fieldops-test-1.cdi by default), built under MSYS2 bash with the KOS environment from config\config.local.
# Usage: powershell -File tools\fieldops_probe\build_fieldops_probe.ps1 [-Name fieldops-test-2]   (an existing image is refused, never overwritten)
param([string]$Name = 'fieldops-test-1', [switch]$HerIdentity)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$cfg = Join-Path $root 'config\config.local'
if (Test-Path $cfg) {
    foreach ($l in Get-Content $cfg) {
        if ($l -match '^(KOS_BASE|KOS_CC_BASE|DC_OUT|MKDCDISC|MSYS2_ROOT|MINGW_BIN)=(.+)$' -and -not (Test-Path "env:$($Matches[1])")) { Set-Item "env:$($Matches[1])" $Matches[2] }
    }
}
if (-not $env:KOS_BASE) { throw 'KOS_BASE not set (config\config.local, written by the launcher)' }
# the SH-4 gcc loads libwinpthread-1.dll from the MinGW bin: that folder goes first on PATH, in Windows form (LEADAGENT.md section 4)
$mingw = $env:MINGW_BIN
if (-not $mingw) { throw 'MINGW_BIN not set (config\config.local): the SH-4 gcc needs the MinGW bin' }
$msys = if ($env:MSYS2_ROOT) { $env:MSYS2_ROOT } else { Split-Path -Parent (Split-Path -Parent $mingw) }
$env:PATH = "$mingw;$env:PATH"
$bash = Join-Path $msys 'usr\bin\bash.exe'
$out = if ($env:DC_OUT) { $env:DC_OUT } else { Join-Path $root 'out' }
$env:FIELDOPS_EXTRA_CFLAGS = if ($HerIdentity) { '-DFIELDOPS_HER_IDENT=1' } else { '' }
$script = (& $bash -lc "cygpath -u '$PSScriptRoot\build_fieldops_probe.sh'").Trim()
$outPosix = (& $bash -lc "cygpath -u '$out'").Trim()
& $bash -lc "bash '$script' '$outPosix' '$Name' </dev/null"
if ($LASTEXITCODE -ne 0) { throw "probe build failed (exit $LASTEXITCODE)" }
Write-Host "probe image: $(Join-Path $out "$Name.cdi")"
