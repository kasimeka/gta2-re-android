{
  description = "GTA2 RE Android native ARM64 build environment";

  inputs.nixpkgs.url = "https://channels.nixos.org/nixpkgs-unstable/nixexprs.tar.zst";

  outputs =
    { nixpkgs, ... }:
    let
      systems = [
        "aarch64-darwin"
        "x86_64-darwin"
        "aarch64-linux"
        "x86_64-linux"
      ];
      forAllSystems = f: nixpkgs.lib.genAttrs systems (system: f system);
    in
    {
      devShells = forAllSystems (
        system:
        let
          pkgs = import nixpkgs {
            inherit system;
            config.allowUnfree = true;
          };

          # Keep JDK/Android SDK/CMake/NDK versions in sync with
          # app/build.gradle.kts.
          jdk = pkgs.temurin-bin-21;

          androidEnv = pkgs.callPackage "${pkgs.path}/pkgs/development/mobile/androidenv" {
            inherit pkgs;
            licenseAccepted = true;
          };

          android = androidEnv.composeAndroidPackages {
            platformVersions = [ "37.1" ];
            buildToolsVersions = [ "36.0.0" ];
            cmakeVersions = [ "3.22.1" ];
            includeNDK = true;
            ndkVersion = "29.0.14206865";
            includeEmulator = false;
            includeSystemImages = false;
          };

          sdk = android.androidsdk;
          sdkRoot = "${sdk}/libexec/android-sdk";
          ndkRoot = "${sdkRoot}/ndk/29.0.14206865";
          # The NDK ships its host tools for x86_64 only (Rosetta on Apple silicon).
          ndkHost = if pkgs.stdenv.hostPlatform.isDarwin then "darwin" else "linux";
          ndkBin = "${ndkRoot}/toolchains/llvm/prebuilt/${ndkHost}-x86_64/bin";
          # The NDK's own clang-tidy and clang-format, the same LLVM as the compiler that builds the port. A package
          # of their own, so they come before the stdenv's clang tools on PATH.
          # Perfetto's trace processor (SQL over traces and heap profiles), a prebuilt release: nixpkgs ships only the
          # perfetto, traced and traced_probes binaries. Not pkgs.perfetto's version, as 59.2 has no Linux builds.
          traceProcessorVersion = "59.1";
          traceProcessorArtifact =
            {
              aarch64-darwin = {
                dir = "mac-arm64";
                sha256 = "1x7x938qrb9vxf2yp5c2cd3qppnfpzcl47fs5havxi6zzazfv244";
              };
              x86_64-darwin = {
                dir = "mac-amd64";
                sha256 = "0xn4pi6rmsvz5s1vb484fj7z0p1lk62p954r74y3ak148nc06f6z";
              };
              aarch64-linux = {
                dir = "linux-arm64";
                sha256 = "1l274wjsxk7agznr5wimdm3h725ai4sfykl3llxvx1qw2wv4i3m0";
              };
              x86_64-linux = {
                dir = "linux-amd64";
                sha256 = "0n34bl6vvlqhjdv03qqkaabr1d27cjvzfxm46hh9xp7l7ad14d14";
              };
            }
            .${system};
          traceProcessor = pkgs.runCommand "trace-processor-${traceProcessorVersion}" { } ''
            mkdir -p $out/bin
            install -m 755 ${
              pkgs.fetchurl {
                url = "https://commondatastorage.googleapis.com/perfetto-luci-artifacts/v${traceProcessorVersion}/${traceProcessorArtifact.dir}/trace_processor_shell";
                inherit (traceProcessorArtifact) sha256;
              }
            } $out/bin/trace_processor
          '';
          ndkClangTools = pkgs.runCommand "ndk-clang-tools" { } ''
            mkdir -p $out/bin
            ln -s ${ndkBin}/clang-tidy ${ndkBin}/clang-format $out/bin/
          '';
        in
        {
          default = pkgs.mkShell {
            name = "gta2-android";

            packages = [
              jdk
              sdk
              pkgs.gradle_9
              pkgs.ninja
              pkgs.ccache
              pkgs.git
              # Linters and formatters (README, "Checks")
              ndkClangTools
              pkgs.cppcheck
              pkgs.detekt
              pkgs.ktfmt
              pkgs.ruff
              pkgs.basedpyright
              pkgs.shellcheck
              pkgs.shfmt
              pkgs.nixfmt
              pkgs.osv-scanner
              # The scripts and the NDK's simpleperf scripts (libclang for scripts/strip_dead_code.py); perfetto for heap
              # and trace profiles
              (pkgs.python315.withPackages (ps: [ ps.libclang ]))
              pkgs.perfetto
              traceProcessor
            ];

            JAVA_HOME = "${jdk}";
            ANDROID_HOME = sdkRoot;
            ANDROID_SDK_ROOT = sdkRoot;
            ANDROID_NDK_ROOT = ndkRoot;
            # Every native build directory (one per -Pgta2.* variant, and a fresh one after a clean) compiles through
            # ccache, so an unchanged source is compiled once
            CMAKE_C_COMPILER_LAUNCHER = "ccache";
            CMAKE_CXX_COMPILER_LAUNCHER = "ccache";

            shellHook = ''
              # Paths under the checkout hash relative to it, so other checkouts and worktrees share the cache
              export CCACHE_BASEDIR="$PWD"
              # Profiling tools from the NDK: simpleperf and its scripts, llvm-symbolizer, llvm-readelf. Appended, so
              # the NDK's clang and ld never shadow the shell's own.
              export PATH="$PATH:${ndkRoot}/simpleperf/bin/${ndkHost}/x86_64:${ndkRoot}/simpleperf:${ndkBin}"

              # sdk.dir follows the shell's SDK, which moves whenever the flake's SDK packages change; the rest of
              # local.properties (signing) is kept
              if [ ! -f local.properties ]; then
                printf 'sdk.dir=%s\n' "$ANDROID_HOME" > local.properties
              elif ! grep -qxF "sdk.dir=$ANDROID_HOME" local.properties; then
                { grep -v '^sdk\.dir=' local.properties; printf 'sdk.dir=%s\n' "$ANDROID_HOME"; } > local.properties.new
                mv local.properties.new local.properties
              fi

              echo "GTA2 Android dev shell: $(java -version 2>&1 | head -n1)"
              echo "ANDROID_HOME=$ANDROID_HOME"
              echo "ANDROID_NDK_ROOT=$ANDROID_NDK_ROOT"
            '';
          };
        }
      );
    };
}
