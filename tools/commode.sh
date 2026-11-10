# Where commode is, for the scripts that source this file: COMMODE_PREFIX,
# its installation (bin/boundary, bin/commode, share/commode/runtime), by
# default that of the boundary in PATH. A checkout of commode is one once
# built: COMMODE_PREFIX=.../commode/_build/install/default.
# Sets BOUNDARY, COMMODE and COMMODE_RUNTIME (unless set).
if [ -z "${COMMODE_PREFIX:-}" ]; then
  _b=$(command -v boundary) ||
    { echo "$0: commode is not installed (no boundary in PATH): set COMMODE_PREFIX" >&2; exit 2; }
  COMMODE_PREFIX=$(cd "$(dirname "$_b")/.." && pwd)
fi
BOUNDARY=${BOUNDARY:-$COMMODE_PREFIX/bin/boundary}
COMMODE=${COMMODE:-$COMMODE_PREFIX/bin/commode}
COMMODE_RUNTIME=${COMMODE_RUNTIME:-$COMMODE_PREFIX/share/commode/runtime}
[ -x "$BOUNDARY" ] && [ -f "$COMMODE_RUNTIME/retcon_trail.c" ] ||
  { echo "$0: no commode in $COMMODE_PREFIX (bin/boundary, share/commode/runtime)" >&2; exit 2; }
