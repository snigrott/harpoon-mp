#pragma once
// ENet for every file that needs it. On Windows it brings in windows.h, which makes `near` and `far` macros
// for nothing; the game uses both as names. NOMINMAX, for min and max, is in cmake/WindowsSupport.cmake.
#include <enet/enet.h>
#ifdef _WIN32
#undef near
#undef far
// Other Windows headers still write these two, which stood for the macros above.
#undef NEAR
#undef FAR
#define NEAR
#define FAR
#endif
