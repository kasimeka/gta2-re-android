{
  description = "GTA2 RE Android native ARM64 build environment";

  inputs.nixpkgs.url = "https://channels.nixos.org/nixpkgs-unstable/nixexprs.tar.zst";

  outputs = {nixpkgs, ...}: let
    systems = [
      "aarch64-darwin"
      "x86_64-darwin"
      "aarch64-linux"
      "x86_64-linux"
    ];
    forAllSystems = f: nixpkgs.lib.genAttrs systems (system: f system);
  in {
    devShells = forAllSystems (
      system: let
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
          platformVersions = ["37"];
          buildToolsVersions = ["36.0.0"];
          cmakeVersions = ["3.22.1"];
          includeNDK = true;
          ndkVersion = "29.0.14206865";
          includeEmulator = false;
          includeSystemImages = false;
        };

        sdk = android.androidsdk;
        sdkRoot = "${sdk}/libexec/android-sdk";
      in {
        default = pkgs.mkShell {
          name = "gta2-android";

          packages = [
            jdk
            sdk
            pkgs.gradle_9
            pkgs.ninja
            pkgs.git
            # Dead-code checks: cppcheck (unusedFunction over port/ + build/src), detekt (Kotlin Unused* rules)
            pkgs.cppcheck
            pkgs.detekt
          ];

          JAVA_HOME = "${jdk}";
          ANDROID_HOME = sdkRoot;
          ANDROID_SDK_ROOT = sdkRoot;
          ANDROID_NDK_ROOT = "${sdkRoot}/ndk/29.0.14206865";

          shellHook = ''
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
