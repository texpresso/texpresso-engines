/* The random walk of LuaTeX: the compartment's main, luatex_main, resumable at
   main_control:big_switch, runs in steps of RETCON_STEPS passes (1000).
   Run the document once, recording the hashes of the files and of the
   compartment after each step, then make RETCON_WALKS (20) walks to random
   steps (seed RETCON_SEED), each one backtracking to the last checkpoint
   before its target, checking the state at each step (unless
   RETCON_HASH=0) and taking a checkpoint at the end; the first checkpoint
   is taken after RETCON_START steps (1). Finally, run to the end and
   commit the files of this last run. The compartment's exit ends a step, by
   retcon_trail_exit; the driver then exits with its status.
   RETCON_KEEP=K: at most K live checkpoints, older ones dropped first (see
   thin). RETCON_GCYOUNG=1: a minor collection of Lua at the end of each
   step, as the driver of the app does before its checkpoints
   (lua_gcyoung, lua53-gengc.patch): at each step, so that the replays
   collect where the first run did. */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>
#include <signal.h>
#ifdef __linux__
#include <malloc.h>
#include <ucontext.h>
#endif
#include "retcon_trail.h"
#include "retcon_io.h"

int luatex_main(int argc, char **argv);
struct lua_State;
extern struct lua_State *Luas;
void lua_gcyoung(struct lua_State *L);
static int gcyoung;
size_t retcon_trail_logged(void);
size_t retcon_trail_length(void);
int main(int argc, char **argv);

/* The contexts of the macro calls, given as they are numbered (with
   CLOCK=1, retcon_clock.h): not kept here (INPUT_CLOCK_TRACE writes them) */
void ttstub_input_clock_call(unsigned id, unsigned parent, unsigned tag)
{
  (void)id, (void)parent, (void)tag;
}

static int argc_;
static char **argv_;
static long total;
static unsigned long long *file_hashes, *compartment_hashes;
static int mismatches, compartment_mismatches, hashing = 1;

/* RETCON_DUMP=N: the regions after step N, in N.first and N.replay */
static void dump(long at, const char *run)
{
  const char *e = getenv("RETCON_DUMP");
  if (!e || atol(e) != at) return;
  char name[64];
  snprintf(name, sizeof name, "%ld.%s", at, run);
  FILE *f = fopen(name, "w");
  fprintf(f, "main %p\n", (void *)main);
  retcon_trail_dump(f);
  fclose(f);
  /* RETCON_DUMP_SERIALS=A,B...: the words of these regions, in N.RUN.words */
  const char *serials = getenv("RETCON_DUMP_SERIALS");
  if (!serials) return;
  f = fopen(name, "r");
  snprintf(name, sizeof name, "%ld.%s.words", at, run);
  FILE *w = fopen(name, "w");
  char line[256];
  while (fgets(line, sizeof line, f)) {
    unsigned long long serial, start;
    size_t len;
    if (sscanf(line, "%llu %llx %zu", &serial, &start, &len) != 3) continue;
    char key[32];
    snprintf(key, sizeof key, ",%llu,", serial);
    char list[512];
    snprintf(list, sizeof list, ",%s,", serials);
    if (!strstr(list, key)) continue;
    for (size_t i = 0; i + 8 <= len; i += 8)
      fprintf(w, "%llu +%zu %016llx\n", serial, i, *(unsigned long long *)(start + i));
  }
  fclose(w);
  fclose(f);
}

/* The live checkpoints, in the order of their steps */
enum { MAX = 4096 };
static struct { retcon_checkpoint_t c; long at; } cps[MAX];
static int n, keep;

/* Drop checkpoints while more than [keep] are live: the one, neither the
   first nor the last, whose loss makes the smallest gap for its age, so
   that the gaps grow with the distance to the last */
static void thin(void)
{
  while (keep >= 2 && n > keep) {
    int best = 1;
    double score = 0;
    for (int i = 1; i < n - 1; i++) {
      double s = (double)(cps[i + 1].at - cps[i - 1].at) / (cps[n - 1].at - cps[i].at + 1);
      if (i == 1 || s < score) best = i, score = s;
    }
    retcon_trail_drop(cps[best].c);
    for (int i = best; i < n - 1; i++) cps[i].c = cps[i + 1].c - 1, cps[i].at = cps[i + 1].at;
    n--;
  }
}

