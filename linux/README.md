# Build on Linux

This makes a Dreamcast disc image of the game from your own Xbox discs. Everything runs in a container, so
nothing is installed on your system except git and podman. No Wine, no root.

You need:

- **Your own Xbox discs as image files:** Halo: Combat Evolved and Halo 2. The Halo 2 Multiplayer Map Pack is
  optional. XISO files, full disc dumps and extracted folders all work.
- **About 20 GB of free disk space**, plus the disc files (up to 7.3 GB each).
- **Time.** The first build of campaign and multiplayer took about 75 minutes on an 8-core PC with 32 GB of
  RAM, after the tools were built. Later builds reuse the converted files and take minutes.

## 1. Install git and podman

| System | Command |
|---|---|
| Fedora | `sudo dnf install git podman` |
| Debian, Ubuntu | `sudo apt install git podman` |
| Arch | `sudo pacman -S git podman` |

Docker works in place of podman.

## 2. Download the project

Use a folder with no spaces in its path. Run every later command from inside `dc-halo`.

```sh
git clone https://github.com/JiltedValkyrie/dc-halo
cd dc-halo
```

## 3. Build the tools (once)

```sh
linux/dc-halo.sh tools
```

This downloads the sources and compiles the Dreamcast compiler. It ends with "Build tools ready." If it stops
before that, run it again: it skips what is already done.

## 4. Point it at your discs (once)

```sh
mkdir -p linux/iso
```

Copy your disc files into `linux/iso/` (git ignores it), then give their names, Halo first:

```sh
linux/dc-halo.sh discs linux/iso/halo-ce.iso linux/iso/halo-2.iso
```

With the Map Pack, add its file as a third name.

## 5. Build

Pick what you want to play on and run that one command:

| For | Command | Result, in `out/` |
|---|---|---|
| **GDEMU or emulator** | `linux/dc-halo.sh build both` | One CDI with everything |
| **CD-R** | `linux/dc-halo.sh cdi` | Three CDIs: `halo-dce-disc1`, `disc2` (campaign) and `disc3` (multiplayer) |
| **GDI** (GDEMU or emulator) | `linux/dc-halo.sh gdi` | Two folders: `halo-dce-gdi-campaign` and `halo-dce-gdi-multiplayer` |

The build can be silent for up to half an hour while it works out the bot routes of a large map. The first one
may announce that it is building again; that is normal.

**One CDI:** copy it to the GDEMU's SD card like any other game, or open it in the emulator.

**Three CDIs:** burn each to an ordinary 80-minute (700 MB) CD-R with a program that burns CDI (DiscJuggler)
images. Each disc takes about 655 MB; the files look bigger because the format stores extra bytes with each
sector. The campaign-only CDI beside them is made along the way; you do not need it.

**Two GDIs:** copy each folder to the SD card as its own game, and keep its files together. A GDI cannot be burned
to a CD-R. The three CDIs are made along the way.

## Build again

```sh
git pull
```

Then run the same command from step 5. Older images are not deleted: they move to dated `old-` folders in
`out/` and `build/`. Delete those yourself when you no longer need them.

## If it stops

| Message | What to do |
|---|---|
| `podman or docker is needed` | Do step 1. |
| `build tools missing` | Do step 3. |
| `no discs set` | Do step 4. |
| `a build is already running` | Wait for it, or stop it with `podman stop` and the container name shown. |
| A complaint about uncommitted changes | You edited files under `src`, `mk`, `tools` or `import`. Commit or undo the edits. |

## For developers

- The log of the last build is `build/linux-build.log`. The list of images made here is `out/builds.md`: the
  script moves the rows there from `docs/BUILDS.md`, where they would block the next build.
- `build campaign` or `build multiplayer` makes one image of only that half.
- `build` runs the project's own launcher (`launcher/launcher.py build`) with the same steps and checks as on
  Windows. The container replaces only MSYS2 and Windows PowerShell.
- `linux/dc-halo.sh shell` opens a shell in the container; `shell COMMAND` runs one command.
- `JOBS=8` before a command limits the compile jobs. `BAKE_RESERVE_THREADS` in `config/config.local`
  sets how many threads the asset conversion leaves free.
- `DC_OUT` in `config/config.local` puts the images in another folder.
