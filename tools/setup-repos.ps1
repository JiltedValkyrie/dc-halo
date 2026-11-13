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
    @{ Name = 'KallistiOS'; Destination = (Join-Path $Root 'third_party/KallistiOS'); Url = 'https://github.com/KallistiOS/KallistiOS.git'; Note = 'SDK and dc-chain source' },
    @{ Name = 'SH4ZAM'; Destination = (Join-Path $Root 'third_party/sh4zam'); Url = 'https://github.com/gyrovorbis/sh4zam.git'; Ref = 'v0.10.0'; Note = 'MIT SH-4 math library (tools/sh4zam_lib.mk builds the v0.10.0 source list)' },
    @{ Name = 'Invader definitions'; Destination = (Join-Path $Root 'third_party/invader'); Url = 'https://github.com/SnowyMouse/invader.git'; Note = 'GPLv3 build-time tag schema reference; never shipped' },
    @{ Name = 'OpenCE'; Destination = (Join-Path $Root 'third_party/OpenCE'); Url = 'https://github.com/OpenCommunityEdition/OpenCE.git'; Note = 'behavior reference source' },
    @{ Name = 'mkdcdisc'; Destination = (Join-Path $Root 'third_party/mkdcdisc'); Url = 'https://gitlab.com/simulant/mkdcdisc.git'; Note = 'Dreamcast disc-image builder source' }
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
        if ($Repo.Ref) { & git clone --depth 1 --branch $Repo.Ref $Repo.Url $Destination } else { & git clone --depth 1 $Repo.Url $Destination }
        if ($LASTEXITCODE -ne 0) { throw "Clone failed: $($Repo.Name)" }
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
