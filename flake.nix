{
  description = "July Wayland music player";

  nixConfig = {
    extra-substituters = [ "https://july.cachix.org" ];
    extra-trusted-public-keys = [ "july.cachix.org-1:vyVGnho9QSLh7u6tSlPZsB1+/DETSjn7Omvl3jq7vVs=" ];
  };

  inputs.nixpkgs.url = "github:NixOS/nixpkgs/nixos-unstable";

  outputs = { self, nixpkgs }:
    let
      systems = [ "x86_64-linux" "aarch64-linux" ];
      forAllSystems = nixpkgs.lib.genAttrs systems;
      versionLine = nixpkgs.lib.findFirst
        (line: nixpkgs.lib.hasPrefix "project(july VERSION " line)
        ""
        (nixpkgs.lib.splitString "\n" (builtins.readFile ./CMakeLists.txt));
      version = builtins.elemAt
        (builtins.match "project\\(july VERSION ([0-9.]+) LANGUAGES C CXX\\).*" versionLine)
        0;
    in
    {
      packages = forAllSystems (system:
        let
          pkgs = import nixpkgs { inherit system; };
          ffmpegSource = pkgs.fetchurl {
            url = "https://ffmpeg.org/releases/ffmpeg-9.1.tar.xz";
            sha256 = "sha256-Gk05SuY9GQpSbNBS60QVwVa1xeLfN++rQafeC4/eJDM=";
          };
          glaze = pkgs.fetchFromGitHub {
            owner = "stephenberry";
            repo = "glaze";
            rev = "v9.0.0";
            hash = "sha256-dzvKhaSfaDuJ+yHep+OgC6kTRMW59kOtSDw2KD1drVI=";
          };
          nanosvg = pkgs.fetchFromGitHub {
            owner = "memononen";
            repo = "nanosvg";
            rev = "239e102ec2c691f2902e20ace2ed36ee4a35cfe6";
            hash = "sha256-Vc0cehgA39WSXFEekVva+0gEARz7QTFc1nK85IQf1KI=";
          };
          nexus = pkgs.fetchFromGitHub {
            owner = "huxint";
            repo = "nexus";
            rev = "97ce2588df71cb4f7274d820c7db6da213e0fa1b";
            hash = "sha256-0Z0FVxhPtIrngezRwjsE4Fpq26WaASxXgE2m7N9fpFE=";
          };
        in
        {
          default = pkgs.gcc16Stdenv.mkDerivation {
            pname = "july";
            inherit version;
            src = pkgs.lib.cleanSourceWith {
              src = self;
              filter = path: type:
                let name = builtins.baseNameOf path;
                in !(type == "directory" && (name == ".cache" || name == ".scratch" || pkgs.lib.hasPrefix "build" name));
            };

            nativeBuildInputs = with pkgs; [
              cmake
              clang-tools
              ninja
              pkg-config
              shaderc
              wayland-protocols
              wayland-scanner
              doctest
              dbus
            ];

            buildInputs = with pkgs; [
              curl
              expat
              flac
              fontconfig
              freetype
              giflib
              harfbuzz
              libffi
              libjpeg
              libogg
              libpng
              libvorbis
              libwebp
              libxkbcommon
              mpg123
              openssl
              opus
              pipewire
              qrencode
              sqlite
              systemd
              taglib
              vulkan-headers
              vulkan-loader
              wayland
              zlib
            ];

            cmakeBuildType = "Release";
            cmakeFlags = [
              "-DFETCHCONTENT_FULLY_DISCONNECTED=ON"
              "-DJULY_FFMPEG_ARCHIVE=${ffmpegSource}"
              "-DFETCHCONTENT_SOURCE_DIR_GLAZE=${glaze}"
              "-DFETCHCONTENT_SOURCE_DIR_NANOSVG=${nanosvg}"
              "-DFETCHCONTENT_SOURCE_DIR_NEXUS=${nexus}"
              "-DJULY_LTO=OFF"
              "-DJULY_NATIVE=OFF"
            ];

            doCheck = true;
            postPatch = ''
              substituteInPlace CMakeLists.txt \
                --replace-fail 'COMMAND ''${JULY_DBUS_RUN_SESSION} --' \
                  'COMMAND ''${JULY_DBUS_RUN_SESSION} --config-file=${pkgs.dbus}/share/dbus-1/session.conf --'
            '';
          };
        });

      apps = forAllSystems (system: {
        default = {
          type = "app";
          meta.description = "Run the July music player";
          program = "${self.packages.${system}.default}/bin/july";
        };
      });
    };
}
