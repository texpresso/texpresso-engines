#ifndef SYSTEM_H
#define SYSTEM_H

// The services that depend on the operating system, with one backend per
// system: common/system_posix.c and common/system_windows.c (the Makefiles
// choose one). Paths are separated by '/' on all systems.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/stat.h>

#define SYS_PATH_MAX 4096

// Is a path absolute ("/..." on POSIX; also "C:/..." on Windows)
bool sys_path_is_absolute(const char *path);

// The absolute path of an existing file
bool sys_realpath(const char *path, char out[SYS_PATH_MAX]);

// The working directory
bool sys_getcwd(char out[SYS_PATH_MAX]);

// The absolute path of the running executable
bool sys_executable_path(char out[SYS_PATH_MAX]);

// Create a directory, true if it exists after the call
bool sys_mkdir(const char *path);

// The separator of the lists of paths in the environment (':' on POSIX, ';'
// on Windows)
char sys_path_list_separator(void);

// Call entry(ctx, name, is_dir) on each entry of the directory [path] but .
// and .. (is_dir: a directory, through links); false if it cannot be read
bool sys_list_dir(const char *path,
                  void (*entry)(void *ctx, const char *name, bool is_dir),
                  void *ctx);

// The cache directory of TeXpresso (which may not exist yet), false if the
// system does not say where it should be
bool sys_cache_dir(char *out, size_t size);

// Print the stack of calls to stderr (when the system can)
void sys_print_backtrace(void);

// Do two stats describe the same version of the same file
bool sys_stat_same(const struct stat *st1, const struct stat *st2);

// The time of the last change of the status of a file, in seconds
int64_t sys_stat_ctime(const struct stat *st);

// Map a regular file in memory, read-only, for the rest of the process
// (its pages need not stay in memory); NULL if it cannot be, a valid
// pointer for an empty file
const void *sys_map_file(const char *path, size_t *size);

#endif // SYSTEM_H
