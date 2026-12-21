<#
Fetch DCE's public source/reference repositories into ignored third_party folders.

Never fetches BIOS, game images, extracted game data, build output, or private
repositories. Existing directories are inspected only: this script never pulls,
resets, deletes, or overwrites them.
#>
[CmdletBinding(SupportsShouldProcess)]
param(
    # Clone only these repos (by Name), e.g. -Only KallistiOS. The launcher's install action uses it.
    [string[]]$Only = @()
)

$ErrorActionPreference = 'Stop'
$Root = Split-Path -Parent $PSScriptRoot
$Repos = @(
    @{ Name = 'KallistiOS'; Destination = (Join-Path $Root 'third_party/KallistiOS'); Url = 'https://github.com/KallistiOS/KallistiOS.git'; Ref = '80e4493c28ad4a1ed777cb1c1529a78bad05bac7'; Note = 'SDK and dc-chain source, pinned: the next commit (fa96ffd, 2026-12-15) changes the vblank handle that HACC and src/ use' },
    @{ Name = 'SH4DER-PVR'; Destination = (Join-Path $Root 'third_party/SH4DER-PVR'); Url = 'https://github.com/JiltedValkyrie/SH4DER-PVR.git'; Ref = 'a2059d3c10d140e437074b901d3bfafc24b81bf2'; Submodules = @('third_party/kosmaths', 'third_party/sh4zam'); Note = 'effect library, pinned by commit, with the two submodules it records: KOSMOS Maths and SH4ZAM (the game builds from these copies only; tools/fresh_deps.py checks them)' },
    @{
        Name = 'HACC'
        Destination = (Join-Path $Root 'third_party/HACC')
        Url = 'https://github.com/JiltedValkyrie/HACC.git'
        Ref = '049ae845c6782407ae23780fd20720bf74784de5'
        Note = 'PowerVR pixel-maths library for the bloom, pinned by commit, used whole'
    },
    @{ Name = 'Invader definitions'; Destination = (Join-Path $Root 'third_party/invader'); Url = 'https://github.com/SnowyMouse/invader.git'; Note = 'GPLv3 build-time tag schema reference; never shipped' },
    @{ Name = 'OpenCE'; Destination = (Join-Path $Root 'third_party/OpenCE'); Url = 'https://github.com/OpenCommunityEdition/OpenCE.git'; Note = 'behavior reference source' },
    @{ Name = 'mkdcdisc'; Destination = (Join-Path $Root 'third_party/mkdcdisc'); Url = 'https://gitlab.com/simulant/mkdcdisc.git'; Note = 'Dreamcast disc-image builder source' },
    @{ Name = 'dcload-ip'; Destination = (Join-Path $Root 'third_party/dcload-ip'); Url = 'https://github.com/KallistiOS/dcload-ip.git'; Ref = '91724ed0ace4e0e57646f4c6f156f6a52f1ca495'; Note = 'BBA boot: dc-tool-ip and the loader disc (tools/bba_boot.py --setup)' }
)

if (-not (Get-Command git -ErrorAction SilentlyContinue)) {
    throw 'Git not found. Install Git, then run this script again.'
}

foreach ($Repo in $Repos) {
    if ($Only.Count -gt 0 -and $Only -notcontains $Repo.Name) { continue }
    $Destination = $Repo.Destination
    if (Test-Path -LiteralPath $Destination) {
        $GitDir = Join-Path $Destination '.git'
        if (Test-Path -LiteralPath $GitDir) {
            Write-Host "[keep] $($Repo.Name): $Destination"
        }
        else {
            Write-Host "[keep] $($Repo.Name): $Destination (existing source tree; not modified)"
        }
        continue
    }
    if ($PSCmdlet.ShouldProcess($Destination, "clone $($Repo.Name) from $($Repo.Url)")) {
        $Container = Split-Path -Parent $Destination
        New-Item -ItemType Directory -Force -Path $Container | Out-Null
        Write-Host "[clone] $($Repo.Name): $($Repo.Url)"
        if ($Repo.Ref -match '^[0-9a-f]{40}$') {   # a commit: --branch cannot name it; fetch that one commit and check it out (tools/fresh_deps.py clone)
            $Part = "$Destination.part"   # built beside the folder, renamed into place only when the checkout worked; a failed run leaves only .part, reused next time
            & git init -q $Part
            if ($LASTEXITCODE -eq 0) { & git -C $Part fetch --progress --depth 1 $Repo.Url $Repo.Ref }
            if ($LASTEXITCODE -eq 0) { & git -C $Part checkout -q -f --detach FETCH_HEAD }   # -f / --force: check out over files a stopped run left in .part
            if ($LASTEXITCODE -eq 0 -and $Repo.Submodules) { & git -C $Part submodule update --progress --init --force --depth 1 -- @($Repo.Submodules) }   # only these, each at the commit the pinned commit records
            if ($LASTEXITCODE -eq 0) { Rename-Item -LiteralPath $Part -NewName (Split-Path -Leaf $Destination) }
        } elseif ($Repo.Ref) { & git clone --progress --depth 1 --branch $Repo.Ref $Repo.Url $Destination } else { & git clone --progress --depth 1 $Repo.Url $Destination }
        if ($LASTEXITCODE -ne 0) {
            if (Test-Path -LiteralPath "$Destination.part") { throw "Clone failed: $($Repo.Name). Run again; if the same git error comes back, move $Destination.part away (Recycle Bin)." }
            throw "Clone failed: $($Repo.Name)"
        }
    }
}

# OpenCE: the multiplayer directory TLS and crypto come from its pinned commit (tools/net/opence_discovery.py OPENCE_REVISION), which a --depth 1 clone
# of the default branch lacks. tools/fresh_deps.py fetches that one commit (no checkout); Build runs it too.
$py = Get-Command python -ErrorAction SilentlyContinue
if ($py -and -not $WhatIfPreference -and ($Only.Count -eq 0 -or $Only -contains 'OpenCE')) {
    & $py.Source (Join-Path $Root 'tools/fresh_deps.py') --ensure --content multiplayer
    if ($LASTEXITCODE -ne 0) { Write-Host 'OpenCE pinned commit not fetched yet: Build fetches it before the multiplayer compile.' }
}

Write-Host ''
Write-Host 'Fetched public source/reference repos only.'
Write-Host 'Not fetched: Dreamcast BIOS, Halo CE ISO/XISO, Halo 2 ISO/XISO, extracted game assets, or build output.'
Write-Host 'Set your own HALO_XISO and HALO2_XISO with: python launcher/launcher.py setup'
Write-Host 'Build KallistiOS/toolchain, SH4ZAM and mkdcdisc, or fetch an emulator (Flycast first, Demul): python launcher/launcher.py install (asks before every step; see docs/BUILD.md).'
