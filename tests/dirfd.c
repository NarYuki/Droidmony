// Static arm64 probe for a pivoted app namespace (issue #112).
// Use a scratch root with /data/storage/el2/base an empty placeholder,
// /data/storage/el2/other/base an ordinary directory, and bind a directory
// containing haps/ onto /data/storage/el2/base before entering the namespace.
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

static int same(int a, int b) {
    struct stat x, y;
    return !fstat(a, &x) && !fstat(b, &y) && x.st_dev == y.st_dev && x.st_ino == y.st_ino;
}

int main(void) {
    int flags = O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW;
    int parent = openat(AT_FDCWD, "/data/storage/el2", flags);
    int expected = openat(AT_FDCWD, "/data/storage/el2/base/haps", flags);
    if (parent < 0 || expected < 0) return 1;
    int base = openat(parent, "base", flags);
    if (base < 0 || fcntl(base, F_GETFD) != FD_CLOEXEC) return 2;
    if (!same(expected, openat(base, "haps", flags))) return 3;
    if (!same(base, openat(parent, "base", O_PATH | O_DIRECTORY))) return 4;
    int other = openat(parent, "other", flags);
    int ordinary = openat(other, "base", flags);
    if (ordinary < 0 || same(base, ordinary)) return 5;
    if (close(parent) || openat(parent, "base", flags) >= 0 || errno != EBADF) return 6;
    return 0;
}
