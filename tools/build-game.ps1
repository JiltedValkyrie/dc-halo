# Build Halo: DCE (elf + disc image). Reads paths from env or config\config.local.
# -BakeEffort N 0 (default, 2026-11-05) = ALL maps at once, phase by phase (every map finishes a phase before the next starts), chunk-vis one map at a time on the whole budget; 3 = three at a time; 1 = one map at a time (never)
#   -SkipProfileBake  do not bake the pinned dce-map-editor version before building
#   -RebakeAll        bake every map again, also the ones whose bake is current (build_map.py --rebake-all; default: a current map is kept, tools/assets/bake_reuse.py)
#   -DryRun           show the Python and the commands, run nothing
#   -BakeOnly         bake the pinned version (placements, cinematics, scripted cards) and stop; no make
#   -Maps a10,a30     a fast test image: bake and stage only the listed campaign maps (a10 is always on the disc). The other maps are not baked or staged,
#                     the menu still works and asks for the disc when one is chosen. The image is test-<maps>-<date time>.cdi, never a numbered name.
#   -Content multiplayer   the MULTIPLAYER half (F15.content, docs/archive/multiplayer/MP_PORT_PLAN.md sec 14): no campaign bake; build_map.py --mp-all, the
#                     MP stage (stage_discs.py --mp-stage: assets_build\disc_mp, or with -MpRelease release disc 3 in assets_build\discs\disc3), make mp-disc.
#                     The default (campaign) is the build as before, plus the image marker (stage_discs.py --marker) in assets_build\disc.
#   -Content both      F15.exec: ONE single image of both halves (GDemu / emulator): the campaign build, the MP maps baked in the same batch (--all --mp-all),
#                     staged into assets_build\disc after the campaign stage (stage_discs.py --add-mp), marker "both"; make disc then builds the MP ELF too and
#                     the image carries MP.BIN + HALO.BIN (tools/mp_exec_image.py --disc), so MAIN > MULTIPLAYER hops with no prompt.
# A disc build first bakes the pinned dce-map-editor version with WINDOWS Python (numpy + Pillow), because the MSYS2
# python that make would use has neither. Make is told it is done (PROFILE_BAKED=1).
# The image is the next numbered one, $DC_OUT/halo-dce-v<NN>-b<N>.cdi (tools/build_number.py name); CDI_OUT names another file. There are no dev builds.
# Self-checks (docs/BUILD.md "Build self-checks"): the tracked Cortana package must be what h2_cortana.py makes (else stop), gallery.pak is
# rebuilt when stale and staged after the restage, and make disc runs tools/verify_build_inputs.py (a numbered CDI_OUT = release rules).
param([string[]]$MakeArgs = @("disc"), [switch]$SkipProfileBake, [switch]$DryRun, [switch]$BakeOnly,
      [ValidateSet(0, 1, 3)][int]$BakeEffort = 0, [ValidateSet("campaign", "multiplayer", "both")][string]$Content = "campaign", [switch]$MpRelease, [switch]$Tester, [switch]$RebakeAll,
      [string]$Maps = "")
