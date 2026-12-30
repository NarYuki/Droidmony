// Bring up the APK's real Android allocator without starting a guest OS.
// Run from a disposable shell directory alongside libscreen.so and msh.
#include <stdio.h>
#include <unistd.h>
#include <dlfcn.h>
int main(int argc, char **argv) {
    if (argc!=2) return 1;
    auto handle=dlopen(argv[1], RTLD_NOW);
    if(!handle){fprintf(stderr,"%s\n",dlerror());return 2;}
    auto listen=reinterpret_cast<int(*)(void*,void*,long)>(
            dlsym(handle,"Java_moe_n4tsu_ash_Main_listen"));
    if (!listen || listen(nullptr,nullptr,0)) return 3;
    puts("display test service ready");
    fflush(stdout);
    // EOF on stdin or a 25 second deadline tears down the test server.
    alarm(25);
    (void)getchar();
    return 0;
}
