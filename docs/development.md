# Build and release

GarageBook is C++11 without exceptions, on the [NBT App SDK](https://github.com/NBTFoundry/sdk). It is a module that NBT Manager's `nbt-runner` loads.

| Folder | What is in it |
| --- | --- |
| `src/core` | The book: dates, distances, records, due rules, file format. No screen, disk or clock |
| `src/store` | Saving, loading and repair |
| `src/ui` | What each page shows and does, and the drawing |
| `src/app`, `src/main.cpp` | The program: car data, phone page, main loop |
| `tests`, `tools` | Tests, screenshots, icon and notices |

## Build

Put the SDK next to this repository, at the commit in `release/sdk.ref`, with its submodules. On Ubuntu 24.04:

```sh
sudo apt-get install g++ make python3 libx11-dev libegl-dev libgles-dev xvfb libegl-mesa0 libgl1-mesa-dri
git clone https://github.com/NBTFoundry/sdk ../sdk
git -C ../sdk checkout "$(cat release/sdk.ref)"
git -C ../sdk submodule update --init --recursive

make test                  # everything that runs on a desktop
make test-asan             # the same under AddressSanitizer and UBSan
make gallery               # the screens as pictures in build/gallery
make bench                 # times with a full book

make -C ../sdk toolchain   # once
make module                # build/nbt-garagebook.so, NBT Evo
make module QNX_CPU=x86    # build-x86/nbt-garagebook.so, original NBT
```

After a change of the SDK or toolchain, run `make notice`. `make format` needs clang-format.

## Package for your car

NBT Manager installs only packages signed with a key your car trusts. With NBT Manager's repository next to this one and your own key:

```sh
make module package APP_KEY=/path/to/your.key APP_SEQ=1
make module package APP_KEY=/path/to/your.key APP_SEQ=1 QNX_CPU=x86
```

Raise `APP_SEQ` with every package you install. Keep the key out of the repository. How a car comes to trust a key is in NBT Manager's documentation. NBT Manager updates an app only with the key that first installed it.

The package test in `make test` signs with a throwaway key and runs NBT Manager's `nbt-verify`. It is skipped when `../manager/build/nbt-verify` has not been built.

## Release

A release and the catalog submission are the owner's decision. Nothing here publishes on its own.

1. Go through the [test in a parked car](testing.md#test-in-a-parked-car) on each head unit the release names.
2. Set `release/version`, `CHANGELOG.md` and `release/notes/X.Y.Z.md`. Update what `README.md` and `release/package.args` say was tested in a car.
3. With CI green on `main`, open a pull request to [NBTFoundry's community catalog](https://github.com/NBTFoundry/community-apps) that adds `apps/garagebook.json`:

```json
{
  "repository": "anonpug/GarageBook",
  "commit": "<the 40-digit commit to build>",
  "version": "X.Y.Z",
  "sdk": "f93319135e340ff1a8c87157e8248744d8872c95",
  "build": "make -j\"$(nproc)\" module BUILD_DIR=build",
  "payload": "build/nbt-garagebook.so",
  "assets": "legal",
  "x86": true,
  "name": "GarageBook",
  "summary": "A service notebook: log jobs, set your own intervals, track fitted parts and see what is due next.",
  "license": "MPL-2.0",
  "category": "tool"
}
```

`"assets": "legal"` puts the license notices in the package. The catalog refuses `--assets` in `release/package.args`, so `make package` gives it on the command line.

`BUILD_DIR=build` matters for `"x86": true`: the catalog runs the same command with `QNX_CPU=x86` and expects the module at the same path. The app has not run on an original NBT yet, and the release notes say so. A catalog package has NBTFoundry's key, so it cannot update one you signed yourself, and uninstalling that one erases its book.
