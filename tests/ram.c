// runtime/ram.cc on the phone, without HarmonyOS: a program in the runtime that keeps 64 MB and does nothing. Is the memory sent away, does it come back whole, was a wait disturbed?
//   $NDKBIN/aarch64-linux-android31-clang -static tests/ram.c -o build/ramtest; into /data/local/tmp/r/root/ramtest, a limit of 10 into root/data/local/ram_limit; then `msh -d ROOT &` and `msh 1ROOT /ramtest ramtest`
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>
static int word, woken, broken;
static long kb(const char *k) { FILE *f = fopen("/proc/self/status", "r"); char l[256]; long v = -1; while (f && fgets(l, 256, f)) if (!strncmp(l, k, strlen(k))) sscanf(l + strlen(k) + 1, "%ld", &v); if (f) fclose(f); return v; }
static void *waits(void *x) { while (!__atomic_load_n(&word, __ATOMIC_ACQUIRE)) { if (syscall(SYS_futex, &word, 0, 0, 0, 0, 0) && errno != EAGAIN) broken++; woken++; } return 0; }
int main(void) {
  size_t n = 64 << 20; long *p = mmap(0, n, 3, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); for (size_t i = 0; i < n / 8; i++) p[i] = i * 2654435761u;
  pthread_t t; pthread_create(&t, 0, waits, 0); int cut = 0; long most = 0;
  for (int s = 0; s < 12; s++) { struct timespec d = {1, 0}; if (nanosleep(&d, 0)) cut++; long w = kb("VmSwap"); if (w > most) most = w; }
  int early = woken; size_t bad = 0; for (size_t i = 0; i < n / 8; i++) bad += p[i] != (long)(i * 2654435761u);
  __atomic_store_n(&word, 1, __ATOMIC_RELEASE); syscall(SYS_futex, &word, 1, 1, 0, 0, 0); pthread_join(t, 0);
  printf("%s: %ld MB were in swap, %zu words wrong, waits broken %d, woken early %d, sleeps cut short %d\n", most > 50000 && !bad && !broken && !early && !cut ? "ok" : "BAD", most / 1024, bad, broken, early, cut); fflush(stdout); return 0; }
