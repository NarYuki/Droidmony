// The runtime enters with the guest's SIMD registers live. Build using
// -mgeneral-regs-only, including all bulk parcel transfers under the IPC lock.
#pragma once
namespace msh_memory {
using Byte = unsigned char;
using Size = __SIZE_TYPE__;
using Word = unsigned long long;
struct __attribute__((packed,may_alias)) Block { Word value; };

inline void* copy(void* dst, const void* src, Size n) {
    auto* d = static_cast<Byte*>(dst);
    auto* s = static_cast<const Byte*>(src);
    while (n >= 32) {
        Word a = reinterpret_cast<const Block*>(s)->value;
        Word b = reinterpret_cast<const Block*>(s + 8)->value;
        Word c = reinterpret_cast<const Block*>(s + 16)->value;
        Word e = reinterpret_cast<const Block*>(s + 24)->value;
        reinterpret_cast<Block*>(d)->value = a;
        reinterpret_cast<Block*>(d + 8)->value = b;
        reinterpret_cast<Block*>(d + 16)->value = c;
        reinterpret_cast<Block*>(d + 24)->value = e;
        n -= 32;
        s += 32;
        d += 32;
    }
    while (n >= 8) {
        reinterpret_cast<Block*>(d)->value = reinterpret_cast<const Block*>(s)->value;
        n -= 8;
        s += 8;
        d += 8;
    }
    while (n--) { *d++ = *s++; asm volatile(""); }
    return dst;
}

inline void* fill(void* dst, int byte, Size n) {
    auto* d = static_cast<Byte*>(dst);
    Word value = static_cast<Byte>(byte) * 0x0101010101010101ull;
    while (n >= 32) {
        reinterpret_cast<Block*>(d)->value = value;
        reinterpret_cast<Block*>(d + 8)->value = value;
        reinterpret_cast<Block*>(d + 16)->value = value;
        reinterpret_cast<Block*>(d + 24)->value = value;
        n -= 32;
        d += 32;
    }
    while (n >= 8) {
        reinterpret_cast<Block*>(d)->value = value;
        n -= 8;
        d += 8;
    }
    while (n--) { *d++ = static_cast<Byte>(byte); asm volatile(""); }
    return dst;
}
}
