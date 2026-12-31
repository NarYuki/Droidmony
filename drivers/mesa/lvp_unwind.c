// Linux RuntimeDyld registers an entire .eh_frame section. LLVM libunwind's
// __register_frame takes a single FDE. Use its section API for MCJIT instead.
typedef __UINTPTR_TYPE__ address;
extern void __unw_add_dynamic_eh_frame_section(address);
extern void __unw_remove_dynamic_eh_frame_section(address);

void __wrap___register_frame(const void *section) {
    __unw_add_dynamic_eh_frame_section((address)section);
}
void __wrap___deregister_frame(const void *section) {
    __unw_remove_dynamic_eh_frame_section((address)section);
}
