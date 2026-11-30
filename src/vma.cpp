// VMA implementation. Kept in its own translation unit so main.cpp only sees
// the declarations and this ~20k-line implementation is compiled once.
#include <volk.h>
#define VMA_IMPLEMENTATION
#include <vk_mem_alloc.h>
