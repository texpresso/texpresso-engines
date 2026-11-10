#include "providers.h"
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "common.h"
#include "system.h"

#define LOG 0

/// Structure representing a single hash table cell.
struct cell
{
  unsigned long hash;  ///< Hash value of the key.
  unsigned long offset;  ///< Offset in the entries buffer.
};

/// Structure representing a hash table.
struct table
{
  /// Hash table details.
  struct
  {
    int pow;  ///< Power of 2 for table size.
    int count;  ///< Number of entries.
                /// Load fill = count / (1 << pow) is less then 0.75.
    struct cell *cells;  ///< Array of cells.
  } hash;

  /// Entries buffer details.
  struct
  {
    char *buffer;  ///< Buffer to store key strings.
    int cap;  ///< Capacity of the buffer.
    int len;  ///< Length of used space in the buffer.
  } entries;

};

/// The files of an engine: the directories searched first, by rank, those
/// not searched, and the table of the files found
struct profile
{
  const char *engine;
  const char *const *components;
  const char *const *excluded;
  struct table table;
  int loaded;
  // Trees walked, without ls-R (MiKTeX): the files missed are asked to
  // kpsewhich, which installs the packages on demand; the names it does not
  // find are remembered in `misses`
  bool ask_kpsewhich;
  struct table misses;
};

/// XeLaTeX: xelatex > latex > xetex > generic
static struct profile xetex_profile = {
  .engine = "xetex",
  .components = (const char *const[]){"xelatex", "latex", "xetex", "generic", NULL},
  .excluded = (const char *const[]){NULL},
};

/// LuaLaTeX: lualatex > latex > luatex > generic, without the directories of
/// XeTeX (as TEXINPUTS.lualatex)
static struct profile luatex_profile = {
  .engine = "luatex",
  .components = (const char *const[]){"lualatex", "latex", "luatex", "generic", NULL},
  .excluded = (const char *const[]){"tex/xelatex", "tex/xetex", NULL},
};

/// Calculates hash value for a given key using sdbm algorithm.
/// @param p Pointer to the key string.
/// @return Calculated hash value.
static unsigned long sdbm_hash(const void *p)
{
  unsigned long hash = 0;
  int c;

  for (const unsigned char *str = p; (c = *str); str++)
    hash = c + (hash << 6) + (hash << 16) - hash;

  return hash * 2654435761;
}

/// Calculates the number of cells in the hash table.
/// @param t Pointer to the table structure.
/// @return Number of cells.
#define cell_count(t) (1 << (t)->hash.pow)

/// Initializes the table structure.
/// @param table Pointer to the table structure.
static void init(struct table *table)
{
  table->hash.pow = 18;
  table->hash.count = 0;
  table->hash.cells = calloc(sizeof(struct cell), cell_count(table));
  if (!table->hash.cells)
  {
    perror("calloc for cells");
    abort();
  }
  table->entries.cap = 256;
  table->entries.len = 1;
  table->entries.buffer = malloc(256);
  if (!table->entries.buffer)
  {
    perror("malloc for entries buffer");
    free(table->hash.cells);
    abort();
  }
  table->entries.buffer[0] = '\0';
}

/// Cleans up and frees the memory allocated for the table.
/// @param table Pointer to the table structure.
static void finalize(struct table *table)
{
  if (table->hash.cells == NULL || table->entries.buffer == NULL)
    abort();
  free(table->hash.cells);
  free(table->entries.buffer);
  table->hash.cells = NULL;
  table->entries.buffer = NULL;
}

/// Looks up a cell in the hash table for a given key.
/// @param table Pointer to the table structure.
/// @param key Key string to look up.
/// @return Pointer to the cell.
///         If the key is in the hashtable, the cell is filled.
///         If not, the cell is empty and can be filled with the key.
static struct cell *lookup(struct table *table, const char *key)
{
  unsigned long hash = sdbm_hash(key);
  unsigned long mask = (1 << table->hash.pow) - 1;
  unsigned index = hash & mask;
  struct cell *cells = table->hash.cells;
  char *buffer = table->entries.buffer;
  while (cells[index].offset != 0)
  {
    if (cells[index].hash == hash &&
        strcmp(key, &buffer[cells[index].offset]) == 0)
      return &cells[index];
    index = (index + 1) & mask;
  }
  cells[index].hash = hash;
  return &cells[index];
}

