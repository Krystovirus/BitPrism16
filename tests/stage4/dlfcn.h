
#include <windows.h>
#include <io.h>
#define fsync _commit
#define dlopen(x,y) LoadLibraryA("genesis_plus_gx_wide_libretro.dll")
#define dlsym(h,n) GetProcAddress((HMODULE)h,n)
#define dlclose(h) FreeLibrary((HMODULE)h)
#define dlerror() "cannot load core"