/* A checkpoint the trail dropped, packing them */
static void dropped(retcon_checkpoint_t c)
{
  int i = 0;
  while (i < n && cps[i].c != c) i++;
  for (; i < n - 1; i++) cps[i].c = cps[i + 1].c - 1, cps[i].at = cps[i + 1].at;
  n--;
}

static void take(long at)
{
  /* which may drop some */
  retcon_checkpoint_t c = retcon_trail_checkpoint();
  cps[n].c = c, cps[n++].at = at;
  thin();
}

/* The stack below the driver, cleared before each step: the compartment copies
   uninitialized bytes from it (the padding of structures) into its memory,
   which the hash would see; what the driver ran before (checkpoints
   dropped or not) would change them */
__attribute__((noinline)) static void scrub(void)
{
  volatile char b[1 << 18];
  memset((char *)b, 0, sizeof b);
}

__attribute__((noinline)) static int step(long at)
{
  scrub();
  int r = luatex_main(argc_, argv_);
  if (gcyoung && Luas && retcon_trail_is_suspended())
    lua_gcyoung(Luas);
  if (hashing && at < total && retcon_io_hash() != file_hashes[at]) {
    fprintf(stderr, "walk: the files differ at step %ld\n", at);
    mismatches++;
  }
  int bad = hashing && at < total && retcon_trail_hash() != compartment_hashes[at];
  if (bad && compartment_mismatches++ < 5)
    fprintf(stderr, "walk: the compartment differs at step %ld\n", at);
  /* the replay that differs, or the last one */
  static int dumped_bad;
  if (!dumped_bad) dump(at, "replay");
  if (bad && getenv("RETCON_DUMP") && atol(getenv("RETCON_DUMP")) == at) dumped_bad = 1;
  return r;
}

static int finish(void)
{
  if (getenv("RETCON_VERBOSE"))
    fprintf(stderr, "walk: %zu words logged, %zu trail entries\n",
            retcon_trail_logged(), retcon_trail_length());
  int status = 0;
  if (!retcon_trail_exited(&status))
    fprintf(stderr, "walk: the compartment returned without exiting\n");
  return status;
}

/* RETCON_STATS=1: the memory after the first run (2: and after the walks) */
static void stats(void)
{
  retcon_trail_stats(stderr);
#ifdef __linux__
  struct mallinfo2 m = mallinfo2();
  fprintf(stderr, "libc heap: %.1f MB in use, %.1f MB mapped\n",
          m.uordblks / 1048576.0, m.hblkhd / 1048576.0);
  FILE *f = fopen("/proc/self/status", "r");
  char line[256];
  while (f && fgets(line, sizeof line, f))
    if (!strncmp(line, "VmRSS", 5) || !strncmp(line, "VmHWM", 5)) fputs(line, stderr);
  if (f) fclose(f);
#endif
}

/* RETCON_PROFILE=FILE: the program counter every millisecond of CPU time,
   written to FILE at exit with the address of main (Linux, x86-64) */
#if defined(__linux__) && defined(__x86_64__)
static unsigned long *samples;
static size_t sample_count, sample_cap = 1 << 22;

static void on_prof(int sig, siginfo_t *si, void *ctx)
{
  (void)sig; (void)si;
  if (sample_count < sample_cap)
    samples[sample_count++] = ((ucontext_t *)ctx)->uc_mcontext.gregs[REG_RIP];
}

static void write_profile(void)
{
  FILE *f = fopen(getenv("RETCON_PROFILE"), "w");
  fprintf(f, "main %p\n", (void *)main);
  for (size_t i = 0; i < sample_count; i++) fprintf(f, "%lx\n", samples[i]);
  fclose(f);
}

static void start_profile(void)
{
  if (!getenv("RETCON_PROFILE")) return;
  samples = malloc(sample_cap * sizeof *samples);
  struct sigaction sa = { 0 };
  sa.sa_sigaction = on_prof;
  sa.sa_flags = SA_SIGINFO | SA_RESTART;
  sigaction(SIGPROF, &sa, NULL);
  struct itimerval t = { { 0, 1000 }, { 0, 1000 } };
  setitimer(ITIMER_PROF, &t, NULL);
  atexit(write_profile);
}
#else
static void start_profile(void) {}
#endif

