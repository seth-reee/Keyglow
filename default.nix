{ pkgs ? import <nixpkgs> {} }:

pkgs.stdenv.mkDerivation {
  pname = "keyglow";
  version = "0.2.1";

  src = pkgs.lib.cleanSourceWith {
    src = ./.;
    filter = path: type:
      let
        base = baseNameOf path;
      in
      base != "build" && base != "result" && base != "keyglow" && base != ".git";
  };

  nativeBuildInputs = [
    pkgs.cmake
    pkgs.ninja
    pkgs.pkg-config
    pkgs.qt6.wrapQtAppsHook
  ];

  buildInputs = [
    pkgs.qt6.qtbase
    pkgs.qt6.qtwayland
  ];

  meta = with pkgs.lib; {
    description = "Native Qt 6 configurator for QMK/VIA keyboards (YUNZII B75 Pro Max, Keychron R3)";
    license = licenses.gpl3Only;
    platforms = platforms.linux;
    mainProgram = "keyglow";
  };
}