/// Doubles the size of the hash table and rehashes all entries.
/// @param table Pointer to the table structure.
static void grow(struct table *table)
{
  if (LOG)
    fprintf(stderr, "growing table\n");
  struct cell *ocells = table->hash.cells;
  int count = cell_count(table);

  table->hash.pow += 1;
  table->hash.cells = calloc(sizeof(struct cell), cell_count(table));
  if (!table->hash.cells)
  {
    perror("calloc for growing table");
    abort();
  }
  for (int i = 0; i < count; i++)
  {
    struct cell *ocell = &ocells[i];
    if (ocell->offset != 0)
    {
      struct cell *ncell = lookup(table, &table->entries.buffer[ocell->offset]);
      if (ncell->offset != 0)
        abort();
      *ncell = *ocell;
    }
  }
  free(ocells);
}

/// Finds the path of a given file in the hash table.
/// @param table Pointer to the table structure.
/// @param key File name to look up.
/// @return Path of the file if found, otherwise NULL.
static const char *find(struct table *table, const char *key)
{
  struct cell *c = lookup(table, key);
  if (c->offset == 0)
  {
    if (LOG)
      fprintf(stderr, "find: %s not found\n", key);
    return NULL;
  }
  const char *p = &table->entries.buffer[c->offset];
  while (p[-1] != '\0')
    p--;
  if (LOG)
    fprintf(stderr, "find: %s found\n", key);
  return p;
}

// Function to check if 'component' is a prefix of 'path'.
// Returns true if 'component' is a prefix and is separated by a '/' or end of
// 'path'.
static bool has_component(const char *path, const char *component)
{
  // Iterate through both strings until a mismatch is found or end of
  // 'component' is reached.
  while (*path == *component && *component)
  {
    path++;
    component++;
  }
  // Check if end of 'component' is reached and 'path' either ends or is
  // followed by '/'.
  return !*component && (!*path || *path == '/');
}

// Function to rank 'dir' against 'existing' based on the component
// priority of the profile. Returns true if 'dir' has higher or equal priority.
static bool rank_component(const char *const *components, const char *existing, const char *dir)
{
  for (const char *const *component = components; *component; component++)
  {
    if (has_component(dir, *component))
      return 1;
    if (has_component(existing, *component))
      return 0;
  }
  return 0;
}

// Function to compare 'dir' against 'existing' based on a common 'root'.
// Returns true if 'dir' should be preferred over 'existing'.
static bool rank(const char *const *components, const char *existing, const char *root, const char *dir)
{
  // Ensure that 'root' is a prefix of 'existing'
  while (*root && *existing && *existing == *root)
  {
    existing++;
    root++;
  }
  // If 'root' is not fully matched or 'existing' does not continue with '/', they are not comparable
  if (*root || *existing != '/')
  {
    fprintf(stderr, "rank: root differ, skipping\n");
    return 0;
  }
  existing++; // Skip the '/' after common root

  // Track the last '/' positions in 'existing' and 'dir'
  const char *eslash = existing, *dslash = dir;
  while (*existing && *dir == *existing)
  {
    if (*dir == '/')
    {
      eslash = existing + 1; // Update position after '/'
      dslash = dir + 1;      // Update position after '/'
    }
    existing++;
    dir++;
  }

  // We found the shared prefix and the first components where paths differ.
  // Use rank_component to determine priority between the two.
  if (rank_component(components, eslash, dslash))
  {
    fprintf(stderr, "%s has priority over %s\n", dslash, eslash);
    return 1;
  }
  else
  {
    fprintf(stderr, "%s does not have priority over %s\n", dslash, eslash);
    return 0;
  }
}

/// Stores root/dir/name in the empty or replaced cell `c` of `table`.
static void insert(struct table *table, struct cell *c,
                   const char *root, const char *dir, const char *name)
{
  int rlen = strlen(root);
  int dlen = strlen(dir);
  int nlen = strlen(name);

  int tlen = table->entries.len + rlen + 1 + dlen + 1 + nlen + 1;

  if (table->entries.cap < tlen)
  {
    if (LOG)
        fprintf(stderr, "add: growing buffer\n");
    while (table->entries.cap < tlen)
      table->entries.cap *= 2;
    table->entries.buffer = realloc(table->entries.buffer, table->entries.cap);
    if (!table->entries.buffer)
    {
      perror("realloc for growing buffer");
      abort();
    }
  }

  char *data = table->entries.buffer + table->entries.len;
  memmove(data, root, rlen);
  data += rlen;
  *data++ = '/';
  memmove(data, dir, dlen);
  data += dlen;
  *data++ = '/';
  memmove(data, name, nlen);
  data[nlen] = 0;

  c->offset = data - table->entries.buffer;
  table->entries.len = tlen;

  if (table->hash.count * 3 == cell_count(table) * 2)
    grow(table);
}

