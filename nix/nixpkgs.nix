# The nixpkgs of the generation of the engines: pinned, for make pinned (the
# generated code has the declarations of the headers of
# the system it is generated on: its glibc, its gcc) and the libraries of
# the Windows build (windows-deps.nix).
# (nixpkgs-unstable of 2026-11: gcc 16.2, glibc 2.44, OCaml 5.5)
args:
import (builtins.fetchTarball {
  url = "https://github.com/NixOS/nixpkgs/archive/6dadaf4375be35033e1c84395adbd53ff5fded96.tar.gz";
  sha256 = "1g9sadx7zszll972hlv78675vc5vz2iw8v9jzs4338ccx8gzp48g";
}) args
