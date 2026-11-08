#define _GNU_SOURCE
/* kpathsea's checked file functions, on the handles of the restorable I/O
   (the compartment's calls of xfclose... are aliased to these) */
#include <stdio.h>
#include <stdlib.h>
#include <sys/types.h>
#include <sys/mman.h>
#include <unistd.h>
#include <zlib.h>
#include "retcon_io.h"

static void fatal(const char *what, const char *name)
{
  fprintf(stderr, "%s: %s failed\n", name, what);
  exit(1);
}

void kpse_io_xfclose(FILE *f, const char *name)
{ if (retcon_io_fclose(f) == EOF) fatal("fclose", name); }
void kpse_io_xfseek(FILE *f, long off, int whence, const char *name)
{ if (retcon_io_fseek(f, off, whence) != 0) fatal("fseek", name); }
void kpse_io_xfseeko(FILE *f, off_t off, int whence, const char *name)
{ if (retcon_io_fseeko(f, off, whence) != 0) fatal("fseeko", name); }
long kpse_io_xftell(FILE *f, const char *name)
{ long r = retcon_io_ftell(f); if (r < 0) fatal("ftell", name); return r; }
off_t kpse_io_xftello(FILE *f, const char *name)
{ off_t r = retcon_io_ftello(f); if (r < 0) fatal("ftello", name); return r; }

/* The lookups find the files written by the compartment first, which may not
   be on disk yet; kpathsea finds those of the current directory as ./NAME */
#include <string.h>

char *kpse_find_file(const char *name, int format, int must_exist);
char *kpathsea_find_file(void *kpse, const char *name, int format, int must_exist);
char *kpse_readable_file(char *name);

static char *written(const char *name)
{
  if (!retcon_io_written(name)) return NULL;
  if (strchr(name, '/')) return strdup(name);
  char *s = malloc(strlen(name) + 3);
  strcpy(s, "./");
  strcat(s, name);
  return s;
}

char *kpse_io_find_file(const char *name, int format, int must_exist)
{
  char *s = written(name);
  return s ? s : kpse_find_file(name, format, must_exist);
}

char *kpse_io_kpathsea_find_file(void *kpse, const char *name, int format, int must_exist)
{
  char *s = written(name);
  return s ? s : kpathsea_find_file(kpse, name, format, must_exist);
}

char *kpse_io_readable_file(char *name)
{
  return retcon_io_written(name) ? name : kpse_readable_file(name);
}

FILE *kpse_io_xfopen(const char *name, const char *mode)
{
  FILE *f = retcon_io_fopen(name, mode);
  if (!f) fatal("fopen", name);
  return f;
}

/* A temporary descriptor (a copy of a file, or the compressed output) */
static int scratch_fd(void)
{
#ifdef __linux__
  return memfd_create("gz", 0);
#else
  FILE *t = tmpfile();
  int m = t ? dup(fileno(t)) : -1;
  if (t) fclose(t);
  return m;
#endif
}

/* The streams writing to virtual handles: zlib writes to a temporary
   descriptor, copied to the handle when the stream is closed */
static struct { gzFile gz; FILE *to; int fd; } outs[4];

/* zlib reads the descriptor of a virtual handle through a copy of its
   file, from its position */
void *kpse_io_gzdopen(int fd, const char *mode)
{
  const unsigned char *data;
  size_t size, pos;
  if (!retcon_io_fd_data(fd, &data, &size, &pos)) return gzdopen(fd, mode);
  int m = scratch_fd();
  if (m < 0) fatal("a temporary file", "gzdopen");
  if (mode[0] != 'r') {
    for (int i = 0; i < 4; i++)
      if (!outs[i].gz) {
        outs[i].fd = dup(m);
        outs[i].to = retcon_io_fd_handle(fd);
        return outs[i].gz = gzdopen(m, mode);
      }
    fatal("a free stream", "gzdopen");
  }
  for (size_t at = pos; at < size; ) {
    ssize_t w = write(m, data + at, size - at);
    if (w <= 0) fatal("write", "gzdopen");
    at += w;
  }
  lseek(m, 0, SEEK_SET);
  return gzdopen(m, mode);
}

int kpse_io_gzclose(gzFile gz)
{
  for (int i = 0; i < 4; i++)
    if (outs[i].gz == gz && gz) {
      int r = gzclose(gz);
      char buf[65536];
      ssize_t n;
      lseek(outs[i].fd, 0, SEEK_SET);
      while ((n = read(outs[i].fd, buf, sizeof buf)) > 0)
        if (retcon_io_fwrite(buf, 1, (size_t)n, outs[i].to) != (size_t)n) r = Z_ERRNO;
      close(outs[i].fd);
      outs[i].gz = NULL;
      return r;
    }
  return gzclose(gz);
}

/* zlib writes the output of a stream into the buffer of the compartment at
   next_out: logged, as far as avail_out, before the call (temporary,
   until zlib is in the compartment) */
void *retcon_trail_store(void *p, size_t n);

int kpse_io_inflate(z_streamp s, int flush)
{
  if (s->next_out && s->avail_out) retcon_trail_store(s->next_out, s->avail_out);
  return inflate(s, flush);
}

int kpse_io_deflate(z_streamp s, int flush)
{
  if (s->next_out && s->avail_out) retcon_trail_store(s->next_out, s->avail_out);
  return deflate(s, flush);
}

/* The readers of images outside the compartment, libpng and pplib, read the
   files through the handles of the restorable I/O: libpng by a read function
   on the handle, pplib from a copy of the file in memory, which it frees
   (temporary, until they are in the compartment) */
typedef void (*png_read_fn)(void *png, unsigned char *data, size_t len);
void png_set_read_fn(void *png, void *io, png_read_fn fn);
void *png_get_io_ptr(const void *png);
void png_error(const void *png, const char *message);
void *ppdoc_mem(const void *data, size_t size);

static void png_read(void *png, unsigned char *data, size_t len)
{
  if (retcon_io_fread(data, 1, len, png_get_io_ptr(png)) != len)
    png_error(png, "Read Error");
}

void kpse_io_png_init_io(void *png, FILE *f)
{
  png_set_read_fn(png, f, png_read);
}

void *kpse_io_ppdoc_load(const char *name)
{
  FILE *f = retcon_io_fopen(name, "rb");
  if (!f) return NULL;
  size_t len = 0, cap = 65536;
  unsigned char *data = malloc(cap);
  for (size_t n; data && (n = retcon_io_fread(data + len, 1, cap - len, f)) > 0; ) {
    len += n;
    if (len == cap) data = realloc(data, cap *= 2);
  }
  retcon_io_fclose(f);
  if (!data) fatal("malloc", name);
  return ppdoc_mem(data, len);
}

/* The copies of other files in a file read (luatex_input_shadow of the
   input clock): none known here, the files written are read as they are */
const unsigned long long *luatex_input_shadow(FILE *f, unsigned long long offset, unsigned long long bytes)
{
  (void)f; (void)offset; (void)bytes;
  return NULL;
}