$listedMaps = @($Maps -split "," | ForEach-Object { $_.Trim() } | Where-Object { $_ })
if ($listedMaps.Count -gt 0 -and $Content -ne "campaign") { throw "-Maps is for the campaign image only (-Content campaign)" }
$otherMaps = @($listedMaps | Where-Object { $_ -ne "a10" })
$discMapsArgs = @(if ($listedMaps.Count -gt 0) { "--disc-maps=" + ($otherMaps -join ",") })   # -Maps: the stage takes only these maps
$refreshArgs = @(if ($listedMaps.Count -gt 0) { "--maps", ($listedMaps -join ",") })   # -Maps: refresh only these (and a10)
# The MULTIPLAYER half's image is make mp-disc (mk/mp.mk), never make disc: the campaign blocks below (gated on "disc") do not run for it.
if ($Content -eq "multiplayer" -and $MakeArgs.Count -eq 1 -and $MakeArgs[0] -eq "disc") { $MakeArgs = @("mp-disc") }
# design rule (2026-11-10, #249): every image with the MULTIPLAYER half (both, multiplayer) carries crossplay and the console online setup, with no flag typed: PC crossplay
# (MP_CHUPATHINGY: CA + pins packaging in disc / mp-disc) and the VMU online setup (DIRECTORY_CONSOLE_SETUP: without it JOIN says "cannot be created in this build").
# A caller's own value wins (a =0 stays 0). The campaign-only image is unchanged. XP_OFFICIAL_PINS_FILE stays optional: unset = no official server, one warning.
if ($Content -ne "campaign") { foreach ($f in "MP_CHUPATHINGY", "DIRECTORY_CONSOLE_SETUP") { if (-not ($MakeArgs -match "^$f=")) { $MakeArgs += "$f=1" } } }
$root = Split-Path -Parent $PSScriptRoot
# design rule (2026-11-03, supersedes 2026-11-02): a build leaves 2 logical threads free, full speed. 2026-11-04: HIGH priority (bake tools set it in bake_limits.apply; Windows does not pass High to children). Never a low priority, never 8 threads.
# The thread budget (tools/assets/bake_limits.py: logical - BAKE_RESERVE_THREADS, default 2) caps the bake workers and make -j below.
$cfg = Join-Path $root "config\config.local"
$cfgValues = @{}
if (Test-Path $cfg) {
    foreach ($l in Get-Content $cfg) {
        if ($l -match '^([A-Z0-9_]+)=(.+)$') { $cfgValues[$Matches[1]] = $Matches[2] }
        if ($l -match '^(KOS_BASE|KOS_CC_BASE|DC_OUT|CDI_OUT|MSYS2_ROOT|OPENCE_SOURCE|NET_LOG_TARGET|NET_LOG_TARGET_MAC)=(.+)$' -and -not (Test-Path "env:$($Matches[1])")) { Set-Item "env:$($Matches[1])" $Matches[2] }
    }
}
# Every child of this build (Python tempfile, gcc, make, mkdcdisc, ffmpeg) gets TEMP / TMP / TMPDIR under BUILD_TMP
# (config.local) or <checkout>\build\tmp (git-ignored).
$scratchTmp = if ($cfgValues.ContainsKey("BUILD_TMP")) { $cfgValues["BUILD_TMP"] } else { Join-Path $root "build\tmp" }
if (-not [System.IO.Path]::IsPathRooted($scratchTmp)) { $scratchTmp = Join-Path $root $scratchTmp }
$scratchTmp = [System.IO.Path]::GetFullPath($scratchTmp)
New-Item -ItemType Directory -Force $scratchTmp | Out-Null
foreach ($v in "TEMP", "TMP", "TMPDIR") { Set-Item "env:$v" $scratchTmp }
Write-Host "Temp: $scratchTmp"
if (-not $env:HALO2_XISO -and $cfgValues.ContainsKey("HALO2_XISO")) { $env:HALO2_XISO = $cfgValues["HALO2_XISO"] }
if (-not $env:HALO2_XISO) {
    throw "HALO2_XISO is required: set it to your own Halo 2 Xbox XISO or extracted disc folder; DCE needs maps/01b_spacestation.map for Cortana."
}
if (-not $env:KOS_BASE -and -not $DryRun) { throw "KOS_BASE not set" }
$msys = if ($env:MSYS2_ROOT) { $env:MSYS2_ROOT } else { "C:\msys64" }
# Host gcc for the bake (recorded_paths plane probe, C helpers): MINGW_BIN from config.local, else MSYS2's mingw64\bin, first on PATH
$mingwBin = if ($cfgValues.ContainsKey("MINGW_BIN")) { $cfgValues["MINGW_BIN"] } else { Join-Path $msys "mingw64\bin" }
if ((Test-Path (Join-Path $mingwBin "gcc.exe")) -and (($env:PATH -split ';') -notcontains $mingwBin)) { $env:PATH = "$mingwBin;$env:PATH" }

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

