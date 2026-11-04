/* What the C library and the system lack on Emscripten, for TeXpresso's
   XeTeX: fontconfig, with no fonts (the documents name their fonts by
   file; native runs find none of the TeX fonts by name either), and
   popen, for the one command run by the TeX Live provider,
   `kpsewhich --all -engine=xetex ls-R`: its output is taken from
   KPSE_LSR, the paths of the ls-R files, separated by colons. */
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

FILE *popen(const char *command, const char *mode)
{
  if (strcmp(command, "kpsewhich --all -engine=xetex ls-R") || strcmp(mode, "r"))
    return NULL;
  const char *v = getenv("KPSE_LSR");
  FILE *f = tmpfile();
  if (!f) return NULL;
  for (const char *p = v ? v : ""; *p;) {
    size_t n = strcspn(p, ":");
    fwrite(p, 1, n, f), fputc('\n', f);
    p += n;
    if (*p) p++;
  }
  rewind(f);
  return f;
}

int pclose(FILE *f) { return fclose(f); }
