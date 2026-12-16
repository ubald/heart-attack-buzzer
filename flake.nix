{
  description = "Heart attack buzzer: ESP32-C6 firmware toolchain (ESP-IDF 6.0.3 and esp-homekit-sdk)";

  inputs = {
    # Provides esp-idf-full, the ESP-IDF tool derivations and their Python environment.
    # Pinned to PR #136 (open upstream): its Python packages are the IDF 6 generation
    # (esptool 5.4, idf-component-manager 3.1, esp-idf-kconfig 3.12). master still has IDF 5.x packages.
    nixpkgs-esp-dev.url = "github:mirrexagon/nixpkgs-esp-dev/8d6ce838f5b27a53f353b0cd0ec7b142afb5048e";
    nixpkgs.follows = "nixpkgs-esp-dev/nixpkgs";

    esp-homekit-sdk = {
      url = "github:espressif/esp-homekit-sdk";
      flake = false;
    };
  };

  outputs =
    {
      self,
      nixpkgs,
      nixpkgs-esp-dev,
      esp-homekit-sdk,
    }:
    let
      systems = [ "x86_64-linux" ];
      forAllSystems = nixpkgs.lib.genAttrs systems;

      idfVersion = "v6.0.3";
    in
    {
      devShells = forAllSystems (
        system:
        let
          pkgs = import nixpkgs {
            inherit system;
            overlays = [ nixpkgs-esp-dev.overlays.default ];
            # esptool depends on ecdsa, which nixpkgs marks insecure.
            # See https://github.com/mirrexagon/nixpkgs-esp-dev/issues/109
            config.permittedInsecurePackages = [ "python3.13-ecdsa-0.19.1" ];
          };

          esp-idf = pkgs.esp-idf-full.override {
            rev = idfVersion;
            sha256 = "sha256-EPfmoivXCiEs3acc8ClJujCDtlePoG7kIj/mXmZtN24=";
            # Only the ESP32-C6 (RISC-V) tools. The GDB builds in the overlay's default
            # list fail to link libpython 3.14, so they are left out for now.
            toolsToInclude = [
              "riscv32-esp-elf"
              "openocd-esp32"
              "esp-rom-elfs"
            ];
          };
        in
        {
          default = pkgs.mkShell {
            name = "heart-attack-buzzer";

            buildInputs = [
              esp-idf
              pkgs.usbutils
            ];

            # The root CMakeLists.txt reads this in place of a checkout under extlib/.
            HOMEKIT_PATH = "${esp-homekit-sdk}";
          };
        }
      );
    };
}
