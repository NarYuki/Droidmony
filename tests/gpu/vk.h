#pragma once
extern const int vk_stages;
void vk_stage(const char*lib,const char*name,int n);
__attribute__((format(printf,1,2))) void say(const char*f,...);