/// Adds a file to the hash table:
/// - if it is not a directory
/// - if it is already in the table:
///   rank the directories to decide which one to keep
///
/// @param profile The profile of the table.
/// @param root Root directory of the file.
/// @param dir Directory of the file.
/// @param name Name of the file.
static void add(struct profile *profile,
                const char *root,
                const char *dir,
                const char *name)
{
  struct table *table = &profile->table;
  for (const char *const *excluded = profile->excluded; *excluded; excluded++)
    if (has_component(dir, *excluded))
      return;

  bool has_dot = 0;
  for (const char *p = name; *p; p++)
  {
    if (*p == '.')
    {
      has_dot = 1;
      break;
    }
  }
  if (!has_dot)
  {
    if (0)
      fprintf(
          stderr,
          "add: skipping %s/%s/%s\n  (no dot: assuming it is a directory)\n",
          root, dir, name);
    return;
  }

  struct cell *c = lookup(table, name);
  if (c->offset != 0)
  {
    char *p = &table->entries.buffer[c->offset];
    while (p[-1])
      p -= 1;
    if (rank(profile->components, p, root, dir))
      fprintf(
          stderr,
          "add: %s/%s/%s shadows previous binding\n  (already having: %s)\n",
          root, dir, name, p);
    else
    {
      if (LOG)
        fprintf(stderr, "add: skipping %s/%s/%s\n  (already having: %s)\n",
                root, dir, name, p);
      return;
    }
  }
  else
  {
    table->hash.count += 1;
    if (LOG)
        fprintf(stderr, "add: adding %s\n", name);
  }

  insert(table, c, root, dir, name);
}

/// Processes a single line from an "ls-R" file, adding entries to the hash
/// table.
/// @param profile The profile of the table.
/// @param path Path to the file to process.
static void process_line(struct profile *profile, char *path)
{
  FILE *f = fopen(path, "rb");

  if (!f)
  {
    perror("Cannot open file");
    fprintf(stderr, "File: %s\n", path);
    return;
  }

  // Convert file path to directory path by replacing last '/' with '\0'
  char *slash = NULL;
  for (char *p = path; *p; p++)
    if (*p == '/')
      slash = p;

  if (slash)
    *slash = 0;

  char *sub = NULL;
  char *line = NULL;

  size_t cap = 0;
  ssize_t len;

  // Read each line from the file
  while ((len = read_line(&line, &cap, f)) != -1)
  {
    // (the line ends of Windows too: ls-R files written there)
    while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r'))
      line[--len] = '\0';

    // (empty lines, and the comments: the first line of ls-R)
    if (len == 0 || line[0] == '%')
      continue;

    // Handle subdirectory specification
    if (line[0] == '.' && line[len - 1] == ':')
    {
      if (line[len - 2] == '/')
        line[len - 2] = 0;
      else
        line[len - 1] = 0;
      free(sub);
      sub = strdup(line[1] == '/' ? line + 2 : line + 1);
      if (!sub)
      {
        perror("strdup");
        free(line);
        fclose(f);
        return;
      }
      continue;
    }

    // Add file to the table
    add(profile, path, sub ? sub : "", line);
  }

  free(sub);
  free(line);

  if (fclose(f) != 0)
  {
    perror("fclose");
  }
}

/* The trees without ls-R: walked */

// (deep enough for the TeX trees, and a bound for the cycles of links)
#define SCAN_DEPTH 32

struct scan
{
  struct profile *profile;
  const char *root;
  char dir[SYS_PATH_MAX]; // the directory below the root, "" at the top
  int depth;
};

// The entries of a directory, collected to be sorted: each is a byte, 'f'
// for a file or 'd' for a directory, then the name
struct scan_entries
{
  char **items;
  int count, cap;
};

