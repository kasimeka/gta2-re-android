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
            platformVersions = [ "37" ];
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
              # The scripts and the NDK's simpleperf scripts; perfetto for heap and trace profiles
              pkgs.python3
              pkgs.perfetto
            ];

            JAVA_HOME = "${jdk}";
            ANDROID_HOME = sdkRoot;
            ANDROID_SDK_ROOT = sdkRoot;
            ANDROID_NDK_ROOT = ndkRoot;

            shellHook = ''
              # Profiling tools from the NDK: simpleperf and its scripts, llvm-symbolizer, llvm-readelf. Appended, so
              # the NDK's clang and ld never shadow the shell's own.
              export PATH="$PATH:${ndkRoot}/simpleperf/bin/${ndkHost}/x86_64:${ndkRoot}/simpleperf:${ndkBin}"

              if [ ! -f local.properties ]; then
                printf 'sdk.dir=%s\n' "$ANDROID_HOME" > local.properties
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
