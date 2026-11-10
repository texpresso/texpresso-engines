# Where commode is, for the scripts that source this file: COMMODE_PREFIX,
# its installation (bin/boundary, bin/commode, share/commode/runtime). By
# default, the switch of opam where it is installed (opam pin add . in its
# checkout), else the prefix of the boundary in PATH. A checkout built with
# dune is one too: COMMODE_PREFIX=.../commode/_build/install/default.
# Sets BOUNDARY, COMMODE and COMMODE_RUNTIME (unless set).
if [ -z "${COMMODE_PREFIX:-}" ]; then
  if [ "$(opam var commode:installed 2>/dev/null)" = true ]; then
    COMMODE_PREFIX=$(opam var prefix)
  elif _b=$(command -v boundary); then
    COMMODE_PREFIX=$(cd "$(dirname "$_b")/.." && pwd)
  else
    echo "$0: commode is not installed (https://github.com/texpresso/commode: opam pin add . in a checkout), or set COMMODE_PREFIX" >&2; exit 2
  fi
fi
BOUNDARY=${BOUNDARY:-$COMMODE_PREFIX/bin/boundary}
COMMODE=${COMMODE:-$COMMODE_PREFIX/bin/commode}
COMMODE_RUNTIME=${COMMODE_RUNTIME:-$COMMODE_PREFIX/share/commode/runtime}
[ -x "$BOUNDARY" ] && [ -f "$COMMODE_RUNTIME/retcon_trail.c" ] ||
  { echo "$0: no commode in $COMMODE_PREFIX (bin/boundary, share/commode/runtime)" >&2; exit 2; }
