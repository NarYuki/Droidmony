// Test launcher, never packaged. Place this program and libpixelspawn.so
// in ./renderer and run pixel-allocator with LD_LIBRARY_PATH=$PWD/renderer.
// Pass the same two fd types as the app does for the compositor. Both the
// worker and the cache directory are local to the isolated test workspace.
#include <fcntl.h>
#include <string.h>
#include <unistd.h>
int main(int argc,char** argv){
    if(argc!=3||strcmp(argv[1],"--fd")||strcmp(argv[2],"3"))return 2;
    int dir=open("renderer",O_RDONLY|O_NOFOLLOW|O_DIRECTORY);
    if(dir<0||dup2(dir,4)!=4)return 3;
    if(dir!=4)close(dir);
    execl("./libpixelvk.so","libpixelvk.so","--fd","3","--cache",(char*)nullptr);
    return 4;
}
