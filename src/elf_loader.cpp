#include "kudroid/elf_loader.hpp"
#include "kudroid/ElfX18.h"
#include "kudroid/ElfSyscalls.h"
#include "kudroid/ElfPackedRelocations.h"
#include "kudroid/ElfAliasStore.h"
#include "kudroid/BionicShim.h"
#include "kudroid/ExecMemory.h"
#include "kudroid/FmodVorbisFallback.h"
extern "C" int kudroid_tls_stub_params(std::int64_t* tsdSlotOffset, std::int64_t* tlsPointerOffset);

#include <atomic>
#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <mutex>
#include <limits>
#include <sys/mman.h>

#ifndef DT_INIT
#define DT_INIT 12
#endif
#ifndef DT_FINI
#define DT_FINI 13
#endif
#ifndef DT_INIT_ARRAY
#define DT_INIT_ARRAY 25
#endif
#ifndef DT_FINI_ARRAY
#define DT_FINI_ARRAY 26
#endif
#ifndef DT_INIT_ARRAYSZ
#define DT_INIT_ARRAYSZ 27
#endif
#ifndef DT_FINI_ARRAYSZ
#define DT_FINI_ARRAYSZ 28
#endif
// DT_RELR (packed relative relocations, NDK r23+ default for arm64)
#ifndef DT_RELR
#define DT_RELR 36
#endif
#ifndef DT_RELRSZ
#define DT_RELRSZ 35
#endif
#ifndef DT_RELRENT
#define DT_RELRENT 37
#endif
#ifndef DT_HASH
#define DT_HASH 4
#endif
#ifndef DT_GNU_HASH
#define DT_GNU_HASH 0x6ffffef5
#endif

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <utility>

#if defined(__APPLE__)
#include <libkern/OSCacheControl.h>
#include <TargetConditionals.h>
#include "kudroid/MachVmDecls.h"
#if TARGET_OS_OSX
#include <pthread.h>
#endif
#endif

namespace kudroid {

#include "elf/LoaderLifecycle.inc"
#include "elf/LoaderMapping.inc"
#include "elf/LoaderRelocations.inc"
#include "elf/LoaderSymbols.inc"
} // namespace
