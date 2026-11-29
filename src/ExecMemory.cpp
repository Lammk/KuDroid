#include "kudroid/ExecMemory.h"

#include <atomic>
#include <cerrno>
#include <csetjmp>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <map>
#include <string>
#include <chrono>
#include <thread>

#include <signal.h>
#include <sys/mman.h>
#include <unistd.h>

#if !defined(__aarch64__) && !defined(__arm64__)
// The fetch probe executes AArch64 code; only meaningful on arm64 hosts.
#define KUDROID_EXECMEM_PROBE_EXEC 0
#else
#define KUDROID_EXECMEM_PROBE_EXEC 1
#endif

#if defined(__APPLE__)
#include <dlfcn.h>
#include <pthread.h>
#include <libkern/OSCacheControl.h>
#include <sys/sysctl.h>
#include "kudroid/MachVmDecls.h"
#elif defined(__linux__)
#include <sys/syscall.h>
#endif

#if defined(__APPLE__)
// csops() is a private but stable API for code-signing status. Declared at global
// scope (the call sites use the `::`-qualified name).
extern "C" int csops(pid_t pid, unsigned int ops, void* useraddr, size_t usersize);
#endif

namespace kudroid {

namespace {

#include "exec/ExecArenaAndJit.inc"
#include "exec/ExecProbeAndDiag.inc"
}  // namespace

#include "exec/ExecPublicApi.inc"
}  // namespace