# Release-path gates (Parity's audit, queue row 4.1a): decided BEFORE the long bake, so a refusal costs seconds and never comes after the compile.
$wantsImage = (($MakeArgs -contains "disc") -or ($MakeArgs -contains "mp-disc")) -and -not $BakeOnly
if ($wantsImage) {
    # An image is never overwritten: a CDI_OUT / MP_CDI_OUT the caller named (make argument, environment or config.local) that is already on disk stops here (make says it too, after the compile)
    $named = @()
    foreach ($a in $MakeArgs) { if ($a -match '^(?:CDI_OUT|MP_CDI_OUT)=(.+)$') { $named += $Matches[1] } }
    foreach ($v in "CDI_OUT", "MP_CDI_OUT") { $e = (Get-Item "env:$v" -ErrorAction SilentlyContinue).Value; if ($e) { $named += $e } }
    foreach ($n in $named) {
        $full = if ([System.IO.Path]::IsPathRooted($n)) { $n } else { Join-Path $root $n }
        if (Test-Path -LiteralPath $full) { throw "$n already exists: an image is never overwritten. Name another CDI_OUT / MP_CDI_OUT, or move that image out first" }
    }
}
$h2prep = Join-Path $root "tools\assets\h2_cortana.py"
$h2maps = Join-Path $root "tools\assets\h2_maps.py"
if ($DryRun) { Write-Host "[dry run] <Windows Python> $h2prep --prepare-map"; Write-Host "[dry run] <Windows Python> $h2maps"; Write-Host "[dry run] <Windows Python> $h2prep --no-preview --out build\cortana_check.dcactor (must equal the tracked package)" }
else {
    $py = Find-WindowsPython
    if ($wantsImage) {
        # An image is built from a clean committed tree (no -dirty image, no BUILDS row for one): tools/release_gate.py tree counts tracked changes and untracked files under the build inputs
        & $py (Join-Path $PSScriptRoot "release_gate.py") tree
        if ($LASTEXITCODE -ne 0) { throw "The tree is not clean (the line above says what); nothing was baked or built (exit $LASTEXITCODE)" }
        # Report the build number this image will use: max(src/version.h HALO_BUILD, latest recorded + 1). Never stops a build.
        & $py (Join-Path $PSScriptRoot "build_number.py") check
        # TC-1 (Parity 4.1a audit): a numbered image's name decides SERIAL_VERBOSE, the dev screens and the PVR tier, and a TESTER name keeps every test / A-B switch at its default. The Makefile reads them with `?=`,
        # so an environment variable or a make argument beats the name; tools/release_gate.py switches refuses that here, before the bake (make runs it again as the first prerequisite of disc / mp-disc).
        $switchKey = if ($MakeArgs -contains "mp-disc") { "MP_CDI_OUT" } else { "CDI_OUT" }
        $switchImage = $null
        foreach ($a in $MakeArgs) { if ($a -match "^$switchKey=(.+)$") { $switchImage = $Matches[1] } }
        if (-not $switchImage) { $switchImage = (Get-Item "env:$switchKey" -ErrorAction SilentlyContinue).Value }
        if (-not $switchImage) {   # the name this build will get (the same call as below; it only reads)
            $switchNameArgs = @(if ($switchKey -eq "MP_CDI_OUT") { @("--content", "multiplayer") } else { @(if ($Content -eq "both") { "--content", "both" }) + @(if ($Tester) { "--tester" }) })   # @(): one argument alone must stay an array, or the splat spells it letter by letter
            $switchImage = (& $py (Join-Path $PSScriptRoot "build_number.py") name @switchNameArgs).Trim()
            if ($LASTEXITCODE -ne 0 -or -not $switchImage) { throw "tools/build_number.py name failed (exit $LASTEXITCODE): no image name to check the make switches against" }
        }
        $switchHalf = if ($MakeArgs -contains "mp-disc") { "mp" } elseif ($Content -eq "both") { "both" } else { "campaign" }
        $switchSets = @(); foreach ($a in $MakeArgs) { if ($a -match '^[A-Z][A-Z0-9_]*=') { $switchSets += @("--set", $a) } }
        & $py (Join-Path $PSScriptRoot "release_gate.py") switches --cdi "$switchImage" --env --half $switchHalf @switchSets
        if ($LASTEXITCODE -ne 0) { throw "The make switches disagree with the image name (the line above says which); nothing was baked or built (exit $LASTEXITCODE)" }
    }
    # #313: what a fresh clone lacks from outside the repo (tools/fresh_deps.py: SH4DER-PVR at its pin with its SH4ZAM and KOSMOS Maths submodules, Invader definitions, the OpenCE pinned commit for the
    # multiplayer directory) is cloned / fetched here, or the build stops now with one line, never after the long compile.
    # #314: the Cores number (BAKE_RESERVE_THREADS, launcher Build page) is the most logical cores the whole build uses: this process is pinned to the first
    # <budget> cores, so every child (Python, bash, make, the compilers, ffmpeg, mkdcdisc) inherits the mask; the libraries' pools get the same cap.
    $capText = (& $py (Join-Path $root "tools\assets\bake_limits.py") budget)
    if ($LASTEXITCODE -eq 0 -and "$capText".Trim() -match '^\d+$') {
        $cap = [int]"$capText".Trim(); $logical = [Environment]::ProcessorCount
        if ($cap -lt $logical -and $logical -le 64) { [System.Diagnostics.Process]::GetCurrentProcess().ProcessorAffinity = [IntPtr][long]((([uint64]1) -shl $cap) - 1) }
        foreach ($v in "NUMBA_NUM_THREADS", "OMP_NUM_THREADS", "OPENBLAS_NUM_THREADS") { $have = [int](Get-Item "env:$v" -ErrorAction SilentlyContinue).Value; if (-not $have -or $have -gt $cap) { Set-Item "env:$v" "$cap" } }
        Write-Host "Cores: this build uses at most $cap of $logical logical cores"
    }
    & $py (Join-Path $root "tools\fresh_deps.py") --ensure --content $Content
    if ($LASTEXITCODE -ne 0) { throw "A dependency the build needs is missing (the line above says which and how to fix it)" }
    if (-not $env:OPENCE_SOURCE) { $env:OPENCE_SOURCE = Join-Path $root "third_party\OpenCE" }   # after the clone: mk/directory.mk reads it; a developer's own checkout in config.local wins
    # Numba makes the asset bake several times faster with byte-identical output (the bake scripts use it when present, NumPy otherwise).
    # Fetch it when it is missing; a failed install only costs speed, never the build.
    & $py -c "import numba" 2>$null
    if ($LASTEXITCODE -ne 0) {
        Write-Host "Numba not found: installing it for faster baking (python -m pip install --user numba)"
        & $py -m pip install --user numba 2>&1 | Select-Object -Last 2 | ForEach-Object { Write-Host $_ }
        $global:LASTEXITCODE = 0
    }
    & $py $h2prep --prepare-map
    if ($LASTEXITCODE -ne 0) { throw "Halo 2 map preparation failed (exit $LASTEXITCODE)" }
    & $py $h2maps   # every other Halo 2 map the bakes read (gallery, Chief, MP arenas): skipped when already in export/h2/maps
    if ($LASTEXITCODE -ne 0) { throw "Halo 2 map extraction failed (exit $LASTEXITCODE)" }

    # CORTANA2 (2026-10-26: "she HAS to be EXACTLY like this"): her package is generated on EVERY build from the code
    # (tools/assets/h2_cortana.py, CORTANA2), so import/prefer can never hold another look than src/level.c draws. The package is
    # TRACKED (import/ is in git), so the build never rewrites it (that stamped the image '-dirty'): it generates the package into
    # build/ and refuses to go on when the bytes differ from the tracked one (fixed zip timestamps: the same code and disc give the
    # same bytes). --no-preview: the Blender preview (export/h2/cortana/preview.npz) is a separate, manual step.
    $tracked = Join-Path $root "import\prefer\characters\cortana\cortana.dcactor"
    $fresh = Join-Path $root "build\cortana_check.dcactor"
    New-Item -ItemType Directory -Force (Join-Path $root "build") | Out-Null
    & $py $h2prep --no-preview --out $fresh
    if ($LASTEXITCODE -ne 0) { throw "Cortana package generation failed (exit $LASTEXITCODE)" }
    if (-not (Test-Path $tracked)) { throw "Cortana package: import\prefer\characters\cortana\cortana.dcactor is missing. Run: python tools/assets/h2_cortana.py --no-preview, then commit the regenerated package." }
    $packageMatch = "byte for byte"
    if ((Get-FileHash $fresh -Algorithm SHA1).Hash -ne (Get-FileHash $tracked -Algorithm SHA1).Hash) {
        # Another zlib or system packs the same content into other bytes: compare the content.
        & $py (Join-Path $root "tools\assets\dcactor_same.py") $fresh $tracked
        if ($LASTEXITCODE -eq 0) { $packageMatch = "same content, packed by another zlib" }
        else {
            throw "Cortana package: tools/assets/h2_cortana.py now makes a different package than the tracked import\prefer\characters\cortana\cortana.dcactor (fresh copy: build\cortana_check.dcactor). Run: python tools/assets/h2_cortana.py --no-preview, then commit the regenerated package, and build again."
        }
    }
    Write-Host "Cortana package: the tracked package is what the code makes ($packageMatch)"

    # Self-repair (docs/BUILD.md "Build self-checks"): a pack baked by other generator files than this tree's (a10's models.pak / bitmaps.pak after a converter
    # change: --all never rebakes a10) is rebaked here, first, so make disc's stale-bake refusal cannot come after the long compile.
    & $py (Join-Path $root "tools\assets\build_map.py") --refresh-stale @refreshArgs
    if ($LASTEXITCODE -ne 0) { throw "Stale bake refresh failed (exit $LASTEXITCODE)" }

    # H2 Cortana is an opt-in replacement written into each already-converted
    # map.  A plain `-SkipProfileBake` disc build used to reuse a10's retail
    # models.pak, silently undoing the requested swap on the image.  Apply it
    # idempotently, then restage, before either build path consumes the disc.
    $preferred = Join-Path $root "tools\assets\apply_preferred_models.py"
    # Only a10: every other map's bake already runs preferred-models, and
    # running it again after h2-sword rewrites models.pak and stales the bake.
    $preferredMaps = @("a10")
    $preferredAny = $false
    foreach ($map in $preferredMaps) {
        if (-not (Test-Path (Join-Path $root "assets_build\$map\models.pak"))) { continue }
        & $py $preferred --map $map
        if ($LASTEXITCODE -ne 0) { throw "Preferred model application failed for $map (exit $LASTEXITCODE)" }
        $preferredAny = $true
    }
    if ($preferredAny) {
        # #329: apply_preferred_models rewrites models.pak / tagindex.bin, which can drop a10's fanfare row: refresh again AFTER it so the audio chain runs
        # after models / bitmaps / custom-models / preferred models (a read-only stale check, and nothing to do, when everything is current).
        & $py (Join-Path $root "tools\assets\build_map.py") --refresh-stale @refreshArgs
        if ($LASTEXITCODE -ne 0) { throw "Stale bake refresh after the preferred models failed (exit $LASTEXITCODE)" }
        & $py (Join-Path $root "tools\assets\build_map.py") --map a10 --stage-only @discMapsArgs
        if ($LASTEXITCODE -ne 0) { throw "Disc staging after preferred models failed (exit $LASTEXITCODE)" }
    }
}

