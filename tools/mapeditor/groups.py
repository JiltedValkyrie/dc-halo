"""The map picker's groups: every map sits in exactly one of them.

Halo CE        campaign and other single-player maps
Halo CE MP     the Halo CE multiplayer maps (tools/assets/mp_maps.MP_MAPS)
Halo 2 MP      the Halo 2 multiplayer maps on the disc
Halo 2 MP+     the Halo 2 downloadable maps (mp_maps.MP_H2_PACK)
"""
from __future__ import annotations

from . import ensure_asset_tools
from .paths import h2_name, is_h2_id

ensure_asset_tools()
import mp_maps  # noqa: E402

CE = "Halo CE"
CE_MP = "Halo CE MP"
H2_MP = "Halo 2 MP"
H2_MP_PLUS = "Halo 2 MP+"
GROUPS = (CE, CE_MP, H2_MP, H2_MP_PLUS)


def group_of(map_id: str) -> str:
    """The group a map id ('a10', 'damnation', 'h2/midship') belongs to."""
    if is_h2_id(map_id):
        return H2_MP_PLUS if h2_name(map_id) in mp_maps.MP_H2_PACK else H2_MP
    return CE_MP if map_id in mp_maps.MP_MAPS else CE


def maps_by_group(map_ids) -> dict:
    """{group: [map ids in the given order]} with every group present, even when empty."""
    out = {g: [] for g in GROUPS}
    for map_id in map_ids:
        out[group_of(map_id)].append(map_id)
    return out
