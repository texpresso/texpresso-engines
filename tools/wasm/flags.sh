# The flags of the wasm builds (sourced): $out is the directory of the
# libraries (tools/wasm/build-libs), $wasm this directory
# The ports, and setjmp/longjmp by wasm exceptions rather than calls
# through JS (invoke_*), which a JSPI suspension cannot cross (with the C++
# exceptions of the font manager by wasm exceptions too): flags of
# every compilation and of the link
WASM_PORTS="-sUSE_FREETYPE=1 -sUSE_ICU=1 -sUSE_LIBPNG=1 -sUSE_ZLIB=1 -fwasm-exceptions -sSUPPORT_LONGJMP=wasm"
WASM_CFLAGS="-O2 $WASM_PORTS -I$out/include -I$out/include/harfbuzz -I$wasm/include"
WASM_LIBS="$out/lib/libharfbuzz.a $out/lib/libgraphite2.a"
WASM_LDFLAGS="-O2 $WASM_PORTS -sNODERAWFS=1 -sALLOW_MEMORY_GROWTH=1 -sMAXIMUM_MEMORY=4GB
  -sSTACK_SIZE=8MB -sEXIT_RUNTIME=1 --pre-js $wasm/pre.js ${WASM_LDEXTRA:-}"
# the include directories of the system and of the libraries, for commode
WASM_SYSROOT=$(em-config CACHE)/sysroot
WASM_INCLUDES="-I $out/include -I $out/include/harfbuzz -I $wasm/include
  -I $WASM_SYSROOT/include/freetype2"

# A script running the module [$1.js] with node
wasm_wrapper() {
  cat > "$1" <<EOF2
#!/bin/sh
export KPSE_LSR=\${KPSE_LSR:-\$(kpsewhich --all -engine=xetex ls-R | tr '\n' ':')}
exec node --stack-size=8000 "$1.js" "\$@"
EOF2
  chmod +x "$1"
}