static void scan_collect(void *ctx, const char *name, bool is_dir)
{
  struct scan_entries *e = ctx;
  // (hidden files and directories: not in ls-R either, as .git)
  if (name[0] == '.')
    return;
  if (e->count == e->cap)
  {
    e->cap = e->cap ? 2 * e->cap : 64;
    e->items = realloc(e->items, e->cap * sizeof *e->items);
    if (!e->items)
      abort();
  }
  size_t n = strlen(name);
  char *item = malloc(n + 2);
  if (!item)
    abort();
  item[0] = is_dir ? 'd' : 'f';
  memcpy(item + 1, name, n + 1);
  e->items[e->count++] = item;
}

// The files first, then the directories, each in the order of their names
// regardless of case, as ls -R in the usual locales
static int scan_order(const void *a, const void *b)
{
  const char *x = *(char *const *)a, *y = *(char *const *)b;
  if (x[0] != y[0])
    return x[0] == 'f' ? -1 : 1;
  int c = strcasecmp(x + 1, y + 1);
  return c ? c : strcmp(x + 1, y + 1);
}

// The files of [scan->dir], then its directories, in the order of ls-R
// (ls -R), which decides between the files of the same name and rank
static void scan_dir(struct scan *scan)
{
  char path[SYS_PATH_MAX];
  if (snprintf(path, sizeof path, "%s/%s", scan->root, scan->dir) >= (int)sizeof path)
    return;
  struct scan_entries e = {0};
  sys_list_dir(path, scan_collect, &e);
  if (e.count)
    qsort(e.items, e.count, sizeof *e.items, scan_order);
  size_t len = strlen(scan->dir);
  for (int i = 0; i < e.count; i++)
  {
    const char *name = e.items[i] + 1;
    if (e.items[i][0] == 'f')
      add(scan->profile, scan->root, scan->dir, name);
    // (the directory miktex of a root of MiKTeX: its programs, logs and
    // configuration, as xelatex.ini, not files of TeX)
    else if (len == 0 && strcmp(name, "miktex") == 0)
      ;
    else if (scan->depth < SCAN_DEPTH &&
             snprintf(scan->dir + len, sizeof scan->dir - len, "%s%s",
                      len ? "/" : "", name) < (int)(sizeof scan->dir - len))
    {
      scan->depth++;
      scan_dir(scan);
      scan->depth--;
    }
    scan->dir[len] = 0;
    free(e.items[i]);
  }
  free(e.items);
}

/// Calls `f` with each directory of `trees`, a list separated as PATH
static void each_tree(const char *trees,
                      void (*f)(void *ctx, const char *root), void *ctx)
{
  char sep = sys_path_list_separator();
  while (*trees)
  {
    const char *end = strchr(trees, sep);
    if (!end)
      end = trees + strlen(trees);
    // (without the !! of kpathsea: "search ls-R only")
    if (trees[0] == '!' && trees[1] == '!')
      trees += 2;
    size_t len = end - trees;
    // (without the final /)
    while (len > 1 && trees[len - 1] == '/')
      len--;
    if (len > 0 && len < SYS_PATH_MAX)
    {
      char root[SYS_PATH_MAX];
      memcpy(root, trees, len);
      root[len] = 0;
      f(ctx, root);
    }
    trees = *end ? end + 1 : end;
  }
}

static void scan_tree(void *profile, const char *root)
{
  struct scan *scan = calloc(1, sizeof *scan);
  if (!scan)
    abort();
  scan->profile = profile;
  scan->root = root;
  scan_dir(scan);
  free(scan);
}

/// Populate the table of `profile` with the files of `trees` (as
/// TEXPRESSO_TEXMF, a list of directories separated as PATH), by walking
/// them: for the trees without ls-R files.
static void scan_trees(struct profile *profile, const char *trees)
{
  each_tree(trees, scan_tree, profile);
}

/// The names of the files of the packages of MiKTeX, installed or not: the
/// files missed worth asking kpsewhich, which installs their package
static struct table packaged;
static bool packaged_read, packaged_found;

/// Adds the files of the packages listed in the manifests of a root of
/// MiKTeX, the lines run[]=texmf/DIR/NAME of its sections.
static void read_manifest(void *ctx, const char *root)
{
  (void)ctx;
  char path[SYS_PATH_MAX];
  if (snprintf(path, sizeof path, "%s/miktex/config/package-manifests.ini",
               root) >= (int)sizeof path)
    return;
  FILE *f = fopen(path, "rb");
  if (!f)
    return;
  packaged_found = 1;

  char *line = NULL;
  size_t cap = 0;
  ssize_t len;
  while ((len = read_line(&line, &cap, f)) != -1)
  {
    while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r'))
      line[--len] = '\0';
    if (strncmp(line, "run[]=", 6) != 0)
      continue;
    const char *name = strrchr(line, '/');
    name = name ? name + 1 : line + 6;
    struct cell *c = lookup(&packaged, name);
    if (c->offset == 0 && *name)
    {
      packaged.hash.count += 1;
      insert(&packaged, c, "", "", name);
    }
  }
  free(line);
  fclose(f);
}

