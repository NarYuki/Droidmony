// hostapd's guest control socket. Only the switch goes to Android. The guest
// receives a count, never the identities or addresses of Android's clients.
#include <dlfcn.h>
#include <sys/stat.h>

static void ap_mode(const char*iface,bool on){
  int fd=socket(AF_INET,SOCK_DGRAM|SOCK_CLOEXEC,0);
  if(fd<0)return;
  struct{char name[16];int on;unsigned tag;char pad[16];} req={{},on,0x4d534841};
  strcpy(req.name,iface);
  ioctl(fd,0x89f1,&req);close(fd);
}

// The callback interface is optional on firmware without the AP service.
using ApReport=void(*)(const char*,unsigned,void*);
struct ApEvent{ char text[1024]; int id; };
static void ap_event(ApReport report,const char*iface,bool on){
  ApEvent event={};
  strcpy(event.text,on?"AP-ENABLED":"AP-DISABLED");
  report(iface,1,&event);
}

// HarmonyOS tracks associated stations by address, including after a refresh.
// These are anonymous, locally administered slots, not device identifiers.
static void ap_slot(char*out,int slot){
  snprintf(out,18,"02:6d:73:68:01:%02x",slot);
}
static int ap_count(){
  int fd=open("/dev/msh/hotspot_clients",O_RDONLY|O_CLOEXEC);
  if(fd<0)return 0;
  char b[5]; ssize_t n=read(fd,b,sizeof b); close(fd);
  if(n<2||n>4||b[n-1]!='\n')return 0;
  int count=0;
  for(int i=0;i<n-1;i++){
    if(b[i]<'0'||b[i]>'9')return 0;
    count=count*10+b[i]-'0';
  }
  return count<=255?count:0;
}
static void ap_clients(ApReport report,const char*iface,int&count,int wanted){
  while(count!=wanted){
    bool join=count<wanted;
    char mac[18]; ap_slot(mac,join?++count:count--);
    ApEvent event={};
    snprintf(event.text,sizeof event.text,"AP-STA-%s %s",join?"CONNECTED":"DISCONNECTED",mac);
    report(iface,0,&event);
  }
}
static const char*ap_station(char*out,const char*after,int count){
  for(int i=1;i<=count;i++){
    ap_slot(out,i);
    if(!after)return out;
    if(!strcmp(out,after))after=nullptr;
  }
  return "FAIL\n";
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
  if(bind(fd,(sockaddr*)&addr,sizeof addr)){
    if(errno!=EADDRINUSE||unlink(path)||bind(fd,(sockaddr*)&addr,sizeof addr)){close(fd);dlclose(lib);return -1;}
  }
  bool on=false;
  int clients=0;
  const char*iface="wlan0";
  for(;;){
    if(on){
      pollfd p={fd,POLLIN,0};
      int ready=poll(&p,1,600);
      if(ready<0&&errno==EINTR)continue;
      if(ready<0)break;
      // A stream of control requests must not starve join/leave notifications.
      ap_clients(report,iface,clients,ap_count());
      if(!ready)continue;
    }
    sockaddr_un from={};socklen_t len=sizeof from;
    char buf[2048];ssize_t n=recvfrom(fd,buf,sizeof buf-1,0,(sockaddr*)&from,&len);
    if(n<0&&errno==EINTR)continue;
    if(n<=0)break;
    buf[n]=0;
    char*c=buf;
    if(!strncmp(c,"IFNAME=wlan0 ",13)||!strncmp(c,"IFNAME=wlan1 ",13)){
      if(!on)iface=!strncmp(c,"IFNAME=wlan1 ",13)?"wlan1":"wlan0";
      c+=13;
    }
    const char*after=!strncmp(c,"STA-NEXT ",9)?c+9:nullptr;
    if(after)c[9+strcspn(after," \n\r")]=0;
    c[strcspn(c," \n\r")]=0;
    char reply[64];
    bool start=!strcmp(c,"ENABLE"),end=!strcmp(c,"DISABLE")||!strcmp(c,"REMOVE");
    const char*answer="OK\n";
    if(!strcmp(c,"PING"))answer="PONG\n";
    else if(!strcmp(c,"STATUS")){
      snprintf(reply,sizeof reply,"state=%s\nnum_sta=%d\n",on?"ENABLED":"DISABLED",clients);
      answer=reply;
    }else if(!strcmp(c,"STA-FIRST")||after)answer=ap_station(reply,after,clients);
    else if(!start&&!end&&strcmp(c,"ATTACH")&&strcmp(c,"DETACH")&&strcmp(c,"ADD")&&
            strcmp(c,"SET_WPA_PASS")&&strcmp(c,"TERMINATE"))answer="FAIL\n";
    // Acknowledge the command promptly. The event below is what commits the state.
    sendto(fd,answer,strlen(answer),0,(sockaddr*)&from,len);
    if(start&&!on){
      on=wifi_cmd(WIFI_OP_AP_ON,0,nullptr,nullptr,nullptr,11000)==WIFI_RES_OK;
      if(on)ap_mode(iface,true);
      ap_event(report,iface,on);
    }else if(end&&on){
      ap_clients(report,iface,clients,0);
      on=false;ap_mode(iface,false);
      wifi_cmd(WIFI_OP_AP_OFF,0,nullptr,nullptr,nullptr,8000);
      ap_event(report,iface,false);
    }
    if(!strcmp(c,"TERMINATE"))break;
  }
  if(on)ap_mode(iface,false);
  close(fd);unlink(path);dlclose(lib);return 0;
}
PUB void*getHostapd(){return nullptr;}