$pin = Join-Path $root "assets_editable\dce-map-editor\project.json"
$profilePath = Join-Path $root "assets_build\cutscene-profile-build.json"
$profileBefore = if (Test-Path $profilePath) { (Get-FileHash $profilePath -Algorithm SHA256).Hash } else { "" }
$a10WasFresh = $false
$bakeWhich = $null
if (-not $SkipProfileBake -and ($BakeOnly -or ($MakeArgs -contains "disc"))) {
    $mapBuilder = Join-Path $root "tools\assets\build_map.py"
    if ($DryRun) { Write-Host "[dry run] <Windows Python> $mapBuilder $(if ($listedMaps.Count -eq 0) { '--all' } elseif ($otherMaps.Count -gt 0) { "--maps $($otherMaps -join ',')" } else { '(no other map)' }) --effort $BakeEffort, then --map a10 (full when assets_build\a10 is missing, else --stage-only)" }
    else {
        if ($listedMaps.Count -eq 0) { $bakeWhich = @("--all") } elseif ($otherMaps.Count -gt 0) { $bakeWhich = @("--maps", ($otherMaps -join ",")) } else { $bakeWhich = $null }
        if ($bakeWhich) { & $py $mapBuilder @bakeWhich @(if ($Content -eq "both") { "--mp-all" }) --effort $BakeEffort @(if ($RebakeAll) { "--rebake-all" }) }   # both: the MP maps in the same batch (F15.exec)
        if ($LASTEXITCODE -ne 0) { throw "Campaign map bake failed (exit $LASTEXITCODE)" }
        # a10 is the full campaign and is never part of --all (docs/BUILD.md step 7). A fresh checkout has no assets_build\a10 yet: bake it now,
        # last and alone (it also stages the whole disc). With a10 already built it only restages, as before; --refresh-stale keeps it current.
        $a10WasFresh = -not (Test-Path (Join-Path $root "assets_build\a10\campaign\a10.dccp"))
        if (-not $a10WasFresh) { $a10Args = @("--map", "a10", "--stage-only"); $a10Why = "Disc staging after map bake" }
        else { $a10Args = @("--map", "a10"); $a10Why = "a10 full campaign bake (first build in this checkout)"; Write-Host "a10 has not been built here yet: baking the full campaign (long)" }
        & $py $mapBuilder @a10Args @discMapsArgs
        if ($LASTEXITCODE -ne 0) { throw "$a10Why failed (exit $LASTEXITCODE)" }
    }
}
$legacyPin = Join-Path $root "assets_editable\cutscene-editor\project.json"   # pre-rename folder; the bake moves it once
$wantBake = (-not $SkipProfileBake) -and ((Test-Path $pin) -or (Test-Path $legacyPin)) -and ($BakeOnly -or ($MakeArgs -contains "disc"))
if ($wantBake) {
    if (-not $py) { $py = Find-WindowsPython }
    $env:PYTHON = $py   # build-game.sh converts it for make's fallback bake
    Write-Host "Profile bake: pinned dce-map-editor version, Python $py"
    $cmd = @((Join-Path $root "tools\assets\build_map.py"), "--map", "a10", "--only", "profile-bake") + $discMapsArgs   # -Maps: its restage keeps to the listed maps too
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
# Maps baked in the first --all pass read a10 packs and cutscene-profile-build.json, which are written after --all on a fresh checkout or
# after a profile update. Re-run without --rebake-all so bake_reuse only rebakes maps whose external inputs moved, then restage.
$profileAfter = if (Test-Path $profilePath) { (Get-FileHash $profilePath -Algorithm SHA256).Hash } else { "" }
if (-not $DryRun -and $bakeWhich -and ($a10WasFresh -or ($profileBefore -ne $profileAfter))) {
    $whySettle = @()
    if ($a10WasFresh) { $whySettle += "a10 baked fresh" }
    if ($profileBefore -ne $profileAfter) { $whySettle += "cutscene-profile-build.json changed" }
    Write-Host "Settling maps whose external inputs moved ($($whySettle -join ', '))"
    & $py $mapBuilder @bakeWhich @(if ($Content -eq "both") { "--mp-all" }) --effort $BakeEffort
    if ($LASTEXITCODE -ne 0) { throw "Settle map bake failed (exit $LASTEXITCODE)" }
    & $py $mapBuilder --map a10 --stage-only @discMapsArgs
    if ($LASTEXITCODE -ne 0) { throw "Disc staging after settle bake failed (exit $LASTEXITCODE)" }
}
# Whatever happened above, make must not run its own (MSYS python) bake step.
$env:PROFILE_BAKED = "1"
if ($BakeOnly) { exit 0 }

# DREAMCAST MAGIC gallery.pak (docs/BUILD.md "Build self-checks"): no map build makes it. Rebuild it when any of its inputs changed
# (verify_build_inputs.py --gallery-status: exit 3 = stale; a numbered image without the Halo 2 scene maps stops here, exit 1), then put
# the built pak into the staged disc AFTER every restage above (tools/stage_discs.py takes both release discs' root files from there).
# make disc refuses an image whose staged gallery.pak is not the current build.
# The default image name is the next numbered one (docs/VERSIONING.md "CDI file names"), set here so make, the gallery check and the BUILDS row all see the same file.
if (($MakeArgs -contains "mp-disc") -and -not $DryRun -and -not $env:MP_CDI_OUT -and -not ($MakeArgs -match '^MP_CDI_OUT=')) {   # F15.content: one counter, -mp<0.NN> suffix (the MP version label)
    if (-not $py) { $py = Find-WindowsPython }
    $imageName = (& $py "$PSScriptRoot/build_number.py" name --content multiplayer).Trim()
    if ($LASTEXITCODE -ne 0 -or -not $imageName) { throw "tools/build_number.py name --content multiplayer failed (exit $LASTEXITCODE): no image name" }
    $env:MP_CDI_OUT = Join-Path $(if ($env:DC_OUT) { $env:DC_OUT } else { "out" }) $imageName
    $mpCdiSetByUs = $true
}
if ($listedMaps.Count -gt 0 -and ($MakeArgs -contains "disc") -and -not $env:CDI_OUT -and -not ($MakeArgs -match '^CDI_OUT=')) {
    $env:CDI_OUT = Join-Path $(if ($env:DC_OUT) { $env:DC_OUT } else { "out" }) ("test-" + ($listedMaps -join "-") + "-" + (Get-Date -Format "yyyyMMdd-HHmm") + ".cdi")
    $cdiSetByUs = $true
}
if (($MakeArgs -contains "disc") -and -not $DryRun -and -not $env:CDI_OUT -and -not ($MakeArgs -match '^CDI_OUT=')) {
    $imageName = (& $py "$PSScriptRoot/build_number.py" name @(if ($Content -eq "both") { "--content", "both" }) @(if ($Tester) { "--tester" })).Trim()   # both: -full-mp<0.NN>[-PARITYTEST] (F15.exec); -Tester: no -PARITYTEST, so SERIAL_VERBOSE 0 follows from the name (Lead, on her word)
    if ($LASTEXITCODE -ne 0 -or -not $imageName) { throw "tools/build_number.py name failed (exit $LASTEXITCODE): no image name" }
    $env:CDI_OUT = Join-Path $(if ($env:DC_OUT) { $env:DC_OUT } else { "out" }) $imageName
    $cdiSetByUs = $true   # the variable is ours: removed at the end so a second build in this window gets the next number
}
$cdiTarget = $null
foreach ($a in $MakeArgs) { if ($a -match '^CDI_OUT=(.+)$') { $cdiTarget = $Matches[1] } }
if (-not $cdiTarget) { $cdiTarget = $env:CDI_OUT }
if (($MakeArgs -contains "disc") -or ($MakeArgs -contains "mp-disc")) {   # DREAMCAST MAGIC is a row of both halves' menus
    $galleryArgs = @((Join-Path $root "tools\verify_build_inputs.py"), "--gallery-status", "--root", $root)
    if ($cdiTarget) { $galleryArgs += @("--cdi", $cdiTarget) }
    if ($DryRun) { Write-Host "[dry run] <Windows Python> $($galleryArgs -join ' '); on exit 3 build_gallery.py --all; copy assets_build\gallery\disc1\gallery*.pak into assets_build\disc" }
    else {
        if (-not $py) { $py = Find-WindowsPython }
        & $py @galleryArgs
        $galleryState = $LASTEXITCODE
        if ($galleryState -eq 3) {
            Write-Host "Gallery: building gallery.pak (tools/assets/build_gallery.py --all)"
            Push-Location $root
            try { & $py (Join-Path $root "tools\assets\build_gallery.py") --all } finally { Pop-Location }
            if ($LASTEXITCODE -ne 0) { throw "Gallery build failed (exit $LASTEXITCODE)" }
        }
        elseif ($galleryState -ne 0) { throw "Gallery inputs check failed (exit $galleryState): see the lines above for the command that fixes it" }
        $stagedDisc = Join-Path $root "assets_build\disc"
        if (Test-Path (Join-Path $stagedDisc "a10\map.bin")) {
            foreach ($f in "gallery.pak", "gallery_shadow_proxy.pak") { Copy-Item (Join-Path $root "assets_build\gallery\disc1\$f") (Join-Path $stagedDisc $f) -Force }
            Write-Host "Gallery: assets_build\gallery\disc1 gallery.pak + gallery_shadow_proxy.pak staged into assets_build\disc"
        }
    }
}
# F15.content: the MULTIPLAYER half: bake every MP map at once (Numba, the thread budget), then stage its folder from them (never over an existing one).
if ($MakeArgs -contains "mp-disc") {
    $mpDest = if ($MpRelease) { Join-Path $root "assets_build\discs\disc3" } else { Join-Path $root "assets_build\disc_mp" }
    $mpStage = @((Join-Path $root "tools\stage_discs.py"), "--mp-stage", $mpDest) + $(if ($MpRelease) { @("--release") } else { @() })
    $mpName = "$env:MP_CDI_OUT"; foreach ($a in $MakeArgs) { if ($a -match '^MP_CDI_OUT=(.+)$') { $mpName = $Matches[1] } }
    if ($MpRelease -and ($MakeArgs -contains "MP_FF=1") -and $mpName -match 'PARITYTEST') { $mpStage = @((Join-Path $root "tools\disc3_ff.py"), $mpDest) }   # FF-NET S0: disc 3 + /cd/ffc40, PARITYTEST only (tools/disc3_ff.py)
    if ($DryRun) { Write-Host "[dry run] <Windows Python> build_map.py --mp-all --effort $BakeEffort; <Windows Python> $($mpStage -join ' ')" }
    else {
        if (-not $py) { $py = Find-WindowsPython }
        if (-not $SkipProfileBake) {
            & $py (Join-Path $root "tools\assets\build_map.py") --mp-all --effort $BakeEffort @(if ($RebakeAll) { "--rebake-all" })
            if ($LASTEXITCODE -ne 0) { throw "MULTIPLAYER map bake failed (exit $LASTEXITCODE)" }
        }
        & $py @mpStage
        if ($LASTEXITCODE -ne 0) { throw "MULTIPLAYER staging refused (see above; exit $LASTEXITCODE)" }
    }
    $MakeArgs += @("MP_DISC_ASSETS=$($mpDest -replace '\\', '/')")
    if (-not $MpRelease) { $MakeArgs += @("MP_PADDING=0") }   # the single image: no data-track padding (mk/mp.mk)
}
# F15.content: the campaign single image says what it holds (/image.bin, src/disc_swap.h); refused when assets_build\disc holds an MP map from another build.
if (($MakeArgs -contains "disc") -and -not ($MakeArgs -match '^DISC_ASSETS=') -and (Test-Path (Join-Path $root "assets_build\disc\a10\map.bin"))) {
    $markArgs = @((Join-Path $root "tools\stage_discs.py"), "--marker", (Join-Path $root "assets_build\disc"), "--content", $(if ($Content -eq "both") { "both" } else { "campaign" })) + $(if ($cdiTarget) { @("--cdi", "$cdiTarget") } else { @() })   # PF-7: a numbered name refuses a half with a map missing (stage_discs.py whole_problem)
    $addMp = @((Join-Path $root "tools\stage_discs.py"), "--add-mp", (Join-Path $root "assets_build\disc"))   # both: the MP maps next to the campaign's (after every restage above)
    if ($DryRun) { if ($Content -eq "both") { Write-Host "[dry run] <Windows Python> $($addMp -join ' ')" }; Write-Host "[dry run] <Windows Python> $($markArgs -join ' ')" }
    else {
        if (-not $py) { $py = Find-WindowsPython }
        if ($Content -eq "both") {
            & $py @addMp
            if ($LASTEXITCODE -ne 0) { throw "Staging the MULTIPLAYER maps into the single image failed (see above; exit $LASTEXITCODE)" }
        }
        & $py @markArgs
        if ($LASTEXITCODE -ne 0) { throw "The image marker step refused the staged disc (see above; exit $LASTEXITCODE)" }
    }
}
if ($DryRun -and ($MakeArgs -contains "mp-disc")) { Write-Host "[dry run] make $($MakeArgs -join ' ') with MP_CDI_OUT=$(if ($env:DC_OUT) { $env:DC_OUT } else { 'out' })/halo-dce-v<NN>-b<N>-mp<0.NN>-PARITYTEST.cdi (the next numbered name, 0.NN = the MP version label)"; exit 0 }
if ($DryRun) { Write-Host "[dry run] make $($MakeArgs -join ' ') with CDI_OUT=$(if ($env:CDI_OUT) { $env:CDI_OUT } else { "$(if ($env:DC_OUT) { $env:DC_OUT } else { 'out' })/halo-dce-v<NN>-b<N>.cdi (the next numbered name)" })"; exit 0 }
# Preflight: the same input check make disc runs (tools/verify_build_inputs.py), now, before the compile, so a refusal costs seconds and not a 25 minute build.
# make runs it again and writes the same flag file first (tools/devmode.py), so nothing changes between the two.
if (-not $py) { $py = Find-WindowsPython }
if ($wantsImage) {
    & $py (Join-Path $PSScriptRoot "release_gate.py") tree   # the bake may not have changed a tracked file or left a new source behind (release_build.py keep compare says which)
    if ($LASTEXITCODE -ne 0) { throw "The tree is not clean after the bake (see above); nothing was compiled (exit $LASTEXITCODE)" }
}
function Get-MakeSwitch([string]$name) {
    foreach ($a in $MakeArgs) { if ($a -match "^$name=(.*)$") { return $Matches[1] } }
    $e = (Get-Item "env:$name" -ErrorAction SilentlyContinue).Value
    if ($e) { return $e } else { return "0" }
}
$preDisc = Join-Path $root "assets_build\disc"
if ($MakeArgs -contains "disc") {
    # -Content campaign and both build on the staged campaign half: a missing one used to skip this whole check and fall through to the compile (Parity 4.1a)
    if ($Content -ne "multiplayer" -and -not (Test-Path (Join-Path $preDisc "a10\map.bin"))) {
        throw "The staged campaign half is missing ($preDisc\a10\map.bin) and -Content $Content needs it: bake and stage first (build-game.ps1 without -SkipProfileBake); nothing was compiled"
    }
    if ($Content -ne "multiplayer") {
        # PF-7 (Parity's 4.1a audit): a10 alone said "the half is there". A numbered image needs EVERY map of its half (campaign: all ten; both: and the MULTIPLAYER maps); a test image's own name keeps the old rule
        & $py (Join-Path $PSScriptRoot "stage_discs.py") --require-whole $preDisc --content $Content --cdi "$cdiTarget"
        if ($LASTEXITCODE -ne 0) { throw "The staged half is not whole for this image name (the line above names the maps); nothing was compiled (exit $LASTEXITCODE)" }
    }
    if (Test-Path (Join-Path $preDisc "a10\map.bin")) {
        # the same content gate make disc runs (after the compile): the image name and the crossplay switches against what was staged
        & $py (Join-Path $PSScriptRoot "release_gate.py") disc $preDisc --cdi "$cdiTarget" --crossplay (Get-MakeSwitch "MP_CHUPATHINGY") --directory (Get-MakeSwitch "DIRECTORY_CONSOLE_SETUP")
        if ($LASTEXITCODE -ne 0) { throw "The staged disc is not the image this build names (see above); nothing was compiled (exit $LASTEXITCODE)" }
        & $py (Join-Path $root "tools\devmode.py") $preDisc
        $preArgs = @((Join-Path $root "tools\verify_build_inputs.py"), $preDisc)
        if ($cdiTarget) { $preArgs += @("--cdi", $cdiTarget) }
        & $py @preArgs
        if ($LASTEXITCODE -ne 0) { throw "The build input check refused the staged disc (see above); nothing was compiled (exit $LASTEXITCODE)" }
    }
}
if ($MakeArgs -contains "mp-disc") {
    # the MULTIPLAYER image's own preflight (make mp-disc runs the same check after ITS compile)
    if (-not (Test-Path (Join-Path $mpDest "hangemhigh\mpgame.bin")) -and -not (Test-Path (Join-Path $mpDest "bloodgulch\mpgame.bin"))) { throw "The staged MULTIPLAYER folder ($mpDest) holds no MP map; nothing was compiled" }
    $mpTarget = $null
    foreach ($a in $MakeArgs) { if ($a -match '^MP_CDI_OUT=(.+)$') { $mpTarget = $Matches[1] } }
    if (-not $mpTarget) { $mpTarget = $env:MP_CDI_OUT }
    & $py (Join-Path $root "tools\devmode.py") $mpDest
    $mpArgs = @((Join-Path $root "tools\verify_build_inputs.py"), $mpDest)
    if ($mpTarget) { $mpArgs += @("--cdi", $mpTarget) }
    & $py @mpArgs
    if ($LASTEXITCODE -ne 0) { throw "The build input check refused the staged MULTIPLAYER disc (see above); nothing was compiled (exit $LASTEXITCODE)" }
}
# make -jN never above the thread budget (one -j on the command line stays as given when it fits; a larger one is lowered)
if (-not $py) { $py = Find-WindowsPython }
$jobBudget = 1
$budgetText = (& $py (Join-Path $root "tools\assets\bake_limits.py") budget)
if ($LASTEXITCODE -eq 0 -and "$budgetText".Trim() -match '^\d+$') { $jobBudget = [Math]::Max(1, [int]"$budgetText".Trim()) } else { Write-Host "warning: bake_limits budget failed, make -j capped at 1" }
$MakeArgs = @($MakeArgs | ForEach-Object { if ($_ -match '^-j(\d+)$' -and [int]$Matches[1] -gt $jobBudget) { "-j$jobBudget" } else { $_ } })
$buildStart = Get-Date
$env:VERIFY_PATH = $env:PATH   # the bake's own PATH (tools are found by it: bake_reuse hashes which ffmpeg / gcc it saw): the recipes' verify_build_inputs step runs with it, not the MSYS one
$env:VERIFY_PYTHON = $py   # PF-3: the make recipes' image gate (verify_build_inputs.py) runs with this Windows Python (numpy); MSYS2's has none and the gate refuses a numbered image it cannot check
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
    if (-not $cdi) { $cdi = $env:CDI_OUT }
    if ($MakeArgs -contains "mp-disc") {   # F15.content: the MP image's name is MP_CDI_OUT (mk/mp.mk)
        $cdi = $null
        foreach ($a in $MakeArgs) { if ($a -match '^MP_CDI_OUT=(.+)$') { $cdi = $Matches[1] } }
        if (-not $cdi) { $cdi = $env:MP_CDI_OUT }
    }
    if ($listedMaps.Count -gt 0) { Write-Host "Test image ${cdi}: no row in docs/BUILDS.md" }
    elseif (-not $cdi) { Write-Host "No CDI_OUT named: no row in docs/BUILDS.md" }
    else {
        if (-not [System.IO.Path]::IsPathRooted($cdi)) { $cdi = Join-Path (Split-Path $PSScriptRoot -Parent) $cdi }
        if ((Test-Path $cdi) -and ((Get-Item $cdi).LastWriteTime -ge $buildStart)) {
            & $(if ($py) { $py } else { "python" }) "$PSScriptRoot/build_number.py" record $cdi
            if ($LASTEXITCODE -ne 0) { Write-Host "WARNING: the image was made but docs/BUILDS.md has no row for it (exit $LASTEXITCODE; a build number already recorded for other code is exit 3): tell dc-halo-lead, who sets HALO_BUILD and adds the row"; exit 1 }
        } else { Write-Host "No new image at ${cdi}: no row in docs/BUILDS.md" }
    }
}
if ($cdiSetByUs) { Remove-Item Env:CDI_OUT -ErrorAction SilentlyContinue }
if ($mpCdiSetByUs) { Remove-Item Env:MP_CDI_OUT -ErrorAction SilentlyContinue }
exit $buildExit
