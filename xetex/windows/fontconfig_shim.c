/* fontconfig for TeXpresso's XeTeX on Windows, as the shim of its wasm
   build (commode/tools/wasm/shim.c): with no fonts, the documents name
   their fonts by file (fontconfig 2.18 of nixpkgs does not build for
   MinGW). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fontconfig/fontconfig.h>

static FcPattern *const dummy_pattern = (FcPattern *)&dummy_pattern;
static FcObjectSet *const dummy_set = (FcObjectSet *)&dummy_set;

FcBool FcInit(void) { return FcTrue; }
FcConfig *FcConfigGetCurrent(void) { return NULL; }
FcPattern *FcNameParse(const FcChar8 *name) { (void)name; return dummy_pattern; }
void FcPatternDestroy(FcPattern *p) { (void)p; }
FcObjectSet *FcObjectSetBuild(const char *first, ...) { (void)first; return dummy_set; }
void FcObjectSetDestroy(FcObjectSet *os) { (void)os; }

FcFontSet *FcFontList(FcConfig *config, FcPattern *p, FcObjectSet *os)
{
  (void)config, (void)p, (void)os;
  return calloc(1, sizeof(FcFontSet));
}

void FcFontSetDestroy(FcFontSet *s) { free(s); }

FcResult FcPatternGetString(const FcPattern *p, const char *object, int id, FcChar8 **s)
{
  (void)p, (void)object, (void)id, (void)s;
  return FcResultNoMatch;
}

FcResult FcPatternGetInteger(const FcPattern *p, const char *object, int id, int *i)
{
  (void)p, (void)object, (void)id, (void)i;
  return FcResultNoMatch;
}

