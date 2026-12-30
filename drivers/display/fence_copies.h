// The phone display service copies the VDI results into its parcel. It
// does not close the VDI copies. Pending Android sync_files must stay
// alive for that copy, but must not accumulate for the entire boot.
#pragma once
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>

namespace msh_gpu {
class FenceCopies {
    // Linux UAPI F_DUPFD_QUERY (since 6.10). Some guest headers predate it.
#ifdef F_DUPFD_QUERY
    static constexpr int query=F_DUPFD_QUERY;
#else
    static constexpr int query=1024+3;
#endif
    // A commit, up to 64 release fences, and a few repeat queries.
    int handles[80]{};
    unsigned count=0;

    static bool same(int reference,int copy) {
        int result;
        do result=fcntl(reference,query,copy); while (result<0 && errno==EINTR);
        return result==1;
    }
public:
    static bool supported(int fd) { return fd>=0 && same(fd,fd); }

    // Callers hold the display mutex. The original belongs to the ticket
    // and remains open through retire(). The parcel owns independent fds.
    int issue(int original) {
        if(count==sizeof(handles)/sizeof(*handles))return -1;
        int fd=fcntl(original,F_DUPFD_CLOEXEC,3);
        if(fd>=0)handles[count++]=fd;
        return fd;
    }
    // Retire a completed ticket when its slot is reused 16 frames later.
    // Protect numbers that a different service version closed and reused.
    // Do not infer identity from sync_file names or status flags.
    void retire(int original) {
        while(count){
            int fd=handles[--count];
            if(same(original,fd))close(fd);
        }
    }
};
}
