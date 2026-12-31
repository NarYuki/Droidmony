// hostapd's guest control socket. The only thing that crosses to Android is
// the switch. Configuration commands must never be logged or forwarded.
#include <dlfcn.h>
#include <sys/stat.h>

static void ap_mode(bool on){
  int fd=socket(AF_INET,SOCK_DGRAM|SOCK_CLOEXEC,0);
  if(fd<0)return;
  struct{char name[16];int on;unsigned tag;char pad[16];} req={"wlan0",on,0x4d534841};
  ioctl(fd,0x89f1,&req);close(fd);
}

// The callback interface is optional on firmware without the AP service.
using ApReport=void(*)(const char*,unsigned,void*);
static void ap_event(ApReport report,bool on){
  struct Event{ char text[1024]; int id; } event={};
  strcpy(event.text,on?"AP-ENABLED":"AP-DISABLED");
  report("wlan0",1,&event);
}

PUB int ap_main(int,char**){
  const char*path="/data/service/el1/public/wifi/sockets/wpa/hostapd";
  if(access("/dev/msh/hotspot",R_OK))return -1;
  void*lib=dlopen("libhostapd_hdi_client.z.so",RTLD_NOW);
  if(!lib)return -1;
  auto report=(ApReport)dlsym(lib,"HostapdEventReport");
  if(!report){dlclose(lib);return -1;}
  int fd=socket(AF_UNIX,SOCK_DGRAM|SOCK_CLOEXEC,0);
  if(fd<0){dlclose(lib);return -1;}
  mkdir("/data/service/el1/public/wifi/sockets/wpa",0770);
  sockaddr_un addr={};addr.sun_family=AF_UNIX;
  strcpy(addr.sun_path,path);
  // A killed service leaves the runtime's empty socket placeholder behind.
  struct stat st;
  if(!lstat(path,&st)&&S_ISREG(st.st_mode)&&!st.st_size)unlink(path);
  if(bind(fd,(sockaddr*)&addr,sizeof addr)){close(fd);dlclose(lib);return -1;}
  bool on=false;
  for(;;){
    sockaddr_un from={};socklen_t len=sizeof from;
    char buf[2048];ssize_t n=recvfrom(fd,buf,sizeof buf-1,0,(sockaddr*)&from,&len);
    if(n<0&&errno==EINTR)continue;
    if(n<=0)break;
    buf[n]=0;
    char*c=buf;
    if(!strncmp(c,"IFNAME=wlan0 ",13))c+=13;
    c[strcspn(c," \n\r")]=0;
    bool start=!strcmp(c,"ENABLE"),end=!strcmp(c,"DISABLE")||!strcmp(c,"REMOVE");
    const char*answer="OK\n";
    if(!strcmp(c,"PING"))answer="PONG\n";
    else if(!strcmp(c,"STATUS"))answer=on?"state=ENABLED\nnum_sta=0\n":"state=DISABLED\nnum_sta=0\n";
    else if(!start&&!end&&strcmp(c,"ATTACH")&&strcmp(c,"DETACH")&&strcmp(c,"ADD")&&
            strcmp(c,"SET_WPA_PASS")&&strcmp(c,"TERMINATE"))answer="FAIL\n";
    // Acknowledge the command promptly. The event below is what commits the state.
    sendto(fd,answer,strlen(answer),0,(sockaddr*)&from,len);
    if(start&&!on){
      on=wifi_cmd(WIFI_OP_AP_ON,0,nullptr,nullptr,nullptr,11000)==WIFI_RES_OK;
      if(on)ap_mode(true);
      ap_event(report,on);
    }else if(end&&on){
      on=false;ap_mode(false);
      wifi_cmd(WIFI_OP_AP_OFF,0,nullptr,nullptr,nullptr,8000);
      ap_event(report,false);
    }
    if(!strcmp(c,"TERMINATE"))break;
  }
  if(on)ap_mode(false);
  close(fd);unlink(path);dlclose(lib);return 0;
}
PUB void*getHostapd(){return nullptr;}
