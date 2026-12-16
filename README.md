# godot-reloaded

Godot in double precision, built with our own engine modules and the fixes Godot has not released
yet, and published as releases other projects fetch instead of building the engine themselves.

| | |
|---|---|
| `GODOT_VERSION` | the Godot built: `<version>-stable` |
| `modules/` | engine modules, copied in among Godot's own - a class of our own lives here |
| `patches/` | changes a module cannot make, applied in name order ([patches/README.md](patches/README.md)) |
| `flake.nix` | the toolchains, one shell per platform |
| `Makefile` | clones Godot, applies the patches and builds each file in its platform's shell |

## Releases

Every commit on `main` that changes the build is the release `<version>-<commit>` - `make -s
godot-build` prints it - with these files (`.github/workflows/release.yml`):

| file | export template |
|---|---|
| `godot.linuxbsd.editor.double.x86_64` | the editor |
| `godot.linuxbsd.template_{release,debug}.double.x86_64` | `linux_{release,debug}.x86_64` |
| `godot.windows.template_{release,debug}.double.x86_64.exe` | `windows_{release,debug}_x86_64.exe` |
| `android_{release,debug}.apk` | `android_{release,debug}.apk` |

The templates belong in `~/.local/share/godot/export_templates/<version>.stable.double/`.

## Toolchains

Nix brings them, and what they build carries nothing of Nix:

* Linux - Godot's buildroot SDK, GCC 15 over a glibc 2.34 sysroot: the files start on every
  distribution from glibc 2.34 on (Ubuntu 22.04, Debian 12) with the system's loader. The release
  workflow checks both
* Windows - llvm-mingw (UCRT), with its threads and C++ runtime linked in, no DLL beside the
  template; Direct3D 12 left out
* Android - the SDK and NDK Godot names, JDK 17

## Building

Needs Nix with flakes. The builds go to `~/.cache/godot-builds/build-godot-<build>` (`GODOT_BUILDS_DIR`),
one per build and machine; `make -s godot-bin` says where the files are. A build takes hours:

    make $(make -s godot-bin)/godot.linuxbsd.editor.double.x86_64

Without Nix, on the toolchains of the system - which are yours to install, as Godot's own
documentation lists them for each platform (scons and a compiler; MinGW-w64 for Windows;
`ANDROID_HOME` with the NDK Godot names and a JDK 17 for Android):

    make NIX=0 $(make -s godot-bin)/godot.linuxbsd.editor.double.x86_64

A Linux file built so needs the glibc of the system it was built on, no older - the release's are
built on the SDK's 2.34.

A working tree with changes to `GODOT_VERSION`, `patches/` or `modules/` is a build of its own
(`<version>-<commit>-dirty`), never released.

## Upgrading

Everything an upgrade changes stands in the `upgrade` block at the top of `flake.nix` - Godot's
version (read from `GODOT_VERSION`) and its source hash, the buildroot SDK, llvm-mingw, the
Android NDK, platform and build tools, the JDK - with how to get a new hash. A new Godot version
goes through every patch as well (`patches/README.md`).
