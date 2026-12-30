#pragma once
#include <windows.h>

#include <cstdint>

namespace runtime {

// Copies a T of the game's memory through ReadProcessMemory: a page the game frees or protects at any moment gives false,
// never a fault. swofty::mem::read checks and then copies, and its answer is cached, so the page can go in between.
template <class T> bool guarded_copy(uintptr_t at, T &out)
{
    SIZE_T got = 0;
    return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void *>(at), &out, sizeof(T), &got) != 0 &&
           got == sizeof(T);
}

}
