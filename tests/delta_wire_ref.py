"""Chupathingy's legacy game-protocol wire, as numbers: the oracle tests/test_delta_wire.py compares our session codec with.

Source (Chupathingy, not OpenCE; networking follows Chupathingy only, AGENTS.md), pin 93e5a61c7920863f4c1eec86854f3c5366bec63f, read with `gh` (the
source is not cloned or copied here, only these facts):
  - message numbers and in-memory struct sizes: port/linux/network_format.txt ("enum _message_*", "size message_*");
  - wire bytes of each message: source/networking/network_messages.c, the packet field table (shorts x2, longs x4, bytes / raw x1, `pad` fields are NOT on the wire:
    "an accepted packet is 8 in memory, 6 on the wire");
  - settings fragment: HALO_PORT_NETWORK_GAME_SETTINGS_FRAGMENT_SIZE 0xE00 (port/linux/include/halo_port_limits.h);
  - join request base 0x70, the tail and the settings record by version: port/linux/game/network_rules.h:401-406, :473-475 and network_rules.c:575-633
    (network_rules_layout_built_in), network_rules_join_request_tail (:1142-1155; the version word is big endian, "the packet codec's order").
A frame is: u16 big endian (length << 4 | 12), 1, payload, kind; length counts all of it, so a payload is length - 4.
"""

SETTINGS_FRAGMENT = 0xE00

# kind -> (name, payload bytes on the wire, struct bytes in memory)
MESSAGES = {
    4: ("server_machine_accepted", 6, 8),
    5: ("server_machine_rejected", 2, 2),
    6: ("server_game_settings_update", 6 + SETTINGS_FRAGMENT, 8 + SETTINGS_FRAGMENT),
    7: ("server_pregame_countdown", 2, 2),
    8: ("server_begin_game", 2, 4),
    9: ("server_graceful_game_exit_pregame", 4, 4),
    10: ("server_pregame_keep_alive", 4, 4),
    11: ("server_postgame_keep_alive", 2, 2),
    12: ("client_join_game_request", 0x70, 0x70),
    13: ("client_add_player_request_pregame", 32, 0x20),
    14: ("client_remove_player_request_pregame", 32, 0x20),
    15: ("client_settings_request", 65, 0x44),
    16: ("client_player_settings_request", 32, 0x20),
    17: ("client_game_start_request", 2, 0x02),
    18: ("client_graceful_game_exit_pregame", 4, 0x04),
    19: ("client_map_is_precached_pregame", 256, 0x100),
    21: ("server_add_player_ingame", 32, 0x20),
    22: ("server_remove_player_ingame", 36, 0x24),
    23: ("server_game_over", 4, 0x04),
    24: ("client_loaded", 4, 0x04),
    30: ("server_switch_to_pregame", 4, 0x04),
    31: ("server_graceful_game_exit_postgame", 4, 0x04),
}

# the countdown events of packet 17 (network_server_message_handler.c:362-367, :3036-3050): a player_joined (1) request is taken from any machine
START_EVENT_FASTER = 1

# network version -> (settings record bytes, join request tail bytes, tail offset of the big-endian version word or None)
# built in by network_rules_layout_built_in: < 35: 13,120 and no tail; 35..39: 13,136, none; 40, 41: 13,136 and 234 zero bytes; 42..44: 13,200, 236 bytes, word at 234.
LAYOUTS = {
    32: (13120, 0, None),
    41: (13136, 234, None),
    43: (13200, 236, 234),
    44: (13200, 236, 234),
}
# our "42" is the DCE fork's label: the 41 admission layout (opence_session.h), not Chupathingy's 42
OUR_DCE_42 = (13136, 234, None)

# what each of our requests must be (kind, payload bytes): the clients' side of MESSAGES
REQUESTS = {"settings": 15, "player": 13, "precache": 19, "start": 17, "loaded": 24, "exit": 18}

# the settings record's fields (struct network_game, network_game_layout.h; the offset asserts at network_client_message_handler.c:1107-1121, record 13,120 B on the wire):
# cooperative_flags 0x10C (bits 0 and 1 only: no player collisions, no ally damage, network_game_manager.h), minimum_players 0x10D, maximum_players 0x10E, maximum_teams 0x10F,
# difficulty 0x110, machine_count 0x112, machines 0x114 (0x44 each, 128), player_count 0x114 + 128 * 0x44, then 32-byte players; the 13,080th byte follows the last player
# (the short at 13,078 and then random_seed, games played, the options, the local data). Our map_rules block starts 32 bytes into the record (the name is 16 wide chars).
MAP_RULES_AT = 32
RECORD_COOPERATIVE_FLAGS = 0x10C
RECORD_MINIMUM_PLAYERS = 0x10D
RECORD_MAXIMUM_PLAYERS = 0x10E
RECORD_MACHINE_COUNT = 0x112
RECORD_MACHINES = 0x114
RECORD_PLAYER_COUNT = RECORD_MACHINES + 128 * 0x44
RECORD_PLAYERS = RECORD_PLAYER_COUNT + 2
RECORD_ENDING = RECORD_PLAYERS + 128 * 0x20 + 2
COOPERATIVE_FLAG_BITS = (0, 1)   # nothing else is defined; a byte of 4 is not a Chupathingy value
