.PHONY: godot-version godot-build godot-bin release-files linux-sdk llvm-mingw

# The Godot built: the version of flake.nix's upgrade.godot, its -stable tag, with the modules of
# modules/ and the patches of patches/,
# applied in name order (patches/README.md). The build - its directory, its
# release - is named after the version and this repository's commit: <version>-<commit>; a working
# tree with changes to either is a build of its own (-dirty)
GODOT_VERSION:=$(shell sed -n '/^ *godot = {/,/};/s/^ *version = "\(.*\)";/\1/p' $(CURDIR)/flake.nix)
GODOT_PATCHES:=$(sort $(wildcard $(CURDIR)/patches/*.patch))
GODOT_MODULES:=$(CURDIR)/modules
GODOT_COMMIT:=$(shell git -C $(CURDIR) rev-parse --short=8 HEAD)
GODOT_DIRTY:=$(if $(shell git -C $(CURDIR) status --porcelain -- flake.nix patches modules),-dirty)
GODOT_BUILD:=$(GODOT_VERSION)-$(GODOT_COMMIT)$(GODOT_DIRTY)

# The builds are made outside the checkout, one directory for every build of this machine, so each
# is cloned and built once; make -s godot-bin says where its files are
GODOT_BUILDS_DIR?=$(HOME)/.cache/godot-builds
GODOT_BUILD_LOCK=mkdir -p $(GODOT_BUILDS_DIR) && flock $(GODOT_BUILDS_DIR)/.build.lock
GODOT_SOURCE_DIR:=$(GODOT_BUILDS_DIR)/build-godot-$(GODOT_BUILD)
GODOT_BIN:=$(GODOT_SOURCE_DIR)/bin
JOBS?=$(shell nproc)
# Through ccache when it is there - the shells of flake.nix bring it; the source's own paths are
# hashed, so another build's directory (another commit's) hits the same cache
CCACHE?=$(if $(filter 1,$(NIX)),1,$(if $(shell command -v ccache),1,0))
CCACHE_ENV:=CCACHE_BASEDIR=$(GODOT_SOURCE_DIR) CCACHE_NOHASHDIR=1
CCACHE_SCONS:=c_compiler_launcher=ccache cpp_compiler_launcher=ccache \
    import_env_vars=HOME,CCACHE_DIR,CCACHE_BASEDIR,CCACHE_NOHASHDIR,CCACHE_MAXSIZE
GODOT_SCONS=$(if $(filter 1,$(CCACHE)),$(CCACHE_ENV)) scons precision=double production=yes -j$(JOBS) \
    $(if $(filter 1,$(CCACHE)),$(CCACHE_SCONS))

# A platform's build runs in its shell of flake.nix, which brings its toolchain. NIX=0 runs it on
# the toolchains of the system instead, which are the user's to install: Godot's own requirements
# for the platform (scons, a compiler; for Windows MinGW-w64, for Android ANDROID_HOME with the NDK
# Godot names and a JDK 17). A Linux file built so needs the system's glibc, no older
NIX?=1
NIX_FLAKE:=$(CURDIR)\#
NIX_SHELL=$(if $(filter 1,$(NIX)),nix develop $(NIX_FLAKE)$(1) --command)
# The Windows build's compiler: the shell's llvm-mingw, or without Nix Godot's own detection of a
# MinGW-w64 in the PATH (or in MINGW_PREFIX); WINDOWS_SCONS_FLAGS=use_llvm=yes for an llvm-mingw
WINDOWS_SCONS_FLAGS?=$(if $(filter 1,$(NIX)),use_llvm=yes mingw_prefix=$$MINGW_PREFIX)

# The release's files, as the release names them
RELEASE_FILES:=godot.linuxbsd.editor.double.x86_64 \
    godot.linuxbsd.template_release.double.x86_64 \
    godot.linuxbsd.template_debug.double.x86_64 \
    godot.windows.template_release.double.x86_64.exe \
    godot.windows.template_debug.double.x86_64.exe \
    android_release.apk android_debug.apk


godot-version:
	@echo $(GODOT_VERSION)


# The build, which is the tag of its release
godot-build:
	@echo $(GODOT_BUILD)


godot-bin:
	@echo $(GODOT_BIN)


release-files:
	@echo $(RELEASE_FILES)


# The toolchains alone, for a look at them: make linux-sdk; ls result
linux-sdk:
	nix build $(CURDIR)#linuxSdk

llvm-mingw:
	nix build $(CURDIR)#llvmMingw


# Patched and given the modules before it takes its name: a clone a patch failed on is not taken for
# the build's source; a build that waited for the lock finds the clone another one made. The modules
# are copied in among Godot's own: scons builds a module of custom_modules where it stands, in this
# checkout
$(GODOT_SOURCE_DIR):
	$(GODOT_BUILD_LOCK) sh -c 'test -d $@ || { rm -rf $@.tmp \
	    && git clone --depth 1 --branch $(GODOT_VERSION)-stable https://github.com/godotengine/godot.git $@.tmp \
	    $(foreach patch,$(GODOT_PATCHES),&& git -C $@.tmp apply $(patch)) \
	    && cp -R $(GODOT_MODULES)/. $@.tmp/modules/ && mv $@.tmp $@; }'


$(GODOT_BIN)/%: BUILD_LOCK=$(GODOT_BUILD_LOCK)


# The editor is linked without LTO: it is the tool games are made and exported with, and LTO's link
# of it takes most of its build; the templates keep it
$(GODOT_BIN)/godot.linuxbsd.%.double.x86_64: | $(GODOT_SOURCE_DIR)
	$(BUILD_LOCK) $(call NIX_SHELL,linux) sh -c 'cd $(GODOT_SOURCE_DIR) && $(GODOT_SCONS) platform=linuxbsd arch=x86_64 target=$* \
	    $(if $(filter editor,$*),lto=none)'


# Direct3D 12 is left out, so the template needs none of its SDK. Built with LLVM, scons names the
# file ...x86_64.llvm.exe: it takes the release's name
$(GODOT_BIN)/godot.windows.%.double.x86_64.exe: | $(GODOT_SOURCE_DIR)
	$(BUILD_LOCK) $(call NIX_SHELL,windows) sh -c 'cd $(GODOT_SOURCE_DIR) && $(GODOT_SCONS) platform=windows arch=x86_64 target=$* \
	    $(WINDOWS_SCONS_FLAGS) d3d12=no \
	    && if [ -f bin/godot.windows.$*.double.x86_64.llvm.exe ]; then mv -f bin/godot.windows.$*.double.x86_64.llvm.exe $@; fi'


# The export takes the ready APKs; scons puts the native libraries where gradle packs them from, and
# gradle packs the APK of every one that is there - one APK each, so the two build apart. Built
# without the Swappy frame pacing library, which scons refuses to build without otherwise
$(GODOT_BIN)/android_%.apk: | $(GODOT_SOURCE_DIR)
	$(BUILD_LOCK) $(call NIX_SHELL,android) sh -c 'cd $(GODOT_SOURCE_DIR) && $(GODOT_SCONS) platform=android arch=arm64 target=template_$* swappy=no \
	    && cd platform/android/java && ./gradlew generateGodotTemplates'
