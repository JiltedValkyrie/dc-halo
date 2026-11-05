"""Pinned a10 DISPLAY data for test_a10_frozen_golden.py (F78 / F82 FROZEN, AGENTS.md). Narrowed 2026-11-04 (her order: only the two displays stay identical) from the approved golden of 2026-10-31:
the command display model blob, the `monitors` self-illumination row and the materials that carry it per BSP, the `monitors glow` RED mask. Every other a10 row was dropped. Never re-pin to silence the test."""

SRC = {'draw_self_illum': '419d37c12d33b48c', 'multiplied_only': '6c3028b2746548fb', 'si_fill': 'a6f188805ef2c39e', 'ta_layers_multiplied_drop': 'acd8e6acb61b353f'}
GOLDEN = {'bsp': {'a10_space': {'si': [(3274, 3277, 1.0, 0, 1.0, 1.0, 1.0, 0.0, 0.0, 0.0, 0, 1.0, 0.0)], 'si_materials': [(24, 3274, 0, 0, 0)]},
         'a10a': {'si': [(3274, 3277, 1.0, 0, 1.0, 1.0, 1.0, 0.0, 0.0, 0.0, 0, 1.0, 0.0)], 'si_materials': [(169, 3274, 0, 0, 0)]},
         'a10b': {'si': [(3274, 3277, 1.0, 0, 1.0, 1.0, 1.0, 0.0, 0.0, 0.0, 0, 1.0, 0.0)], 'si_materials': [(228, 3274, 0, 0, 0)]},
         'a10c': {'si': [(3274, 3277, 1.0, 0, 1.0, 1.0, 1.0, 0.0, 0.0, 0.0, 0, 1.0, 0.0)], 'si_materials': []},
         'a10d': {'si': [(3274, 3277, 1.0, 0, 1.0, 1.0, 1.0, 0.0, 0.0, 0.0, 0, 1.0, 0.0)], 'si_materials': []},
         'a10e': {'si': [(3274, 3277, 1.0, 0, 1.0, 1.0, 1.0, 0.0, 0.0, 0.0, 0, 1.0, 0.0)], 'si_materials': []},
         'a10f': {'si': [(3274, 3277, 1.0, 0, 1.0, 1.0, 1.0, 0.0, 0.0, 0.0, 0, 1.0, 0.0)], 'si_materials': [(175, 3274, 0, 0, 0), (217, 3274, 0, 0, 0)]},
         'a10g': {'si': [(3274, 3277, 1.0, 0, 1.0, 1.0, 1.0, 0.0, 0.0, 0.0, 0, 1.0, 0.0)], 'si_materials': []},
         'x10hangar': {'si': [(3274, 3277, 1.0, 0, 1.0, 1.0, 1.0, 0.0, 0.0, 0.0, 0, 1.0, 0.0)], 'si_materials': []}},
 'command_display': {'layers': (0, 0), 'sha': '89791f33b28527a4', 'size': 17264, 'texanim': (16960, 1), 'version': 3},
 'masks': {3277: (7510, 128, 0, '748e97391a7fac9b')}}
