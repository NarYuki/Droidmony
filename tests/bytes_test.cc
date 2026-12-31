#include "../runtime/bytes.h"
#include <cassert>
#include <initializer_list>
#include <cstdio>
#include <cstring>
#include <sys/mman.h>
#include <unistd.h>

int main() {
    const auto size = static_cast<size_t>(sysconf(_SC_PAGESIZE));
    assert(size >= 4096 && size <= 65536);
    unsigned char* pages = static_cast<unsigned char*>(mmap(nullptr,8*size,
        PROT_NONE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0));
    assert(pages != MAP_FAILED);
    auto* src = pages + size;
    auto* dst = pages + 4*size;
    auto* ref = pages + 6*size;
    for (auto p : {src,dst,ref}) assert(!mprotect(p,size,PROT_READ|PROT_WRITE));
    for (size_t i=0;i<size;++i) src[i] = (i*19 + 11) & 255;
    assert(!mprotect(src,size,PROT_READ));
    for (size_t i=0;i<8;++i) {
        for (size_t n=0;n<=size;n+= n<128?1:29) {
            size_t prefix = (size - n < i) ? 0 : i;
            size_t tail = size - n;
            memset(dst,0x7d,size);
            memset(ref,0x7d,size);
            memcpy(ref+prefix,src+tail,n);
            assert(msh_memory::copy(dst+prefix,src+tail,n)==dst+prefix);
            assert(!memcmp(dst,ref,size));
            memcpy(ref+tail,src+prefix,n);
            assert(msh_memory::copy(dst+tail,src+prefix,n)==dst+tail);
            assert(!memcmp(dst,ref,size));
            int color = int(n*71+i)-144;
            memset(ref+tail,color,n);
            assert(msh_memory::fill(dst+tail,color,n)==dst+tail);
            assert(!memcmp(dst,ref,size));
        }
    }
    msh_memory::fill(dst,0x82,size);
    msh_memory::copy(dst,src,size);
    assert(!memcmp(dst,src,size));
    assert(!munmap(pages,8*size));
    puts("Runtime bytes: every alignment, tails, read-only input and guard pages OK");
}
