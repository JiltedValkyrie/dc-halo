# Build Halo: DCE (elf + disc image). Reads paths from env or config\config.local.
#   -SkipProfileBake  do not bake the pinned dce-map-editor version before building
#   -DryRun           show the Python and the commands, run nothing
#   -BakeOnly         bake the pinned version (placements, cinematics, scripted cards) and stop; no make
# A disc build first bakes the pinned dce-map-editor version with WINDOWS Python (numpy + Pillow), because the MSYS2
# python that make would use has neither. Make is told it is done (PROFILE_BAKED=1).
# The dev image is the default output ($DC_OUT/halo-dce-dev.cdi, defaulted in build-game.sh); promote it only when the user says it looks good.
param([string[]]$MakeArgs = @("disc"), [switch]$SkipProfileBake, [switch]$DryRun, [switch]$BakeOnly)
$root = Split-Path -Parent $PSScriptRoot
$cfg = Join-Path $root "config\config.local"
$cfgValues = @{}
if (Test-Path $cfg) {
    foreach ($l in Get-Content $cfg) {
        if ($l -match '^([A-Z0-9_]+)=(.+)$') { $cfgValues[$Matches[1]] = $Matches[2] }
        if ($l -match '^(KOS_BASE|KOS_CC_BASE|DC_OUT|CDI_OUT|MSYS2_ROOT)=(.+)$' -and -not (Test-Path "env:$($Matches[1])")) { Set-Item "env:$($Matches[1])" $Matches[2] }
    }
}
if (-not $env:HALO2_XISO -and $cfgValues.ContainsKey("HALO2_XISO")) { $env:HALO2_XISO = $cfgValues["HALO2_XISO"] }
if (-not $env:HALO2_XISO) {
    throw "HALO2_XISO is required: set it to your own Halo 2 Xbox XISO or extracted disc folder; DCE needs maps/01b_spacestation.map for Cortana."
}
if (-not $env:KOS_BASE -and -not $DryRun) { throw "KOS_BASE not set" }
$msys = if ($env:MSYS2_ROOT) { $env:MSYS2_ROOT } else { "C:\msys64" }

function Find-WindowsPython {
    # PYTHON env / config.local first, then the py launcher, then python on PATH; never an MSYS2 python.
    $candidates = @()
    if ($env:PYTHON) { $candidates += $env:PYTHON }
    if ($cfgValues.ContainsKey("PYTHON")) { $candidates += $cfgValues["PYTHON"] }
    $launcher = Get-Command py -ErrorAction SilentlyContinue
    if ($launcher) {
        $exe = & $launcher.Source -3 -c "import sys; print(sys.executable)" 2>$null
        if ($LASTEXITCODE -eq 0 -and $exe) { $candidates += "$exe".Trim() }
    }
    $onPath = Get-Command python -ErrorAction SilentlyContinue
    if ($onPath) { $candidates += $onPath.Source }
    foreach ($c in $candidates) {
        if (-not (Test-Path $c)) { continue }
        $full = (Resolve-Path $c).Path
        if ($full.StartsWith($msys, [System.StringComparison]::OrdinalIgnoreCase)) { continue }
        return $full
    }
    throw "No Windows Python found. Install Python 3.10+ and 'python -m pip install numpy pillow', or set PYTHON=<python.exe> in config\config.local."
}

$h2prep = Join-Path $root "tools\assets\h2_cortana.py"
if ($DryRun) { Write-Host "[dry run] <Windows Python> $h2prep --prepare-map"; Write-Host "[dry run] <Windows Python> $h2prep --no-preview" }
else {
    $py = Find-WindowsPython
    & $py $h2prep --prepare-map
    if ($LASTEXITCODE -ne 0) { throw "Halo 2 map preparation failed (exit $LASTEXITCODE)" }

    # CORTANA2 (her ruling 2026-10-26: "she HAS to be EXACTLY like this"): her package is generated on EVERY build from the code
    # (tools/assets/h2_cortana.py, CORTANA2), so import/prefer can never hold another look than src/level.c draws. Byte-identical
    # when nothing changed (fixed zip timestamps), so the preferred-models step below rebuilds her model only on a real change.
    # --no-preview: the Blender preview (export/h2/cortana/preview.npz) is a separate, manual step.
    & $py $h2prep --no-preview
    if ($LASTEXITCODE -ne 0) { throw "Cortana package generation failed (exit $LASTEXITCODE)" }

    # H2 Cortana is an opt-in replacement written into each already-converted
    # map.  A plain `-SkipProfileBake` disc build used to reuse a10's retail
    # models.pak, silently undoing the requested swap on the image.  Apply it
    # idempotently, then restage, before either build path consumes the disc.
    $preferred = Join-Path $root "tools\assets\apply_preferred_models.py"
    $preferredMaps = @("a10", "b40", "c40", "d40")
    $preferredAny = $false
    foreach ($map in $preferredMaps) {
        if (-not (Test-Path (Join-Path $root "assets_build\$map\models.pak"))) { continue }
        & $py $preferred --map $map
        if ($LASTEXITCODE -ne 0) { throw "Preferred model application failed for $map (exit $LASTEXITCODE)" }
        $preferredAny = $true
    }
    if ($preferredAny) {
        & $py (Join-Path $root "tools\assets\build_a10.py") --stage-only
        if ($LASTEXITCODE -ne 0) { throw "Disc staging after preferred models failed (exit $LASTEXITCODE)" }
    }
}

