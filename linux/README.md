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

```sh
linux/dc-halo.sh build both
```

Use `build campaign` or `build multiplayer` for only one half. The build can be silent for up to half an hour
while it works out the bot routes of a large map.

**If the first build of both stops with "REFUSING TO BUILD", run the same command again.** Some maps are
converted before the files they read from another map exist; the second run fixes them.

The finished image is `out/halo-dce-v<version>-b<number>....cdi`.

## 6. Play it

- **GDEMU or emulator:** use this one CDI file. On a GDEMU, copy it to the SD card like any other game.
- **CD-R:** the image is too big for one disc. See [Three CD-Rs](#three-cd-rs).
- **GDI:** see [Two GDI images](#two-gdi-images).

## Three CD-Rs

Discs 1 and 2 are the campaign, disc 3 is multiplayer. Ordinary 80-minute (700 MB) CD-Rs are
enough: each disc takes about 655 MB. The CDI files look bigger, about 740 MB, because the format stores extra
bytes with each sector. If a later version outgrows them, the build warns that the disc is past 80 minutes.

1. Finish step 5 with `build both` first. The discs are split from its files.
2. Move the multiplayer maps out of the single image's folder:

   ```sh
   mkdir -p build/old-maps
   mv assets_build/disc/{beavercreek,bloodgulch,boardingaction,carousel,chillout,damnation,hangemhigh,longest,prisoner,putput,ratrace,sidewinder,wizard} build/old-maps/
   ```

3. Switch to disc mode and build:

   ```sh
   sed -i 's/^PLAY_MODE=.*/PLAY_MODE=gdrom/' config/config.local
   linux/dc-halo.sh build both
   ```

4. Burn `out/halo-dce-disc1.cdi`, `disc2` and `disc3` with a program that burns CDI (DiscJuggler) images.

To go back to one image, set `PLAY_MODE=build` the same way.

## Two GDI images

GDI images are for a GDEMU or an emulator; they cannot be burned to CD-R. One holds the whole campaign, the
other multiplayer.

1. Make the [three CD-R images](#three-cd-rs) first, without burning them. The GDIs are packed from their files.
2. Run:

   ```sh
   linux/dc-halo.sh gdi
   ```

3. Copy the folders `out/halo-dce-gdi-campaign` and `out/halo-dce-gdi-multiplayer` to the SD card, each as its
   own game. Keep the files of a folder together.

## Build again

Get the newest version with `git pull --autostash`, then repeat step 5. The build adds a row to
`docs/BUILDS.md`; `--autostash` keeps it.

Old three-disc files are never overwritten. Move them away first:

```sh
old=build/old-$(date +%F-%H%M)
mkdir -p "$old"
mv out/halo-dce-disc* assets_build/discs "$old"/
```

Before another `gdi`, move the `out/halo-dce-gdi-*` folders away the same way. Before another
`build multiplayer`, move `assets_build/disc_mp` away.

## If it stops

| Message | What to do |
|---|---|
| `podman or docker is needed` | Do step 1. |
| `build tools missing` | Do step 3. |
| `no discs set` | Do step 4. |
| `REFUSING TO BUILD` on the first build of both | Run the same command again. |
| `already exists` | Move the named file or folder away, then build again. |
| `run a build of both with PLAY_MODE=gdrom first` | Make the three CD-R images first. |
| `assets_build/disc/a10/map.bin is not there` | Make the single image first (step 5), then the three discs. |
| `a build is already running` | Wait for it, or stop it with `podman stop` and the container name shown. |
| A complaint about uncommitted changes | You edited files under `src`, `mk`, `tools` or `import`. Commit or undo the edits. |

## For developers

- `build` runs the project's own launcher (`launcher/launcher.py build`) with the same steps and checks as on
  Windows. The container replaces only MSYS2 and Windows PowerShell.
- `linux/dc-halo.sh shell` opens a shell in the container; `shell COMMAND` runs one command.
- `JOBS=8 linux/dc-halo.sh build` limits the compile jobs. `BAKE_RESERVE_THREADS` in `config/config.local`
  sets how many threads the asset conversion leaves free.
- `DC_OUT` in `config/config.local` puts the images in another folder.
