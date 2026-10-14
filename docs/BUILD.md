# Build

Needs: Python 3, MSYS2 (make, git), KallistiOS + sh-elf toolchain built, Demul (or real DC).

1. Build toolchain: KallistiOS `utils/dc-chain` (see KOS README), then build KOS (`make` in KOS root
   after sourcing `environ.sh`).
2. `python launcher/launcher.py setup` then `doctor`.
3. `python launcher/launcher.py build`.

All paths live in `config/config.local` or env vars (KOS_BASE, KOS_CC_BASE, HALO_XISO, DC_EMU,
DC_BIOS_DIR, DC_OUT). Never commit that file.

Note: Makefile uses `kos-cc`; source KOS `environ.sh` in the same shell first (sets KOS_CC_BASE etc.).
