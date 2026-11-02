#define _GNU_SOURCE
/* kpathsea's checked file functions, on the handles of the restorable I/O
   (the kernel's calls of xfclose... are aliased to these) */
#include <stdio.h>
#include <stdlib.h>
#include <sys/types.h>
#include <sys/mman.h>
#include <unistd.h>
#include <zlib.h>
#include "kernel_io.h"

static void fatal(const char *what, const char *name)
{
  fprintf(stderr, "%s: %s failed\n", name, what);
  exit(1);
}

void kpse_io_xfclose(FILE *f, const char *name)
{ if (kernel_io_fclose(f) == EOF) fatal("fclose", name); }
void kpse_io_xfseek(FILE *f, long off, int whence, const char *name)
{ if (kernel_io_fseek(f, off, whence) != 0) fatal("fseek", name); }
void kpse_io_xfseeko(FILE *f, off_t off, int whence, const char *name)
{ if (kernel_io_fseeko(f, off, whence) != 0) fatal("fseeko", name); }
long kpse_io_xftell(FILE *f, const char *name)
{ long r = kernel_io_ftell(f); if (r < 0) fatal("ftell", name); return r; }
off_t kpse_io_xftello(FILE *f, const char *name)
{ off_t r = kernel_io_ftello(f); if (r < 0) fatal("ftello", name); return r; }

/* The lookups find the files written by the kernel first, which may not
   be on disk yet; kpathsea finds those of the current directory as ./NAME */
#include <string.h>

char *kpse_find_file(const char *name, int format, int must_exist);
char *kpathsea_find_file(void *kpse, const char *name, int format, int must_exist);
char *kpse_readable_file(char *name);

static char *written(const char *name)
{
  if (!kernel_io_written(name)) return NULL;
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
  return kernel_io_written(name) ? name : kpse_readable_file(name);
}

FILE *kpse_io_xfopen(const char *name, const char *mode)
{
  FILE *f = kernel_io_fopen(name, mode);
  if (!f) fatal("fopen", name);
  return f;
}

/* zlib reads the descriptor of a virtual handle through a copy of its
   file, from its position; writing is not supported */
void *kpse_io_gzdopen(int fd, const char *mode)
{
  const unsigned char *data;
  size_t size, pos;
  if (!kernel_io_fd_data(fd, &data, &size, &pos)) return gzdopen(fd, mode);
  if (mode[0] != 'r') {
    fprintf(stderr, "gzdopen: writing a file of the restorable I/O is not supported\n");
    return NULL;
  }
  int m = memfd_create("gz", 0);
  if (m < 0) fatal("memfd_create", "gzdopen");
  for (size_t at = pos; at < size; ) {
    ssize_t w = write(m, data + at, size - at);
    if (w <= 0) fatal("write", "gzdopen");
    at += w;
  }
  lseek(m, 0, SEEK_SET);
  return gzdopen(m, mode);
}

/* zlib writes the output of a stream into the buffer of the kernel at
   next_out: logged, as far as avail_out, before the call (temporary,
   until zlib is in the kernel) */
void *kernel_trail_store(void *p, size_t n);

int kpse_io_inflate(z_streamp s, int flush)
{
  if (s->next_out && s->avail_out) kernel_trail_store(s->next_out, s->avail_out);
  return inflate(s, flush);
}

int kpse_io_deflate(z_streamp s, int flush)
{
  if (s->next_out && s->avail_out) kernel_trail_store(s->next_out, s->avail_out);
  return deflate(s, flush);
}
