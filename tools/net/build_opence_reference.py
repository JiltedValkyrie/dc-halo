"""Build a small oracle from a pinned OpenCE checkout; no game build or assets.

Uses the upstream encoder, decoder, packet tables and header routines unchanged.
Only cseries logging/allocation/assertion services are supplied by a host shim.
Requires a Clang-compatible compiler and a runnable 32-bit host target (Windows
Zig/Clang tested). This opt-in reference is independent of the Python codec.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess

from tools.net.opence_discovery import OPENCE_REVISION

ROOT = Path(__file__).resolve().parents[2]
UNITS = [
    "source/memory/byte_swapping.c", "source/memory/data_encoding.c",
    "source/memory/data_packets.c", "source/memory/data_packet_groups.c",
    "source/bungie_net/common/message_header.c",
    "source/networking/network_messages.c",
]
HEADERS = [
    "source/memory/byte_swapping.h", "source/memory/data_encoding.h",
    "source/memory/data_packets.h", "source/memory/data_packet_groups.h",
    "source/bungie_net/common/message_header.h",
    "source/networking/network_messages.h",
    "port/linux/include/halo_port_limits.h",
    "port/linux/include/halo_port_capacity.h",
]
LAYOUT_SOURCES = [
    "source/networking/network_client_manager.c",
    "source/networking/network_server_message_handler.c",
    "source/networking/network_game_manager.h",
]

SHIM = r"""#ifndef DCE_OPENCE_REFERENCE_CSERIES
#define DCE_OPENCE_REFERENCE_CSERIES
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <ctype.h>
#include <wchar.h>
#include "halo_port_limits.h"
typedef unsigned char byte;
typedef unsigned char boolean;
typedef unsigned short word;
#define TRUE 1
#define FALSE 0
#define NONE (-1)
#define UNSIGNED_CHAR_MAX 255
#define UNSIGNED_SHORT_MAX 65535
#define NUMBEROF(a) (sizeof(a) / sizeof((a)[0]))
#define csmemcpy memcpy
#define csmemset memset
#define csstrcpy strcpy
#define csstrncpy strncpy
#define system_exit exit
#define debug_malloc(size, clear, file, line) malloc(size)
#define display_assert(message, file, line, fatal) do { \
    fprintf(stderr, "reference assert %s:%d: %s\n", file, line, message ? message : ""); \
    abort(); } while (0)
#define match_assert(file, line, condition) do { if (!(condition)) \
    display_assert(#condition, file, line, 1); } while (0)
#define match_vassert(file, line, condition, message) match_assert(file, line, condition)
extern char temporary[4096];
char *csprintf(char *out, const char *format, ...);
void error(long level, const char *format, ...);
#endif
"""


def _struct(source: str, name: str) -> str:
    # These source declarations have no nested structs. Fail instead of guessing
    # if the pinned source/layout changes or the declaration becomes ambiguous.
    found = re.findall(r"(?m)^struct " + re.escape(name) + r"\s*\{[^{}]*\};", source)
    if len(found) != 1:
        raise ValueError(f"expected one upstream struct {name}")
    return found[0]


def build_reference(source: Path, cc: str, output: Path) -> Path:
    source = source.resolve()
    output = output.resolve()
    if output == source or source in output.parents:
        raise ValueError("reference output must be outside the upstream checkout")
    output.mkdir(parents=True, exist_ok=True)
    snapshot = output / "pinned_source"
    digests = {}
    texts = {}
    for name in UNITS + HEADERS + LAYOUT_SOURCES:
        # Read the exact git object, not possibly edited working files. The
        # ownership exception is scoped to this read-only invocation and root.
        data = subprocess.run(
            ["git", "-c", f"safe.directory={source.as_posix()}", "-C", str(source),
             "show", f"{OPENCE_REVISION}:{name}"],
            check=True, capture_output=True, timeout=30).stdout
        target = snapshot / name
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(data)
        digests[name] = hashlib.sha256(data).hexdigest()
        texts[name] = data.decode("utf-8")
    shim = output / "shim"
    (shim / "cseries").mkdir(parents=True, exist_ok=True)
    (shim / "cseries.h").write_text(SHIM, encoding="utf-8")
    for name in ("cseries.h", "errors.h"):
        (shim / "cseries" / name).write_text('#include "../cseries.h"\n', encoding="utf-8")
    manager = texts[LAYOUT_SOURCES[0]]
    server = texts[LAYOUT_SOURCES[1]]
    layouts = ["#define TRANSPORT_NONCE_LENGTH 8", "#define NETWORK_GAME_NAME_LENGTH 16"]
    layouts += [_struct(manager, n) for n in ("transport_key_id", "transport_key", "transport_xnaddr")]
    layouts += [_struct(texts[LAYOUT_SOURCES[2]], "network_game_map")]
    layouts += [_struct(manager, "message_server_game_advertise")]
    layouts += [_struct(server, "message_client_broadcast_game_search")]
    (shim / "generated_layout.h").write_text("\n".join(layouts), encoding="utf-8")
    executable = output / ("opence_reference.exe" if os.name == "nt" else "opence_reference")
    command = [cc, "-std=gnu11", "-O1", "-m32", "-fshort-wchar", "-fms-extensions",
               "-include", str(shim / "cseries.h")]
    if os.name == "nt":
        # Zig's driver needs a full target: -m32 alone leaves its linker at x64.
        command += ["-target", "x86-windows-gnu"]
    for include in (shim, snapshot / "source", snapshot / "source/memory",
                    snapshot / "source/bungie_net/common", snapshot / "port/linux/include"):
        command += ["-I", str(include)]
    command += [str(snapshot / name) for name in UNITS]
    command += [str(ROOT / "tools/net/opence_reference.c"), "-o", str(executable)]
    subprocess.run(command, check=True, timeout=180)
    (output / "source-manifest.json").write_text(json.dumps({
        "revision": OPENCE_REVISION, "sha256": digests,
        "evidence": "compiled_upstream_codec_only_not_game_host",
    }, indent=2) + "\n", encoding="utf-8")
    return executable


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path, required=True)
    parser.add_argument("--cc", default=os.environ.get("CC", "clang"))
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    print(build_reference(args.source, args.cc, args.output))


if __name__ == "__main__":
    main()
