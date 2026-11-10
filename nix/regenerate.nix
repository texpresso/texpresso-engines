# The pinned environment of the generation (make pinned): commode's build
# (OCaml, dune and its libraries), the libraries whose headers the XeTeX
# engine includes, what the build of LuaTeX needs (and bear, for its compile
# commands), and the MinGW-w64 cross compiler with the libraries of
# windows-deps.nix, for TARGET=windows-x86_64.
#   nix-shell --pure nix/regenerate.nix --run 'make ...'
{ pkgs ? import ./nixpkgs.nix { } }:
let
  win = pkgs.pkgsCross.mingwW64;
  ocaml = pkgs.ocamlPackages;
  tex = pkgs.texlive.bin.core;
in
pkgs.mkShell {
  nativeBuildInputs = [
    ocaml.ocaml ocaml.dune_3 ocaml.findlib ocaml.menhir
    pkgs.pkg-config pkgs.bear pkgs.python3 pkgs.perl pkgs.curl pkgs.cacert pkgs.git
    pkgs.gnumake pkgs.which pkgs.file pkgs.rsync
    win.stdenv.cc win.buildPackages.binutils
    # the WEB tools the cross build of LuaTeX runs (tangle, ctangle, tie,
    # otangle), which it does not build when cross-compiling
    tex.web tex.cweb tex.tie tex.omegaware
  ];
  buildInputs = [
    ocaml.menhirLib ocaml.pprint ocaml.grenier ocaml.ppx_deriving
    pkgs.freetype pkgs.harfbuzz pkgs.graphite2 pkgs.fontconfig pkgs.libpng pkgs.icu pkgs.zlib
  ];
  # the libraries for Windows (PKG_CONFIG_LIBDIR, for TARGET=windows-x86_64)
  WIN_DEPS = import ./windows-deps.nix { inherit pkgs; };
}
