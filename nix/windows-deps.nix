# The libraries of the XeTeX engine, cross-built for Windows (MinGW-w64), in
# one prefix (headers, libraries, pkg-config files). No fontconfig (its
# 2.18 does not build for MinGW): fontconfig-shim.c stands for it.
let
  pkgs = import (builtins.getFlake "nixpkgs") { };
  win = pkgs.pkgsCross.mingwW64;
  # Python and its tests run on the build machine
  python3 = pkgs.buildPackages.python3;
  graphite2 = (win.graphite2.override { inherit python3; }).overrideAttrs { doCheck = false; };
  harfbuzz = (win.harfbuzz.override {
    inherit python3 graphite2;
    withGraphite2 = true;
    withIntrospection = false;
  }).overrideAttrs (old: {
    doCheck = false;
    # no glib (nor its dependencies, in the pkg-config files)
    mesonFlags = old.mesonFlags ++ [ "-Dglib=disabled" "-Dgobject=disabled" ];
    buildInputs = [ win.freetype ];
  });
  # with those of freetype, for pkg-config
  libs = [ graphite2 harfbuzz win.zlib win.bzip2 win.brotli win.libpng win.freetype win.icu ];
in
pkgs.symlinkJoin {
  name = "texpresso-win-deps";
  paths = builtins.concatMap (p: map (o: p.${o}) p.outputs) libs;
}