int main(int argc, char **argv)
{
  argc_ = argc, argv_ = argv;
  start_profile();
  const char *e = getenv("RETCON_STEPS");
  long steps = e ? atol(e) : 1000;
  e = getenv("RETCON_WALKS");
  int walks = e ? atoi(e) : 20;
  e = getenv("RETCON_HASH");
  hashing = !e || atoi(e);
  e = getenv("RETCON_SEED");
  srand(e ? atoi(e) : 1);
  e = getenv("RETCON_START");
  long start = e ? atol(e) : 1;
  e = getenv("RETCON_EVERY");
  long every = e ? atol(e) : 0;
  e = getenv("RETCON_KEEP");
  keep = e ? atoi(e) : 0;
  e = getenv("RETCON_GCYOUNG");
  gcyoung = e && atoi(e);

  struct timeval clock = { 1700000000, 0 };
  retcon_io_set_clock(&clock);
  retcon_trail_set_step_limit(steps);
  retcon_trail_on_drop(dropped);
  size_t cap = 0;
  do {
    /* RETCON_EVERY=K: also a checkpoint every K steps after the first,
       while there is room */
    if (total == start || (every && total > start && (total - start) % every == 0 && n < MAX))
      take(total);
    if (total == cap) {
      cap = 2 * cap + 1024;
      file_hashes = realloc(file_hashes, cap * sizeof *file_hashes);
      compartment_hashes = realloc(compartment_hashes, cap * sizeof *compartment_hashes);
    }
    /* through step, as in the replays: the C stack is at the same addresses,
       which Lua's cache of C strings depends on */
    struct timespec t0, t1;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    step(total);
    clock_gettime(CLOCK_MONOTONIC, &t1);
    if (getenv("RETCON_TIMES"))
      fprintf(stderr, "time %ld %.3f\n", total, (t1.tv_sec - t0.tv_sec) * 1e3 + (t1.tv_nsec - t0.tv_nsec) / 1e6);
    file_hashes[total] = hashing ? retcon_io_hash() : 0;
    compartment_hashes[total] = hashing ? retcon_trail_hash() : 0;
    dump(total++, "first");
  } while (retcon_trail_is_suspended());
  if (getenv("RETCON_STATS")) stats();

  /* the state after [at] steps is checked at index [at - 1] */
  if (n == 0) {
    fprintf(stderr, "walk: the document ends before step %ld\n", start);
    exit(finish());
  }
  for (int w = 0; w < walks; w++) {
    long target = start + rand() % (total - start);
    while (cps[n - 1].at > target)
      retcon_trail_release(cps[--n].c);
    retcon_trail_backtrack(cps[n - 1].c);
    for (long at = cps[n - 1].at; at < target; at++) {
      step(at);
      if (!retcon_trail_is_suspended()) {
        fprintf(stderr, "walk: the engine stopped at step %ld of %ld\n", at + 1, total);
        exit(3);
      }
    }
    if (n < MAX)
      take(target);
    if (getenv("RETCON_VERBOSE"))
      fprintf(stderr, "walk %d: to step %ld, from step %ld\n", w, target, cps[n - 2].at);
  }

  retcon_trail_backtrack(cps[n - 1].c);
  long at = cps[n - 1].at;
  do step(at++);
  while (retcon_trail_is_suspended());
  if (at != total) {
    fprintf(stderr, "walk: the last run took %ld steps, not %ld\n", at, total);
    mismatches++;
  }
  /* RETCON_STATS=2: also after the walks */
  if (getenv("RETCON_STATS") && atoi(getenv("RETCON_STATS")) == 2) stats();
  retcon_trail_release(cps[0].c);
  fprintf(stderr, "walk: %ld steps, %d walks, %d mismatches of the files, %d of the compartment\n",
          total, walks, mismatches, compartment_mismatches);
  if (mismatches) _exit(3);
  exit(finish());
}