$pin = Join-Path $root "assets_editable\dce-map-editor\project.json"
$legacyPin = Join-Path $root "assets_editable\cutscene-editor\project.json"   # pre-rename folder; the bake moves it once
$wantBake = (-not $SkipProfileBake) -and ((Test-Path $pin) -or (Test-Path $legacyPin)) -and ($BakeOnly -or ($MakeArgs -contains "disc"))
if ($wantBake) {
    if (-not $py) { $py = Find-WindowsPython }
    $env:PYTHON = $py   # build-game.sh converts it for make's fallback bake
    Write-Host "Profile bake: pinned dce-map-editor version, Python $py"
    $cmd = @((Join-Path $root "tools\assets\build_a10.py"), "--only", "profile-bake")
    & $py (Join-Path $root "tools\assets\cutscene_baking.py") prereq
    if ($LASTEXITCODE -ne 0) { throw "Profile bake prerequisites missing (see above). Fix them, or pass -SkipProfileBake to build with the assets already in assets_build." }
    if ($DryRun) { Write-Host "[dry run] $py $($cmd -join ' ')" }
    else {
        Push-Location $root
        try { & $py @cmd } finally { Pop-Location }
        if ($LASTEXITCODE -ne 0) { throw "Profile bake failed (exit $LASTEXITCODE)" }
    }
}
elseif ($BakeOnly) { Write-Host "Nothing to bake: no dce-map-editor project at $pin" }
# Whatever happened above, make must not run its own (MSYS python) bake step.
$env:PROFILE_BAKED = "1"
if ($BakeOnly) { exit 0 }
if ($DryRun) { Write-Host "[dry run] make $($MakeArgs -join ' ') with CDI_OUT=$(if ($env:CDI_OUT) { $env:CDI_OUT } else { "$(if ($env:DC_OUT) { $env:DC_OUT } else { 'out' })/halo-dce-dev.cdi" })"; exit 0 }
$buildStart = Get-Date
$bash = Join-Path $msys "usr\bin\bash.exe"
$env:MSYSTEM = "MINGW64"; $env:CHERE_INVOKING = "1"; $env:LANG = "C"
$script = (& $bash -lc "cygpath -u '$PSScriptRoot\build-game.sh'")
& $bash -lc "bash '$script' $($MakeArgs -join ' ') </dev/null"
$buildExit = $LASTEXITCODE
# One row in docs/BUILDS.md per image made (the build number counts images, not commits): only when make succeeded AND wrote an image newer than this run's start
# (so `all`, `test`, `clean` or an up-to-date image never add a row). A CDI_OUT=... make argument names the image like the environment does.
if ($buildExit -eq 0) {
    $cdi = $null
    foreach ($a in $MakeArgs) { if ($a -match '^CDI_OUT=(.+)$') { $cdi = $Matches[1] } }
    if (-not $cdi) { $cdi = if ($env:CDI_OUT) { $env:CDI_OUT } else { Join-Path $(if ($env:DC_OUT) { $env:DC_OUT } else { "out" }) "halo-dce-dev.cdi" } }
    if (-not [System.IO.Path]::IsPathRooted($cdi)) { $cdi = Join-Path (Split-Path $PSScriptRoot -Parent) $cdi }
    if ((Test-Path $cdi) -and ((Get-Item $cdi).LastWriteTime -ge $buildStart)) {
        & $(if ($py) { $py } else { "python" }) "$PSScriptRoot/build_number.py" record $cdi
        if ($LASTEXITCODE -ne 0) { Write-Host "WARNING: the image was made but docs/BUILDS.md has no row for it (exit $LASTEXITCODE): add it by hand"; exit 1 }
    } else { Write-Host "No new image at ${cdi}: no row in docs/BUILDS.md" }
}
exit $buildExit
