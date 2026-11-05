# Source notices

No emulator binaries, BIOS, game assets, credentials or private endpoints included.

- Flycast source: flyinghead and upstream contributors. Headers retain GNU GPL version2 or later; license text in LICENSE-GPL-2.0.txt. Baseline patch preserves original notices.
- WASM/DRC foundation and build script: nasomers/flycast-wasm, pinned in pins.json; upstream repository includes GPL version2 text. Four rec-wasm source files fetched from that pinned source, with original contents/notices retained.
- EJS RetroArch frontend: EmulatorJS/RetroArch contributors; separate pinned source carries GPL version3, copied here as LICENSE-EJS-GPL-3.0.txt. No frontend object or binary included.
- New BrowserEthernetService, bounded queue, adapter and tests: GNU GPL version2 or later. Original upstream notices must remain when applying patches.

build-network.sh adapts upstream build-prod.sh: bounded parallelism, isolated cache requirement, corrected archive member stripping, and libzip/miniupnpc/libelf closure. gl_override-fixed.js retains the existing SDK extension-enumeration correction. These are source/build inputs, not a claim that third-party core issues are resolved.
