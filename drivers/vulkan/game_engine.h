#pragma once
namespace {
static bool isGodot(const VkApplicationInfo *info){
  const char *s=info?info->pEngineName:nullptr;
  return s&&(!strcmp(s,"Godot Engine")||!strcmp(s,"Godot"));
}
}
