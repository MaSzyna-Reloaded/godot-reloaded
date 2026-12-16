# Working agreement

This repository is Godot as other projects build on it: the version of `flake.nix`, our modules and
our patches, and the release built from them. It knows nothing of the projects that use it - no
project, class or path of theirs is named in a module, a patch or its description; they fetch a
release by its tag and call what it adds by name.

* REQUIRED: **a module where a module can do it.** A new class, a new singleton or anything else
  that only uses Godot's public C++ API is a module of `modules/` (`config.py`, `SCsub`,
  `register_types.{h,cpp}`, `doc_classes/`). A patch only for what changes Godot's own code - the
  renderer, `RenderingServer`, `core/`
* a patch is `patches/<order>-<pull request>-<what it fixes>.patch` - a godotengine/godot pull
  request as its `gh pr diff` - or `<order>-local-<what it fixes>.patch`; one on another comes
  after it. Every patch has its entry in `patches/README.md`: what it changes, and what went wrong
  without it
* a patch goes when the Godot version it is merged into is the one built; bumping the version
  goes through every patch
* a module and a patch keep Godot's own code style and licence header
* the toolchains stay the ones Godot's own builds use, pinned in `flake.nix` with their hashes. A
  Linux file never needs a glibc newer than 2.34 or a loader other than the system's - the release
  workflow fails on either
* the release's tag is `make -s godot-build`, `<version>-<commit>`; a release is never edited by
  hand, a rerun of the workflow replaces its files
* never add `Co-Authored-By: Claude ...` or any other AI attribution to a commit or a pull request
