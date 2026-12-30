// Host: clang++ -std=c++17 -pthread tests/metadata_test.cc && ./a.out
// Also runs as a standalone C++ program with the guest libc. No GPU required.
#include "../drivers/display/metadata.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/wait.h>

using msh_buffer::Mapping;
struct Handle {
    int fd;
    uint32_t reserveFds, reserveInts;
    int reserve[2];
};

static void check(bool pass, const char* name) {
    if (!pass) { fprintf(stderr, "FAIL %s (errno %d)\n", name, errno); _exit(1); }
}

static void pass_fd(int socket, Handle *h, bool send) {
    int fds[2] = {h->fd, h->reserve[0]};
    iovec io{&h->reserve[1], sizeof(int)};
    alignas(cmsghdr) char control[CMSG_SPACE(sizeof(fds))]{};
    msghdr msg{};
    msg.msg_iov = &io;
    msg.msg_iovlen = 1;
    msg.msg_control = control;
    msg.msg_controllen = sizeof(control);
    if (send) {
        auto *c = CMSG_FIRSTHDR(&msg);
        c->cmsg_level = SOL_SOCKET;
        c->cmsg_type = SCM_RIGHTS;
        c->cmsg_len = CMSG_LEN(sizeof(fds));
        memcpy(CMSG_DATA(c), fds, sizeof(fds));
        check(sendmsg(socket, &msg, 0) == sizeof(int), "send descriptors");
    } else {
        check(recvmsg(socket, &msg, 0) == sizeof(int), "receive descriptors");
        auto *c = CMSG_FIRSTHDR(&msg);
        check(c && c->cmsg_level == SOL_SOCKET && c->cmsg_type == SCM_RIGHTS &&
              c->cmsg_len == CMSG_LEN(sizeof(fds)), "both descriptors present");
        memcpy(fds, CMSG_DATA(c), sizeof(fds));
        h->fd = fds[0];
        h->reserve[0] = fds[1];
    }
}

static void *increment(void *data) {
    for (int i = 0; i < 200; ++i) {
        Mapping map(*static_cast<Handle*>(data));
        check(map.m, "valid mapping");
        ++map.m->e[0].key;
    }
    return nullptr;
}

static void pair(Handle &h) {
    pthread_t worker;
    check(pthread_create(&worker, nullptr, increment, &h) == 0, "create worker");
    increment(&h);
    check(pthread_join(worker, nullptr) == 0, "join worker");
}

static void reap(pid_t child) {
    int status;
    check(waitpid(child, &status, 0) == child && WIFEXITED(status) &&
          WEXITSTATUS(status) == 0, "child exit");
}

int main() {
    alarm(25);
    // The pixel file is deliberately too small for metadata, with no spare pages.
    Handle h{memfd_create("pixels", MFD_CLOEXEC), 1, 1,
             {msh_buffer::allocate_metadata(), msh_buffer::tag}};
    check(h.fd >= 0 && h.reserve[0] >= 0, "allocate files");
    check(write(h.fd, "RGBA", 4) == 4, "mark pixels");
    check(ftruncate(h.reserve[0], 0) == -1, "size is immutable");
    Handle bad = h;
    bad.reserveFds = 0;
    check(!Mapping(bad).m, "missing descriptor");
    bad = h;
    bad.reserve[1] = 0;
    check(!Mapping(bad).m, "incorrect tag");
    bad = h;
    bad.reserve[0] = dup(h.fd);
    check(!Mapping(bad).m, "pixel file cannot masquerade as metadata");
    close(bad.reserve[0]);
    int sockets[2];
    check(!socketpair(AF_UNIX, SOCK_SEQPACKET, 0, sockets), "socket pair");
    pid_t child = fork();
    check(child >= 0, "fork");
    if (!child) {
        close(sockets[0]);
        close(h.fd);
        close(h.reserve[0]);
        h.reserve[1] = 0;
        pass_fd(sockets[1], &h, false);
        pair(h);
        _exit(0);
    }
    close(sockets[1]);
    pass_fd(sockets[0], &h, true);
    close(sockets[0]);
    pair(h);
    reap(child);
    child = fork();
    check(child >= 0, "fork lock holder");
    if (!child) {
        Mapping map(h);
        check(map.m && map.m->e[0].key == 800, "atomic updates");
        _exit(0);  // Intentionally skip the destructor with the metadata lock held.
    }
    reap(child);
    {
        Mapping map(h);
        check(map.m && map.m->e[0].key == 800, "owner exit releases lock");
    }
    char pixel[4];
    check(pread(h.fd, pixel, 4, 0) == 4 && !memcmp(pixel, "RGBA", 4), "pixels untouched");
    close(h.fd);
    close(h.reserve[0]);
    puts("metadata OK: SCM_RIGHTS, 800 concurrent updates, owner exit, intact pixels");
    return 0;
}
