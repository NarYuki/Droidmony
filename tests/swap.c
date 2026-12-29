// runtime/swap.cc on the phone, without HarmonyOS: threads that wait in every usual way while the memory of the program goes into the container's own file. Does it leave RAM, is all of it right afterwards, does nobody notice?
//   built and started like tests/ram.c, with 1 in root/data/local/swap_file as well
#define _GNU_SOURCE
#include <errno.h>
#include <poll.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/epoll.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#define MB (1ul << 20)
static int stop, woke[8], word, pi[2], so[2], ep; static const char *names[] = {"epoll", "read", "futex", "futex timed", "poll", "recv", "nanosleep", "busy"};
static long kb(const char *k) { FILE *f = fopen("/proc/self/status", "r"); char l[256]; long v = -1; while (f && fgets(l, 256, f)) if (!strncmp(l, k, strlen(k))) sscanf(l + strlen(k) + 1, "%ld", &v); if (f) fclose(f); return v; }
static int files(void) { FILE *f = fopen("/proc/self/maps", "r"); char l[600]; int n = 0; while (f && fgets(l, 600, f)) n += strstr(l, "/run/swap/") != 0; if (f) fclose(f); return n; }
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }
static void *waits(void *x) { long k = (long)x; char b[8]; struct epoll_event e; struct pollfd p = {pi[0], POLLIN, 0};
  while (!stop) { int r = 0; double at = now(); switch (k) {
    case 0: r = epoll_wait(ep, &e, 1, -1); break; case 1: r = read(pi[0], b, 1); break; case 2: r = syscall(SYS_futex, &word, 128, 0, 0, 0, 0); break;
    case 3: { struct timespec t = {3, 0}; r = syscall(SYS_futex, &word, 128, 0, &t, 0, 0); if (r < 0 && errno == ETIMEDOUT && now() - at > 2.9) continue; break; }
    case 4: r = poll(&p, 1, -1); break; case 5: r = recv(so[0], b, 1, 0); break; case 6: { struct timespec t = {2, 0}; r = nanosleep(&t, 0); if (!r && now() - at > 1.9) continue; break; } }
    if (!stop) { woke[k]++; printf("%s: %d, errno %d after %.2f s\n", names[k], r, errno, now() - at); } } return 0; }
static size_t wrong(unsigned *p, size_t n, unsigned seed) { size_t bad = 0; for (size_t i = 0; i < n / 4; i++) bad += p[i] != (unsigned)(i * 2654435761u ^ seed); return bad; }
static void fill(unsigned *p, size_t n, unsigned seed) { for (size_t i = 0; i < n / 4; i++) p[i] = i * 2654435761u ^ seed; }
static int bad; static void is(const char *w, int ok) { printf("%s %s\n", ok ? "ok  " : "BAD ", w); bad += !ok; }
static void *area(size_t n) { return mmap(0, n, 3, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); }
int main(void) { setvbuf(stdout, 0, _IOLBF, 0); pipe(pi); socketpair(AF_UNIX, SOCK_STREAM, 0, so); ep = epoll_create1(0); struct epoll_event e = {EPOLLIN}; epoll_ctl(ep, EPOLL_CTL_ADD, pi[0], &e);
  unsigned *a = area(40 * MB), *b = area(8 * MB), *c = area(8 * MB), *z = area(64 * MB); munmap((char *)b + 8 * MB, 0); fill(a, 40 * MB, 1); fill(b, 8 * MB, 2); fill(c, 8 * MB, 3); z[5 * MB] = 77; void *small[2000]; for (int i = 0; i < 2000; i++) memset(small[i] = malloc(700), i, 700);
  pthread_t t[7]; for (long i = 0; i < 7; i++) pthread_create(&t[i], 0, waits, (void *)i); long before = kb("VmRSS"); int n = 0; for (int s = 0; s < 14 && !n; s++) { sleep(1); n = files(); } sleep(1); long after = kb("VmRSS"); printf("     RAM %ld -> %ld MB, swap %ld MB, %d places in files\n", before / 1024, after / 1024, kb("VmSwap") / 1024, n);
  is("the memory went into the file", n >= 1 && after < before - 30000); int w = 0; for (int i = 0; i < 7; i++) w += woke[i]; is("nobody was woken", !w);
  is("40 MB are right", !wrong(a, 40 * MB, 1)); is("an almost empty place too", z[5 * MB] == 77 && !z[0] && !z[9 * MB]); int m = 0; for (int i = 0; i < 2000; i++) for (int j = 0; j < 700; j++) m += ((unsigned char *)small[i])[j] != (unsigned char)i; is("the heap too", !m);
  fill(a, 4 * MB, 9); is("written again", !wrong(a, 4 * MB, 9)); madvise((char *)a + MB, 2 * MB, MADV_DONTNEED); m = 0; for (size_t i = MB / 4; i < 3 * MB / 4; i++) m += a[i] != 0; is("given back: zero", !m); is("beside it nothing changed", a[MB / 4 - 1] == (unsigned)((MB / 4 - 1) * 2654435761u ^ 9) && a[3 * MB / 4] == (unsigned)((3 * MB / 4) * 2654435761u ^ 9));
  unsigned *g = mremap(b, 8 * MB, 24 * MB, MREMAP_MAYMOVE); m = g == MAP_FAILED; if (!m) { is("grown: the old part", !wrong(g, 8 * MB, 2)); for (size_t i = 2 * MB; i < 6 * MB; i++) m += g[i] != 0; g[6 * MB - 1] = 5; madvise(g, 24 * MB, MADV_DONTNEED); for (size_t i = 0; i < 6 * MB; i += 512) m += g[i] != 0; } is("grown: the new part is empty, given back: zero", !m);
  int st = 1; pid_t k = fork(); if (!k) { size_t x = wrong(c, 8 * MB, 3); fill(c, 8 * MB, 4); usleep(300000); _exit(x || wrong(c, 8 * MB, 4)); } usleep(100000); is("a child's writing is not seen", !wrong(c, 8 * MB, 3)); c[0] = 1; waitpid(k, &st, 0); is("the child saw the right thing", !st);
  double at = now(); { char *q = area(32 * MB); memset(q, 0, 32 * MB); for (int i = 0; i < 5; i++) { q = mremap(q, (32 + i) * MB, (33 + i) * MB, MREMAP_MAYMOVE); is("grows again and again", q != MAP_FAILED); if (q == MAP_FAILED) break; q[(33 + i) * MB - 1] = 1; } } fill(a, 40 * MB, 6); int again = 0; for (int s = 0; s < 1; s++) sleep(1); (void)again; is("all written anew", !wrong(a, 40 * MB, 6)); (void)at;
  stop = 1; printf("%s\n", bad ? "BAD" : "all right"); _exit(bad != 0); }
