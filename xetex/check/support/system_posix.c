// The POSIX (Linux, macOS) backend of system.h

#include "system.h"
#include <dirent.h>
#include <errno.h>
#include <execinfo.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif

bool sys_realpath(const char *path, char out[SYS_PATH_MAX])
{
  char buf[PATH_MAX];
  if (!realpath(path, buf))
    return false;
  return snprintf(out, SYS_PATH_MAX, "%s", buf) < SYS_PATH_MAX;
}

bool sys_getcwd(char out[SYS_PATH_MAX])
{
  return getcwd(out, SYS_PATH_MAX) != NULL;
}

bool sys_executable_path(char out[SYS_PATH_MAX])
{
#ifdef __APPLE__
  uint32_t size = SYS_PATH_MAX;
  char exe_path[SYS_PATH_MAX];
  if (_NSGetExecutablePath(exe_path, &size) != 0)
    return false;
#else
  const char *exe_path = "/proc/self/exe";
#endif
  return sys_realpath(exe_path, out);
}

bool sys_mkdir(const char *path)
{
  return mkdir(path, S_IRWXU) == 0 || errno == EEXIST;
}

char sys_path_list_separator(void)
{
  return ':';
}

bool sys_list_dir(const char *path,
                  void (*entry)(void *ctx, const char *name, bool is_dir),
                  void *ctx)
{
  DIR *d = opendir(path);
  if (!d)
    return false;
  struct dirent *e;
  while ((e = readdir(d)))
  {
    const char *name = e->d_name;
    if (name[0] == '.' && (!name[1] || (name[1] == '.' && !name[2])))
      continue;
    bool is_dir = e->d_type == DT_DIR;
    // (links, and the file systems that do not give the type)
    if (e->d_type == DT_LNK || e->d_type == DT_UNKNOWN)
    {
      char full[SYS_PATH_MAX];
      struct stat st;
      is_dir = snprintf(full, sizeof full, "%s/%s", path, name) < (int)sizeof full &&
               stat(full, &st) == 0 && S_ISDIR(st.st_mode);
    }
    entry(ctx, name, is_dir);
  }
  closedir(d);
  return true;
}

// $XDG_CACHE_HOME/texpresso or $HOME/.cache/texpresso
bool sys_cache_dir(char *out, size_t size)
{
  const char *var;
  int n;
  if ((var = getenv("XDG_CACHE_HOME")) && var[0])
    n = snprintf(out, size, "%s/texpresso", var);
  else if ((var = getenv("HOME")) && var[0])
    n = snprintf(out, size, "%s/.cache/texpresso", var);
  else
  {
    fprintf(stderr, "Error: cannot get cache directory, "
                    "neither $XDG_CACHE_HOME nor $HOME are defined.\n");
    return false;
  }
  if (n < 0 || (size_t)n >= size)
  {
    fprintf(stderr, "Error: overflow: the cache directory path is too long.\n");
    return false;
  }
  return true;
}

#define BT_BUF_SIZE 100

void sys_print_backtrace(void)
{
  void *buffer[BT_BUF_SIZE];
  int nptrs = backtrace(buffer, BT_BUF_SIZE);
  fprintf(stderr, "backtrace() returned %d addresses\n", nptrs);

  char **strings = backtrace_symbols(buffer, nptrs);
  if (strings == NULL)
  {
    perror("backtrace_symbols");
    exit(EXIT_FAILURE);
  }

  for (int j = 0; j < nptrs; j++)
    fprintf(stderr, "%s\n", strings[j]);

  free(strings);
}

#ifdef __APPLE__
# define st_time(a) st_##a##timespec
#else
# define st_time(a) st_##a##tim
#endif

static bool same_time(struct timespec a, struct timespec b)
{
  return (a.tv_sec == b.tv_sec) && (a.tv_nsec == b.tv_nsec);
}

bool sys_stat_same(const struct stat *st1, const struct stat *st2)
{
  return st1->st_dev     == st2->st_dev &&
         st1->st_ino     == st2->st_ino &&
         st1->st_mode    == st2->st_mode &&
         st1->st_nlink   == st2->st_nlink &&
         st1->st_uid     == st2->st_uid &&
         st1->st_gid     == st2->st_gid &&
         st1->st_rdev    == st2->st_rdev &&
         st1->st_size    == st2->st_size &&
         st1->st_blksize == st2->st_blksize &&
         st1->st_blocks  == st2->st_blocks &&
         same_time(st1->st_time(a), st2->st_time(a)) &&
         same_time(st1->st_time(m), st2->st_time(m)) &&
         same_time(st1->st_time(c), st2->st_time(c));
}

int64_t sys_stat_ctime(const struct stat *st)
{
  return st->st_time(c).tv_sec;
}

bool sys_path_is_absolute(const char *path)
{
  return path[0] == '/';
}

const void *sys_map_file(const char *path, size_t *size)
{
  int fd = open(path, O_RDONLY);
  struct stat st;
  if (fd < 0)
    return NULL;
  if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode))
  {
    close(fd);
    return NULL;
  }
  void *p = st.st_size ? mmap(NULL, st.st_size, PROT_READ, MAP_PRIVATE, fd, 0) : "";
  close(fd);
  if (p == MAP_FAILED)
    return NULL;
  *size = st.st_size;
  return p;
}