/// Populate the table of `profile` by walking the trees of TEXMF, as
/// kpsewhich expands it: for a distribution without ls-R files (MiKTeX).
/// The files missed are then asked to kpsewhich.
static bool list_texmf_trees(struct profile *profile)
{
  FILE *p = popen("kpsewhich -var-brace-value=TEXMF", "r");
  if (!p)
  {
    perror("popen");
    return 0;
  }

  char *line = NULL;
  size_t cap = 0;
  ssize_t len = read_line(&line, &cap, p);
  pclose(p);

  while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r'))
    line[--len] = '\0';

  bool found = len > 0;
  if (found)
  {
    fprintf(stderr, "[info] no ls-R; walking the trees of TEXMF: %s\n", line);
    scan_trees(profile, line);
    init(&profile->misses);
    profile->ask_kpsewhich = 1;
    if (!packaged_read)
    {
      packaged_read = 1;
      init(&packaged);
      each_tree(line, read_manifest, NULL);
      if (packaged_found)
        fprintf(stderr, "[info] MiKTeX: %d files in its packages\n",
                packaged.hash.count);
    }
  }
  free(line);
  return found;
}

/// Populate the table of `profile` with all TeX Live files by parsing the
/// output of `kpsewhich --all -engine=xetex ls-R`, or by walking the trees of
/// TEXPRESSO_TEXMF if it is set.
/// @return `true` if successful, `false` otherwise.
static bool list_texlive_files(struct profile *profile)
{
  if (profile->loaded)
    return (profile->loaded == 1);

  profile->loaded = -1;

  init(&profile->table);

  const char *trees = getenv("TEXPRESSO_TEXMF");
  if (trees && *trees)
  {
    scan_trees(profile, trees);
    profile->loaded = 1;
    return 1;
  }

  char *line = NULL;
  size_t cap = 0;
  ssize_t len;
  int ret = 0;
  int ls_r = 0;

  FILE *p = popen("kpsewhich --all -engine=xetex ls-R", "r");
  if (!p)
  {
    perror("popen");
    return 0;
  }

  while ((len = read_line(&line, &cap, p)) != -1)
  {
    if (LOG)
    {
      fprintf(stderr, "Retrieved line of length %zd:\n", len);
      fwrite(line, len, 1, stdout);
    }

    // Remove the line end (with the \r of Windows, if popen does not)
    while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r'))
      line[--len] = '\0';

    if (len == 0)
      continue;

    process_line(profile, line);
    ls_r++;
  }

  free(line);

  ret = pclose(p);
  if (ret == -1)
    perror("pclose");
  else if (ret > 0 && ls_r > 0)
    fprintf(stderr, "Exit code: %d\n", ret);
  else if (ls_r > 0)
    profile->loaded = 1;
  else if (list_texmf_trees(profile))
    profile->loaded = 1;

  return (profile->loaded == 1);
}

/// Retrieves the file size and modification time for a given path.
/// size and mtime are set to -1 if file does not exist.
///
/// @param path The path to the file.
/// @param size Pointer to store the file size.
/// @param mtime Pointer to store the modification time.
static void stat_path(const char *path, int *size, int *mtime)
{
  struct stat st;
  if (path && stat(path, &st) == 0)
  {
    *size = st.st_size;
    *mtime = st.st_mtime;
  }
  else
  {
    *size = -1;
    *mtime = -1;
  }
}

