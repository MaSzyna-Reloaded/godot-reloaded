{
  description = "Godot in double precision, with godot-reloaded's modules and patches";

  inputs.nixpkgs.url = "github:NixOS/nixpkgs/nixos-unstable";

  # The toolchains are the ones Godot's own builds use, taken as they are released and only made to
  # run here (autoPatchelf on their host programs): what they build carries nothing of Nix - a
  # Linux file asks for /lib64/ld-linux-x86-64.so.2 and the glibc of the SDK's sysroot, a Windows
  # file only the DLLs of Windows itself. The shells give each platform's build its toolchain; the
  # Makefile clones Godot, applies the patches and runs scons in them
  outputs = { self, nixpkgs }:
    let
      system = "x86_64-linux";
      pkgs = import nixpkgs {
        inherit system;
        config = {
          allowUnfree = true;
          android_sdk.accept_license = true;
        };
      };
      inherit (pkgs) lib;

      # Everything an upgrade changes. A url or a version changed is a hash to update:
      # nix-prefetch-url <url>, then nix hash convert --hash-algo sha256 --to sri <hash>
      upgrade = {
        godot = {
          # GODOT_VERSION, which the Makefile reads too; the editor's source is its -stable tag
          version = lib.fileContents ./GODOT_VERSION;
          # GODOT_VERSION-stable's source, as nixpkgs' Godot fetches it (the editor)
          sourceHash = "sha256-viywZNaJI+e6zjv4sKsLZXt7EL8oABRjkWLS3yJMt6I=";
          # nixpkgs' Godot the editor is overridden from - the newest nixpkgs has
          nixpkgsPackage = pkgs.godot_4_7;
        };

        # Godot's buildroot SDK, the release godotengine/build-containers' Dockerfile.linux takes
        linuxSdk = rec {
          version = "2026.05.x-1";
          url = "https://github.com/godotengine/buildroot/releases/download/godot-${version}/x86_64-godot-linux-gnu_sdk-buildroot.tar.bz2";
          hash = "sha256-ns3mH31QD/vYz/3e8xSaAZhIAsAzyhmTXSXigpPzS7g=";
        };

        # llvm-mingw, the release godotengine/build-containers' Dockerfile.windows takes
        llvmMingw = rec {
          version = "20260616";
          url = "https://github.com/mstorsjo/llvm-mingw/releases/download/${version}/llvm-mingw-${version}-ucrt-ubuntu-22.04-x86_64.tar.xz";
          hash = "sha256-U0uS4GeyKmtEQfSK6SQKM0GxeCXQTVd+qwz4XES03to=";
        };

        # What Godot names: platform/android/detect.py (get_ndk_version()),
        # platform/android/java/app/config.gradle (compileSdk, buildTools) - and the build tools of
        # its Android Gradle plugin's own default, which a module naming none (dataLib) takes; the
        # SDK is read-only, so gradle cannot install them itself
        android = {
          ndkVersion = "29.0.14206865";
          platformVersion = "36";
          buildToolsVersions = [ "36.1.0" "35.0.0" ];
          jdk = pkgs.jdk17;
        };
      };

      # A released toolchain whose host programs are made to run on Nix; the files it builds for
      # its target are left as they came. relocate is the toolchain's own script rewriting the
      # paths it was built at, if it has one; ignoreMissing, libraries the toolchain does not bring
      # for host files no build of Godot runs
      prebuiltToolchain = { pname, version, url, hash, hostDirs, relocate ? null, libs ? [ ], ignoreMissing ? [ ] }:
        pkgs.stdenv.mkDerivation {
          inherit pname version;
          src = pkgs.fetchurl { inherit url hash; };
          nativeBuildInputs = [ pkgs.autoPatchelfHook ];
          buildInputs = [ pkgs.zlib pkgs.stdenv.cc.cc.lib ] ++ libs;
          dontConfigure = true;
          dontBuild = true;
          dontStrip = true;
          dontPatchELF = true;
          dontAutoPatchelf = true;
          autoPatchelfIgnoreMissingDeps = ignoreMissing;
          # a sysroot's etc/ links to files of a running system (resolv.conf, fontconfig's
          # conf.avail, systemd's) that no build reads
          dontCheckForBrokenSymlinks = true;
          installPhase = ''
            runHook preInstall
            mkdir -p $out
            cp -a . $out
            ${pkgs.lib.optionalString (relocate != null) "$out/${relocate}"}
            runHook postInstall
          '';
          postFixup = ''
            addAutoPatchelfSearchPath $out/lib
            autoPatchelf ${pkgs.lib.concatMapStringsSep " " (dir: "$out/${dir}") hostDirs}
          '';
        };

      # Godot's buildroot SDK: GCC 15 over a sysroot of glibc 2.34, so a Linux file starts on
      # every distribution from Ubuntu 22.04 and Debian 12 on - the SDK of Godot's official Linux
      # builds (godotengine/build-containers, Dockerfile.linux). It brings its own python and
      # scons as well. Its x86_64-godot-linux-gnu/lib64 and sysroot are the target's, never patched
      linuxSdk = prebuiltToolchain {
        pname = "godot-buildroot-sdk";
        inherit (upgrade.linuxSdk) version url hash;
        hostDirs = [ "bin" "libexec" "lib" "x86_64-godot-linux-gnu/bin" ];
        relocate = "relocate-sdk.sh";
        # libmount's (util-linux) and PyYAML's C extension, which the SDK brings without them
        ignoreMissing = [ "libblkid.so.1" "libyaml-0.so.2" ];
      };

      # llvm-mingw, as Godot's build containers pin it (Dockerfile.windows): its winpthreads and
      # C++ runtime link statically. nixpkgs' own MinGW threads by mcfgthread, whose DLL a
      # template would need beside it
      llvmMingw = prebuiltToolchain {
        pname = "llvm-mingw";
        inherit (upgrade.llvmMingw) version url hash;
        hostDirs = [ "bin" "lib" ];
        libs = [ pkgs.zstd ];
        # liblldb's, the debugger's, which no build runs
        ignoreMissing = [ "libpanel.so.6" "libncurses.so.6" "libtinfo.so.6" "libform.so.6" "libxml2.so.2" "liblzma.so.5" ];
      };

      # the NDK and SDK Godot names
      android = pkgs.androidenv.composeAndroidPackages {
        platformVersions = [ upgrade.android.platformVersion ];
        buildToolsVersions = upgrade.android.buildToolsVersions;
        includeNDK = true;
        ndkVersions = [ upgrade.android.ndkVersion ];
      };

      # scons for the shells without the SDK's. Godot 4.8 compresses generated headers with zstd:
      # Python 3.14's compression.zstd, which nixpkgs' scons runs on
      inherit (pkgs) scons;
      # The patches in name order, as the Makefile applies them
      godotPatches = map (name: ./patches + "/${name}")
        (builtins.filter (lib.hasSuffix ".patch") (builtins.attrNames (builtins.readDir ./patches)));

      # The editor for NixOS: nixpkgs' Godot, in double precision, with the modules and the
      # patches - linked against Nix's glibc, so it runs on NixOS only; the release's files are
      # the ones that run everywhere
      editor = (upgrade.godot.nixpkgsPackage.override {
        withPrecision = "double";
        version = "${upgrade.godot.version}-stable";
        hash = upgrade.godot.sourceHash;
      }).overrideAttrs (old: {
        sconsFlags = old.sconsFlags ++ [ "lto=none" ];
        patches = (old.patches or [ ]) ++ godotPatches;
        # among Godot's own modules, as the Makefile puts them: scons builds a module of
        # custom_modules where it stands, and the store is read-only
        postPatch = (old.postPatch or "") + ''
          cp -R ${./modules}/. modules/
          chmod -R u+w modules
        '';
      });
    in
    {
      packages.${system} = {
        inherit linuxSdk llvmMingw editor;
        default = editor;
      };

      devShells.${system} = {
        # scons takes gcc, g++ and gcc-ar from the PATH: the SDK's, as no other compiler is in the
        # shell (mkShellNoCC)
        linux = pkgs.mkShellNoCC {
          packages = [ linuxSdk pkgs.ccache ];
        };

        windows = pkgs.mkShellNoCC {
          packages = [ llvmMingw scons pkgs.ccache ];
          shellHook = ''
            export MINGW_PREFIX=${llvmMingw}
          '';
        };

        android = pkgs.mkShellNoCC {
          packages = [ scons upgrade.android.jdk pkgs.ccache ];
          shellHook = ''
            export ANDROID_HOME=${android.androidsdk}/libexec/android-sdk
            export ANDROID_SDK_ROOT=$ANDROID_HOME
            export JAVA_HOME=${upgrade.android.jdk.home}
          '';
        };
      };
    };
}
