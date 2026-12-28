// vk.cc on a computer: host DRIVER.so [STAGE]
#include "vk.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
void say(const char*f,...){ va_list a; va_start(a,f); vprintf(f,a); va_end(a); putchar('\n'); fflush(stdout); }
int main(int n,char**a){ if(n<2)return 2; if(n>2)vk_stage(a[1],"host",atoi(a[2])); else for(int i=0;i<vk_stages;i++){ char c[4096]; snprintf(c,sizeof c,"'%s' '%s' %d",a[0],a[1],i); int r=system(c); if(r)printf("FAIL exit %x\n",r); } }