// The names given to the shell: those of the files of the TeX trees
static bool shell_safe_name(const char *name)
{
  if (!*name || *name == '-')
    return 0;
  for (const char *p = name; *p; p++)
    if (!((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') ||
          (*p >= '0' && *p <= '9') || strchr("._-+", *p)))
      return 0;
  return 1;
}

/// Looks up a file missed by the table with kpsewhich (which installs the
/// package of the file if the distribution does so), and adds what it finds
/// to the table, or the name to the misses.
static const char *ask_kpsewhich(struct profile *profile, const char *name)
{
  // (MiKTeX: only the files of its packages)
  if (packaged_found && lookup(&packaged, name)->offset == 0)
    return NULL;
  struct cell *c = lookup(&profile->misses, name);
  if (c->offset != 0 || !shell_safe_name(name))
    return NULL;

  char command[1024];
  snprintf(command, sizeof command, "kpsewhich -engine=%s %s",
           profile->engine, name);
  FILE *p = popen(command, "r");
  if (!p)
  {
    perror("popen");
    return NULL;
  }
  char *line = NULL;
  size_t cap = 0;
  ssize_t len = read_line(&line, &cap, p);
  pclose(p);
  while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r'))
    line[--len] = '\0';

  // The file found, as root/dir/name with its directory as root (kpsewhich
  // can find it in another case, on Windows: the same file)
  char *slash = len > 0 ? strrchr(line, '/') : NULL;
  if (slash && strcasecmp(slash + 1, name) == 0)
  {
    fprintf(stderr, "[info] kpsewhich: %s is %s\n", name, line);
    *slash = '\0';
    struct cell *c = lookup(&profile->table, name);
    profile->table.hash.count += 1;
    insert(&profile->table, c, line, "", name);
    free(line);
    return find(&profile->table, name);
  }

  free(line);
  fprintf(stderr, "[info] kpsewhich: no %s\n", name);
  c = lookup(&profile->misses, name);
  profile->misses.hash.count += 1;
  insert(&profile->misses, c, "", "", name);
  return NULL;
}

/// Finds the path of a TeX Live file and optionally records its dependency.
/// @param name Name of the file to find.
/// @param record_dependency File pointer to record dependency information.
/// @return The path to the file.
static const char *profile_file_path(struct profile *profile, const char *name,
                                     FILE *record_dependency)
{
  if (!list_texlive_files(profile))
  {
    fprintf(stderr, "TeXlive is not available\n");
    return NULL;
  }

  const char *path = find(&profile->table, name);
  if (!path && profile->ask_kpsewhich)
    path = ask_kpsewhich(profile, name);

  if (record_dependency)
  {
    int size, mtime;
    stat_path(path, &size, &mtime);
    fprintf(record_dependency, "%s\n%d:%d\n", name, size, mtime);
  }
  return path;
}

const char *texlive_file_path(const char *name, FILE *record_dependency)
{
  return profile_file_path(&xetex_profile, name, record_dependency);
}

const char *texlive_luatex_file_path(const char *name, FILE *record_dependency)
{
  return profile_file_path(&luatex_profile, name, record_dependency);
}

static void profile_list_files(struct profile *profile,
                               void (*f)(void *opaque, const char *name), void *opaque)
{
  if (!list_texlive_files(profile))
    return;
  struct table *table = &profile->table;
  for (int i = 0; i < (1 << table->hash.pow); i++)
    if (table->hash.cells[i].offset != 0)
      f(opaque, &table->entries.buffer[table->hash.cells[i].offset]);
}

void texlive_list_files(void (*f)(void *opaque, const char *name), void *opaque)
{
  profile_list_files(&xetex_profile, f, opaque);
}

void texlive_luatex_list_files(void (*f)(void *opaque, const char *name), void *opaque)
{
  profile_list_files(&luatex_profile, f, opaque);
}

/// Checks if the recorded dependencies are still valid.
/// @param record File pointer containing recorded dependencies.
/// @return `true` if all dependencies are valid, `false` otherwise.
static bool profile_check_dependencies(struct profile *profile, FILE *record)
{
  if (!list_texlive_files(profile))
    return 0;
  char name[1024];
  int size, mtime;

  while (fscanf(record, "%1023[^\n]\n%d:%d\n", name, &size, &mtime) == 3)
  {
    int size2, mtime2;
    stat_path(find(&profile->table, name), &size2, &mtime2);
    if (size != size2 || mtime != mtime2)
      return 0;
  }
  return 1;
}

bool texlive_check_dependencies(FILE *record)
{
  return profile_check_dependencies(&xetex_profile, record);
}

bool texlive_luatex_check_dependencies(FILE *record)
{
  return profile_check_dependencies(&luatex_profile, record);
}

/// Lists all available texlive files.
/// @return 1 if successful, 0 otherwise.
bool texlive_available(void)
{
  return (list_texlive_files(&xetex_profile) == 1);
}
