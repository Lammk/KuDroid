# KuDroid Architecture & Module Risk Guide

This document maps the runtime architecture of KuDroid, summarizes the responsibility of every C/C++ (and assembly) module under `src/` and `include/`, and ranks each component by **importance** and **sensitivity** (blast radius if broken).

---

## 1. High-Level Architecture

KuDroid runs unmodified Android ARM64 APKs (native ELF libraries, Java/Kotlin DEX bytecode, and Android resources) on Darwin/iOS and POSIX test hosts without full-system emulation.

```text
Host Shell (ios-app/KuDroidShell, Swift/UIKit/Metal)
        |  C ABI (include/kudroid/kudroid_bridge.h)
        v
+-----------------------------------------------------------------------+
| Host Bridge & Lifecycle (src/kudroid_bridge.cpp, src/bridge/*)        |
|  - App launch/teardown, signal/crash handler, watchdog & telemetry    |
+-------------------+---------------------------+-----------------------+
                    |                           |
                    v                           v
+-----------------------------------+  +--------------------------------+
| Native Guest Runtime (ARM64 ELF)  |  | KuART Managed Runtime (DEX)    |
|  - ExecMemory (W^X / dual-map /   |  |  - DexClassLinker, DexHeap,    |
|    prepared arena)                |  |    VmLock, Interpreter, JIT    |
|  - ElfLoader + LibraryManager     |  |  - JNI Bridge (DexJniEnv,      |
|  - AOT x18 / TLS / raw-SVC passes |  |    DexJniFunctions, asm tramp) |
|  - Bionic / Linux ABI Shims       |  |  - LibCore natives +           |
|    (SyscallShim, Signals, Varargs,|  |    embedded framework.dex      |
|     Sockets, Pthread, Futex, VFS) |  |    (framework/android, java)   |
+-------------------+---------------+  +----------------+---------------+
                    |                                   |
                    +-----------------+-----------------+
                                      v
+-----------------------------------------------------------------------+
| Platform & Hardware Shims (src/platform/*)                            |
|  - Graphics: EGL/GLES (ANGLE Metal/Vulkan), Vulkan, ES 3.1 compat,    |
|    SurfaceTexture, ANativeWindow, FramePacer, Software Canvas         |
|  - Audio/Media: CoreAudio (AAudio/OpenSL), MediaCodec/Extractor/VPX   |
|  - Input/Assets/OS: Touch/Key queues, AAssetManager, ResourceTable,   |
|    Crypto/TLS, Thermal, CPU/Memory topology, ProcessMaps              |
+-----------------------------------------------------------------------+
```

---

## 2. Importance & Sensitivity Scale

| Rating | Meaning |
| --- | --- |
| **Importance** | |
| **T0 — Foundational** | Process bootstrap, executable memory, ELF loading, ABI boundaries, or VM execution core. Every app depends on it directly. |
| **T1 — Core Runtime** | Essential OS/framework subsystems (threading, signals, VFS, JNI, graphics, windowing, lifecycle). Most apps fail to boot or render without it. |
| **T2 — Subsystem** | Major Android NDK/SDK feature surfaces (audio, media, input, assets, resources, crypto/TLS, networking, frame pacing). |
| **T3 — Feature / Support** | Diagnostics, optional hardware shims, data tables, or standalone test harnesses. |
| **Sensitivity (Blast Radius)** | |
| **Critical** | Single-bit ABI, calling-convention, memory-protection, or locking mistakes break **most or all** apps (often with silent corruption or hard crashes). Requires extreme care, contract-chain auditing, and full regression runs (`core`, `arm64`, `framework`). |
| **High** | Regressions break entire categories of apps (e.g., all 3D native games, all multithreaded engines, or all Java UI apps). |
| **Medium** | Regressions are usually contained to one Android API family or lifecycle edge case. |
| **Low** | Localized diagnostics, static tables, or auxiliary utilities with minimal cross-module blast radius. |

---

## 3. Core C/C++ Module Directory

### 3.1 Executable Memory, ELF Loader & AOT Binary Rewriting

Responsible for allocating W^X-compliant executable memory, mapping Linux ARM64 `.so` images, rewriting Darwin-incompatible instructions (`x18`, `tpidr_el0`, raw `svc #0`), and resolving guest/shim symbols.

| File | Importance | Sensitivity | Responsibility |
| --- | --- | --- | --- |
| `src/ExecMemory.cpp` | T0 | **Critical** | Umbrella unit assembling the `src/exec/*.inc` W^X executable memory allocator slices. |
| `src/exec/ExecArenaAndJit.inc` | T0 | **Critical** | Icache flush, JIT write-protect toggle, dual-mapped RW/RX aliases, prepared exec & guest arenas, and fetch probes. |
| `src/exec/ExecProbeAndDiag.inc` | T1 | High | Runtime capability survey, region protection queries, prepared-arena creation, and execution-mode probing (`ProbeMode`). |
| `src/exec/ExecPublicApi.inc` | T0 | **Critical** | Public `ExecMemory::*` allocation, slicing, commit, guest-reservation, and write-view release APIs. |
| `src/elf_loader.cpp` | T0 | **Critical** | Umbrella unit assembling the `src/elf/Loader*.inc` ELF64 loader modules. |
| `src/elf/LoaderLifecycle.inc` | T0 | **Critical** | `ElfLoader` lifecycle (move/destroy), ELF64 header/segment parsing, `.dynsym` counting, and file mapping. |
| `src/elf/LoaderMapping.inc` | T0 | **Critical** | Symbol index construction and `PT_LOAD` / `PT_TLS` image mapping with dual-mapped alias setup and AOT pass invocation. |
| `src/elf/LoaderRelocations.inc` | T0 | **Critical** | Applies `RELA`/`JMPREL`/`RELR`/`APS2` relocations, writable-alias pointer translation, and final segment/RELRO protections. |
| `src/elf/LoaderSymbols.inc` | T0 | **Critical** | Symbol lookup, `.init`/`.fini` execution, `.eh_frame` registration, guest range registry, `dl_iterate_phdr`, and `kudroid_lookup_guest_module`. |
| `src/elf/GuestMappings.inc` | T0 | **Critical** | Tracks guest `PT_LOAD` segments and `.dynsym`/`.dynstr` tables for `/proc/self/maps` synthesis and guest `dladdr` resolution. |
| `src/elf/RawSyscalls.inc` | T0 | **Critical** | Scans executable segments for Linux ARM64 `svc #0` instructions and redirects them to the host syscall shim. |
| `src/elf_x18.cpp` | T0 | **Critical** | Umbrella unit assembling the `src/elf/X18*.inc` AOT `x18` rewriter modules. |
| `src/elf/X18Decode.inc` | T0 | **Critical** | ARM64 instruction decoder (`decode`/`maybeX18`) and `.eh_frame` FDE range walker. |
| `src/elf/X18Rewrite.inc` | T0 | **Critical** | FDE gap discovery, register liveness analysis, free-register renaming (`rewriteRange`), and virtual-`x18` site collection. |
| `src/elf/X18Stubs.inc` | T0 | **Critical** | Thread-local virtual `x18` slot initialization and ARM64 out-of-line stub emission (`emit_x18_stub`). |
| `src/elf/X18Driver.inc` | T0 | **Critical** | Top-level `elf_x18_rewrite` orchestrator, executable section iteration, and `elf_x18_get`/`set` accessors. |
| `src/elf_tls.cpp` | T0 | **Critical** | AOT TLS fast-path rewriter: folds stack-protector `tpidr_el0 + #0x28` sequences in place and redirects remaining `mrs xR, tpidr_el0` reads through direct or veneer-relayed TSD stubs. |
| `src/elf_syscalls.cpp` | T1 | High | Translation unit wrapper compiling `src/elf/RawSyscalls.inc`. |
| `src/ElfAliasStore.cpp` | T1 | High | Tracks dual-mapped writable aliases for loaded guest ELF images so relocations and dynamic patchers write through RW views. |
| `src/ElfPackedRelocations.cpp` | T1 | High | Decodes Android `APS2` packed relocations and `DT_RELR` relative relocation streams. |
| `src/AlignedVmReservations.cpp` | T1 | High | Reserves large power-of-two-aligned virtual address cages required by guest runtimes with compressed pointer spaces. |
| `src/library_manager.cpp` | T0 | **Critical** | Recursive `DT_NEEDED` dependency resolver, `dlopen` cache, search-path management, `JNI_OnLoad` dispatch, and global guest symbol table. |
| `src/RuntimeCageAdapter.cpp` | T2 | High | Coordinates aligned pointer-cage reservations and interpreter/JIT handoff for embedded third-party script engines. |
| `src/FlutterRuntime.cpp` | T2 | Medium | Manages bundled runtime assets and initialization hooks for Flutter-based APKs. |

### 3.2 Linux / Bionic ABI & Syscall Translation Layer

Bridges Linux ARM64 / Bionic userspace ABI expectations onto Darwin/POSIX host primitives (calling conventions, `errno` values, struct layouts, signals, threads, memory, sockets, descriptors).

| File | Importance | Sensitivity | Responsibility |
| --- | --- | --- | --- |
| `src/BionicShim.cpp` | T0 | **Critical** | Master symbol lookup router combining syscall, graphics, OpenSL, audio, input, media, and asset shim tables plus host `dlsym` fallback. |
| `src/bionic_log_trampoline.S` | T0 | **Critical** | ARM64 assembly trampolines capturing full Linux AAPCS64 GP/FP/stack variadic arguments (`__android_log_print`, `printf`/`snprintf` family, `ioctl`, `fcntl`, `open`, `syscall`). |
| `src/abi/GuestVarargs.cpp` | T0 | **Critical** | Translates Linux AAPCS64 `va_list` and captured register frames to host formatting (`snprintf`/`vprintf`), `open`/`fcntl`/`ioctl`, and JNI `jvalue` arrays. |
| `src/abi/GuestSignals.cpp` | T0 | **Critical** | Linux-to-Darwin signal number, `sigset_t`, `sigaction`, `siginfo_t`, `ucontext_t`, and `sigaltstack` translation; chains guest signal handlers behind KuDroid's fault handler. |
| `src/abi/SyscallShim.cpp` | T0 | **Critical** | Umbrella translation unit assembling all 18 `src/abi/syscall/*.inc` implementation slices. |
| `src/abi/syscall/Symbols.inc` | T0 | **Critical** | Central `kSyscallSymbols` dispatch table binding Bionic/glibc symbol names to `bionic_*` implementations. |
| `src/abi/syscall/Memory.inc` | T0 | **Critical** | `mmap`/`munmap`/`mprotect`/`madvise`/`mremap`/`msync` translation, Linux-to-Darwin flag mapping, sub-page/non-page-multiple mapping accounting, and fixed-overlap preservation. |
| `src/abi/syscall/Pthread.inc` | T0 | **Critical** | Translates Bionic `pthread_mutex_t`, `pthread_cond_t` (including monotonic clock conversion), `pthread_rwlock_t`, and `pthread_attr_t` with per-thread lookup caching. |
| `src/abi/syscall/ThreadLocalStorage.inc` | T0 | **Critical** | Guest TLS block allocation (`tpidr_el0` slot layout, stack-guard cookie, FPCR `FZ|DN` init), `pthread_key_*`, `pthread_once`, `sigaction`/`rt_sigaction`, and `BRK`/`MRS` trap handlers. |
| `src/abi/syscall/DescriptorsAndLoader.inc` | T0 | **Critical** | `getauxval`, `ashmem` fallback fds, Linux `futex` wait/wake/requeue emulation, and `bionic_dlopen`/`dlsym`/`dlclose`/`dlerror`/`dl_iterate_phdr`. |
| `src/abi/syscall/DirectSyscalls.inc` | T0 | **Critical** | Dispatches Linux ARM64 syscall numbers (`syscall(num, ...)` and rewritten raw `svc #0`) to translated host/shim handlers. |
| `src/abi/syscall/SignalsAndGuards.inc` | T1 | **Critical** | POSIX timers, C++ ABI `__cxa_guard_acquire`/`release`/`abort`, `syscall()` router, and guard-spin tracking. |
| `src/abi/syscall/PropertiesAndStdio.inc` | T1 | High | Android system properties (`__system_property_*`), `dladdr`, `stdio` bridges (`fopen`/`fdopen`/`setvbuf`/varargs formatting), and Bionic `_ctype_` table. |
| `src/abi/syscall/FileMetadata.inc` | T1 | High | Linux `stat`/`stat64`/`fstat`/`lstat`/`fstatat`/`statfs` struct layout conversion, `open`/`openat` flag translation, and `fcntl`/`ioctl` translation. |
| `src/abi/syscall/DescriptorIO.inc` | T1 | High | `read`/`write`/`pread`/`pwrite`/`readv`/`writev`/`lseek`/`dup*`/`pipe2` wrappers with Linux `errno` translation and VFS/pseudo-fd handling. |
| `src/abi/syscall/EventPoll.inc` | T1 | High | `eventfd`, `timerfd`, `close` (with tracking cleanup), and `epoll_create`/`epoll_ctl`/`epoll_wait` emulation over Darwin `kqueue`. |
| `src/abi/syscall/LooperAndSemaphore.inc` | T1 | High | `ALooper` native event loop, `__open_2`/`__openat_2` fortified open wrappers, and POSIX unnamed semaphore (`sem_*`) emulation (required on Darwin where `sem_init` returns `ENOSYS`). |
| `src/abi/syscall/Sockets.inc` | T1 | High | `socket`/`bind`/`connect`/`accept`/`send*`/`recv*`/`getsockopt`/`setsockopt`/`poll`/`select` with Linux/Darwin sockaddr, sockopt, flag, and `errno` translation. |
| `src/abi/SocketAbi.cpp` | T1 | High | Pure conversion helpers for Linux vs Darwin `errno`, `AF_*`/`SOCK_*`/`SOL_*`/`SO_*`/`IP_*`/`MSG_*` constants, and `sockaddr` layouts. |
| `src/abi/syscall/NetworkAndSignals.inc` | T2 | Medium | `getaddrinfo`/`getifaddrs`, `clock_gettime`/`clock_nanosleep`, `pthread_sigmask`/`sigwait`, `tgkill`, and thread ID registry. |
| `src/abi/syscall/LinuxExtensions.inc` | T2 | Medium | `prctl`, `prlimit64`, `sched_getaffinity`/`setaffinity`, `getrandom`, `sysinfo`, `uname`, and Linux-specific process queries. |
| `src/abi/syscall/Libc.inc` | T2 | Medium | Assorted Bionic libc helpers (`__errno`, `cmsg`, string/locale/time/math/environment wrappers). |
| `src/abi/syscall/FortifyAndAllocator.inc` | T1 | High | Bionic `_FORTIFY_SOURCE` `*_chk` functions, `kudroid_android_log_message` entry point, and `aligned_alloc`/`posix_memalign`/`mallopt` shims. |
| `src/abi/syscall/Logging.inc` | T2 | Medium | `__android_log_*` pipeline with bounded lock acquisition, repeat-collapse deduplication, and `kudroid_android_logs.txt` sink management. |
| `src/abi/BlockingWaitRegistry.cpp` | T2 | Medium | Lock-free per-thread blocking-wait registry queried by the watchdog to detect genuine stalls vs expected idle waits. |
| `src/abi/Sendfile.cpp` | T3 | Low | Linux `sendfile(2)` adapter over Darwin `sendfile` / read-write fallback. |

### 3.3 Virtual Filesystem (VFS) & APK Packaging

Isolates Android paths (`/data/data/<pkg>`, `/sdcard`, `/proc`, `/sys`, `/dev`, `/system`) inside the app sandbox and extracts/parses APK metadata.

| File | Importance | Sensitivity | Responsibility |
| --- | --- | --- | --- |
| `src/VFSPathRemapper.cpp` | T1 | **Critical** | Umbrella translation unit assembling all 7 `src/vfs/*.inc` modules. |
| `src/vfs/RootAndIdentity.inc` | T1 | High | Manages sandbox `documentsDirectory_`/`androidRoot_`, package identity (`packageName_`, `packageGeneration_`), path normalization memo cache, and per-install `ANDROID_ID`. |
| `src/vfs/PathMapping.inc` | T1 | **Critical** | Core guest-to-host path translation (`/data`, `/sdcard`, `/storage`, `/proc`, `/sys`, `/system`, `/vendor`) and OBB fallback lookup. |
| `src/vfs/PseudoFiles.inc` | T1 | High | Generates synthetic `/proc/cpuinfo`, `/proc/meminfo`, `/proc/self/*`, `/sys/devices/system/cpu/*`, and `/system/build.prop` backed by real host telemetry. |
| `src/vfs/FileOperations.inc` | T1 | High | `vfs_open`/`fopen`/`stat`/`access`/`mkdir`/`unlink`/`rename`/`opendir`/`readdir`/`readlink`/`realpath` implementations with Linux `dirent` conversion. |
| `src/vfs/StreamIO.inc` | T1 | High | `vfs_fread`/`fseek`/`ftell`/`fclose` and archive-backed stream I/O helpers. |
| `src/vfs/StreamTracking.inc` | T2 | Medium | Tracks open APK/OBB `FILE*` streams, read volume telemetry, and audio-blob diagnostics. |
| `src/vfs/ArchiveIndex.inc` | T2 | Medium | Fast ZIP/APK central directory indexing (`zip_stat_entry`, `zip_list_dir_entries`, cached entry extraction). |
| `src/platform/ProcessMaps.cpp` | T1 | High | Synthesizes Linux-compatible `/proc/self/maps` by coalescing contiguous host `mach_vm_region` runs and annotating loaded guest ELF segments. |
| `src/APKExtractor.cpp` | T1 | High | Umbrella unit for `src/apk/*.inc`. |
| `src/apk/ArchiveReader.inc` | T1 | High | ZIP archive parsing and decompression primitives for APKs and split APKs. |
| `src/apk/BinaryManifest.inc` | T1 | High | Decodes compiled Android binary XML (`AndroidManifest.xml`) to extract package name, activities, services, providers, permissions, and native flags. |
| `src/apk/Extract.inc` | T1 | High | Extracts native `.so` libraries, DEX files, and manifest metadata into the sandbox directory. |
| `src/apk/ManifestAndPreview.inc` | T2 | Medium | Produces structured app metadata, launcher activity selection, and icon/label previews for the host shell. |
| `src/ApkSigning.cpp` | T3 | Low | Extracts APK v1/v2/v3 signing certificate bytes for `PackageManager` signature queries. |

### 3.4 KuART DEX Virtual Machine, JIT & JNI Bridge

Executes Android DEX bytecode (both app DEXs and KuDroid's bundled `framework.dex`), links classes, manages the Java heap and VM lock, JIT-compiles hot methods, and bridges Java <-> native C/C++ via JNI.

| File | Importance | Sensitivity | Responsibility |
| --- | --- | --- | --- |
| `src/KuArtRuntime.cpp` | T0 | **Critical** | Top-level KuART bootstrap, DEX loading (`framework.dex` + app `classes*.dex`), `ActivityThread` launch, UI/message dispatch, memory-warning hooks, and shutdown. |
| `src/kuart/DexClassLinker.cpp` | T0 | **Critical** | Loads and links DEX classes, interfaces, fields, static storage, vtables, interface method tables, and dynamic `Proxy` classes. |
| `src/kuart/DexClass.cpp` | T0 | **Critical** | `DexClass`, `DexMethod`, `DexField` metadata, assignability (`IsSubClassOf`), method/field lookup, and pretty-name formatting. |
| `src/kuart/Interpreter.cpp` | T0 | **Critical** | DEX interpreter entry/exit, `<clinit>` initialization (`EnsureInitialized`), exception throwing/unwinding, proxy dispatch, and hot-method JIT promotion. |
| `src/kuart/interpreter/Bytecode.inc` | T0 | **Critical** | Main Dalvik bytecode execution loop (arithmetic, branches, arrays, fields, casts, `fill-array-data`, monitors, exceptions). |
| `src/kuart/interpreter/Resolution.inc` | T0 | **Critical** | Runtime method/field/type/string resolution, guarded vtable/interface fast paths, `invoke-*` dispatch, and `MethodHandle`/`CallSite` helpers. |
| `src/kuart/DexJniEnv.cpp` | T0 | **Critical** | `JNIEnv` lifecycle, local/global/weak reference tables, pending exception tracking, and `CallNative()` marshalling into guest ARM64 code. |
| `src/kuart/DexJniFunctions.cpp` | T0 | **Critical** | Umbrella unit assembling the `src/kuart/jni/*.inc` JNI function tables and `DexJniEnv::InitFunctionTable()` lock wrappers. |
| `src/kuart/jni/ClassAndException.inc` | T0 | **Critical** | `FindClass`, assignability/instance checks, exception throwing/clearing, local/global/weak refs, object allocation, and method/field ID lookup. |
| `src/kuart/jni/CallAndField.inc` | T0 | **Critical** | `Call*Method*` (virtual, nonvirtual, static) and instance/static `Get`/`Set*Field` implementations. |
| `src/kuart/jni/StringAndArray.inc` | T0 | **Critical** | UTF-8/UTF-16 string conversion/region accessors and primitive/object array allocation, element, and region APIs. |
| `src/kuart/jni/ReflectAndVm.inc` | T1 | High | `RegisterNatives`, object monitors, `NewDirectByteBuffer`/NIO accessors, reflection bridges, and `JavaVM` attach/detach/`GetEnv`. |
| `src/kuart/jni/Arm64Trampolines.inc` | T0 | **Critical** | ARM64 variadic JNI call trampolines unpacking Linux AAPCS64 register/stack varargs into `jvalue` arrays. |
| `src/kuart/jni_trampoline.S` | T0 | **Critical** | ARM64 assembly trampoline invoking arbitrary native JNI C functions with exact AAPCS64 GP/FP/stack argument placement. |
| `src/kuart/VmLock.cpp` | T0 | **Critical** | Cooperative VM lock (`VmLockGuard`, `VmLockRelease`), UI-thread yield priority, and Java object monitor (`synchronized`, `wait`/`notify`/`notifyAll`) implementation. |
| `src/kuart/DexHeap.cpp` | T0 | **Critical** | Managed Java object/array/string allocation and heap accounting. |
| `src/kuart/DexFrame.cpp` | T1 | High | Interpreter activation frame register/reference helpers. |
| `src/kuart/DexReflect.cpp` | T1 | High | Low-level reflection helpers bridging `DexClass`/`DexMethod`/`DexField` with `java.lang.reflect.*`. |
| `src/kuart/JitCompiler.cpp` | T1 | **Critical** | ARM64 baseline JIT compiler translating hot DEX bytecode methods into native machine code inside `ExecMemory`. |
| `src/kuart/JitCache.cpp` | T1 | High | Manages compiled JIT code lookup and invalidation across app runs. |
| `src/kuart/OatFile.cpp` | T2 | Medium | Reads embedded DEX slices from `.odex`/`.oat` containers when present. |
| `src/kuart/LibCore.cpp` | T1 | High | Registers native intrinsics for `java.*` and `android.*` classes; includes all 7 `src/kuart/libcore/*.inc` slices. |
| `src/kuart/libcore/JavaLang.inc` | T1 | High | `java.lang.*` natives (`Thread`, `System`, `Math`, `Double`/`Float`, `String`, `Throwable`, `Process`, `Unsafe` helpers). |
| `src/kuart/libcore/StringsAndObjects.inc` | T1 | High | `Object`, `Class`, `String`, `StringBuilder`, `System.arraycopy`, and array/enum reflection natives. |
| `src/kuart/libcore/Reflection.inc` | T1 | High | `Method`, `Constructor`, `Field`, `Array`, and `Proxy` native implementations. |
| `src/kuart/libcore/AndroidServices.inc` | T1 | High | Android framework JNI natives (`ActivityThread`, `Binder`, `Runtime` memory, `BitmapFactory`, `PackageManager`, `SystemProperties`, `Log`). |
| `src/kuart/libcore/AndroidGraphics.inc` | T1 | High | `Canvas`, `Bitmap`, `Paint`, `Path`, `Matrix`, `Typeface`, `Surface` native hooks into `JavaCanvasRenderer` and `GraphicsShim`. |
| `src/kuart/libcore/FileAndSql.inc` | T2 | Medium | `java.io.*` filesystem natives, `SQLiteDatabase` bridge, and `FileDescriptor` helpers. |
| `src/kuart/libcore/MemoryAndResources.inc` | T2 | Medium | `ByteBuffer`/`MemoryBlock`, `AssetManager`, `Resources`/`ResourceTable`, and XML resource parser natives. |
| `src/kuart/LibMemory.cpp` | T2 | Medium | Direct/native memory manipulation intrinsics (`sun.misc.Unsafe` / `libcore.io.Memory`). |
| `src/kuart/LibNet.cpp` | T2 | Medium | `java.net.*` socket, DNS, `InetAddress`, and `HttpURLConnection` native backend. |
| `src/kuart/LibSecurity.cpp` | T2 | Medium | `MessageDigest`, `Cipher`, `Signature`, `KeyStore`, and `SecureRandom` Java security natives. |
| `src/kuart/LibTls.cpp` | T2 | Medium | `SSLSocket` / Conscrypt / OpenSSL/Security.framework Java TLS natives. |
| `src/kuart/LibZip.cpp` | T2 | Medium | `java.util.zip.*` (`Inflater`, `Deflater`, `CRC32`, `ZipFile`) zlib natives. |
| `src/kuart/LibWebView.cpp` | T3 | Low | JNI bridge connecting `android.webkit.WebView` to `WebViewHost`. |
| `src/kuart/MethodResolutionTrace.cpp` | T3 | Low | Optional bounded diagnostic tracer for method-resolution failures. |

### 3.5 Graphics, Windowing & Frame Pacing

Translates Android EGL, OpenGL ES 2.0/3.0/3.1, Vulkan, `ANativeWindow`, `SurfaceTexture`, `AChoreographer`, and Java 2D `Canvas` rendering onto ANGLE (Metal/Vulkan), MoltenVK, and CoreAnimation `CAMetalLayer`.

| File | Importance | Sensitivity | Responsibility |
| --- | --- | --- | --- |
| `src/platform/GraphicsShim.cpp` | T1 | **Critical** | Umbrella unit assembling all 9 `src/platform/graphics/*.inc` modules and per-thread Apple autorelease pool state. |
| `src/platform/graphics/NativeWindows.inc` | T1 | **Critical** | `ANativeWindow_*` lifecycle, host/child `CAMetalLayer` creation and geometry sync, hardware-vs-software layer ownership arbitration, and software canvas presentation. |
| `src/platform/graphics/EglDisplay.inc` | T1 | **Critical** | `eglGetDisplay`/`eglGetPlatformDisplayEXT` routing and backend warmup probes. |
| `src/platform/graphics/EglSurface.inc` | T1 | **Critical** | `eglInitialize`, `eglChooseConfig`, `eglCreateContext`, `eglCreateWindowSurface`, `eglMakeCurrent`, `eglSwapBuffers` (frame census, autorelease pool drain, liveness stamping), and helper GL surface lifecycle. |
| `src/platform/graphics/GlesForwarding.inc` | T1 | **Critical** | Hot-path GLES 2.0/3.0 entry points (`glDraw*`, `glUseProgram`, `glShaderSource`, `glBuffer*`, `glTex*`, `glUniform*`, `glGet*`, `glProgramBinary`) integrating `SurfaceTextureHost` and `Es31Shim`. |
| `src/platform/graphics/GlesStackAbi.inc` | T1 | **Critical** | Linux AAPCS64 -> Apple ARM64 stack-slot padding (`GL_STACK_PAD`) for >8-argument GLES functions and `GLboolean` caller-extension truncation (`GraphicsBooleanEntries.inc`). |
| `src/platform/GraphicsBooleanEntries.inc` | T1 | **Critical** | X-macro table of GLES entry points requiring explicit 8-bit `GLboolean` narrowing across the Linux/Apple ARM64 ABI boundary. |
| `src/platform/graphics/Es31Shim.inc` | T1 | High | Runtime ES 3.1 compatibility layer over ES 3.0 drivers: read-only SSBO-to-UBO emulation, program resource query (`glGetProgramInterfaceiv`/`Resource*`) translation, and per-package opt-in cache. |
| `src/platform/Es31Compat.cpp` | T1 | High | GLSL ES 310/320 -> 300 es source rewriter (verifies `std430`/`std140` layout equivalence, rewrites read-only `buffer` blocks to `uniform`, strips `binding=` qualifiers). |
| `src/platform/graphics/Vulkan.inc` | T1 | High | `vkGetInstanceProcAddr`/`vkGetDeviceProcAddr`, `VK_KHR_android_surface` -> `VK_EXT_metal_surface` translation over MoltenVK, and extension filtering. |
| `src/platform/graphics/ProcedureLookup.inc` | T1 | High | `eglGetProcAddress` interception and lock-free `GL_FUNC_CACHED` symbol resolution against bundled `libEGL`/`libGLESv2`. |
| `src/platform/graphics/Symbols.inc` | T1 | High | `kGraphicsSymbols` export table exposing EGL, GLES, Vulkan, `ANativeWindow`, `AChoreographer`, and `AThermal` entry points. |
| `src/platform/EglCapabilities.cpp` | T1 | High | Backend selection (`metal`/`vulkan`) and safe extension filtering (`EGL_ANDROID_recordable`, `GL_EXT_disjoint_timer_query`). |
| `src/platform/SurfaceTextureHost.cpp` | T2 | High | Emulates `GL_TEXTURE_EXTERNAL_OES` / `samplerExternalOES` via `GL_TEXTURE_2D` shader rewriting, frame posting, and scoped texture binding swaps. |
| `src/platform/FramePacer.cpp` | T1 | High | `AChoreographer` and `ANativeWindow_setFrameRate` implementation: host vsync detection, phase-aligned wake pipe delivery to owner loopers, and direct-mode fallback. |
| `src/platform/JavaCanvasRenderer.cpp` | T1 | High | Hardware/software 2D renderer backing Android `Canvas`/`Paint`/`Bitmap`/`Path` drawing for Java UI apps. |
| `src/platform/VectorRasterizer.cpp` | T2 | Medium | Rasterizes Android `VectorDrawable` SVG path commands into pixel buffers. |
| `src/platform/SystemFonts.cpp` | T2 | Medium | Discovers and registers host/bundled TrueType fonts for text measurement and `Canvas` rendering. |
| `src/platform/GlesBackendProbe.cpp` | T3 | Low | Startup capability probe inspecting ANGLE Vulkan/GLES feature availability. |
| `src/gpu_test.cpp` | T3 | Low | Standalone GPU/EGL smoke test utility. |

### 3.6 Audio, Media, Input, Assets, Resources & Device Shims

Provides Android NDK/Java hardware and OS services on top of iOS/POSIX frameworks.

| File | Importance | Sensitivity | Responsibility |
| --- | --- | --- | --- |
| `src/platform/AudioShim.cpp` | T2 | High | Umbrella unit assembling the `src/platform/audio/*.inc` output backend modules and `get_audio_symbols` export table. |
| `src/platform/audio/AudioCoreQueue.inc` | T2 | High | CoreAudio `AudioQueue` output callback, worker thread, PCM ring buffer, session suspend/resume, and player teardown. |
| `src/platform/audio/AudioOpenSlBackend.inc` | T2 | High | OpenSL ES C entry points (`bionic_sl*`) bridging `OpenSlShim` onto `AudioCoreQueue`. |
| `src/platform/audio/AudioAAudio.inc` | T2 | High | Android NDK AAudio (`AAudioStreamBuilder_*`, `AAudioStream_*`) shims and `kudroid_audio_reset()`. |
| `src/platform/audio/AudioTrackBridge.inc` | T2 | High | Java `android.media.AudioTrack` native bindings over the shared `AudioPlayer` queue. |
| `src/platform/OpenSlShim.cpp` | T2 | High | OpenSL ES (`slCreateEngine`, `SLObjectItf`, `SLPlayItf`, `SLAndroidSimpleBufferQueueItf`, volume/output-mix) COM-vtable implementation over `AudioShim`. |
| `src/platform/AudioCapture.cpp` | T2 | Medium | CoreAudio input queue backend for Android `AudioRecord`. |
| `src/platform/FmodVorbisFallback.cpp` + `src/platform/fmod/*.inc` | T3 | Medium | Generic Vorbis static codebook fallback tables and trap helper for stripped compressed audio streams. |
| `src/platform/MediaShim.cpp` | T2 | High | Android NDK `AMediaExtractor`, `AMediaCodec`, `AMediaFormat`, and `AMediaDataSource` shims. |
| `src/platform/MediaContainer.cpp` | T2 | Medium | Demuxers (MP4/ISO-BMFF, WebM/Matroska, OGG, WAV/MP3) feeding `AMediaExtractor`. |
| `src/platform/MediaDecoder.cpp` | T2 | Medium | Video/audio software & VideoToolbox decoder adapters (`libvpx`, `libvorbis`, H.264/AAC). |
| `src/platform/MediaPlayerHost.cpp` | T2 | Medium | Native bridge for high-level `android.media.MediaPlayer` playback via host AVFoundation. |
| `src/platform/InputShim.cpp` | T1 | High | `AInputQueue`, `AInputEvent`, `AMotionEvent`, `AKeyEvent`, `AConfiguration`, and native-vs-Java touch/key routing. |
| `src/platform/NativeTouchGate.cpp` | T2 | Medium | Coordinates touch-event arbitration between native NDK queues and Java `View` hierarchies. |
| `src/platform/NativeLooper.cpp` | T2 | Medium | Native main-thread callback dispatch helper. |
| `src/platform/AssetShim.cpp` | T1 | High | `AAssetManager_*` and `AAsset_*` APIs supporting loose extracted files, uncompressed APK slices (`mmap`/`pread` fd cache), and compressed ZIP entries. |
| `src/platform/ResourceTable.cpp` | T1 | High | Parses Android `resources.arsc` binary tables (`ResTable`), configuration scoring, style/attribute resolution, and string pools. |
| `src/platform/ResourceCompat.cpp` | T2 | Medium | Compatibility helpers mapping theme/attribute/resource lookups for Java `Resources`. |
| `src/platform/FrameworkResources.cpp` + `framework_resources/*.inc` | T2 | Low | Compiled-in `android.R` framework resource IDs, names, styles, scalars, and strings. |
| `src/platform/CameraShim.cpp` | T3 | Low | Native bridge for Android Camera / Camera2 callbacks via host AVFoundation. |
| `src/platform/ThermalShim.cpp` | T2 | Medium | `AThermalManager` NDK shim receiving live iOS `ProcessInfo.thermalState` updates. |
| `src/platform/CpuInfo.cpp` | T2 | Medium | Probes real host core counts and big.LITTLE performance levels (`hw.perflevel*`) for `/proc/cpuinfo`, `/sys/.../cpu`, and `sysconf`. |
| `src/platform/MemoryInfo.cpp` | T2 | Medium | Queries host physical RAM, task footprint (`phys_footprint`), and iOS jetsam headroom (`os_proc_available_memory`). |
| `src/platform/AppMemoryBudget.cpp` | T2 | Medium | Per-app configurable memory reporting ceiling for `/proc/meminfo` and `ActivityManager.MemoryInfo`. |
| `src/platform/NetworkState.cpp` | T3 | Low | Tracks host network connectivity state published by the shell for `ConnectivityManager`. |
| `src/platform/FileObserverHost.cpp` | T3 | Low | Host filesystem watch adapter for `android.os.FileObserver`. |
| `src/platform/WebViewHost.cpp` | T3 | Low | C-to-Swift bridge hosting `WKWebView` instances for `android.webkit.WebView`. |
| `src/platform/BundledFramework.cpp` | T1 | High | Resolves bundled `.framework` dylibs (`libEGL`, `libGLESv2`, `libMoltenVK`) inside the host app bundle. |
| `src/platform/SharedPackages.cpp` | T3 | Low | Multi-APK / shared-UID package path discovery inside the sandbox. |
| `src/platform/ArchiveExport.cpp` | T3 | Low | Exports app logs and sandbox artifacts into shareable ZIP archives. |
| `src/platform/EcCrypto.cpp`, `RsaSignature.cpp`, `SymmetricCrypto.cpp` | T2 | Medium | Native EC, RSA, and AES/HMAC cryptographic primitives backing `LibSecurity`. |
| `src/platform/TlsSessionApple.cpp`, `TlsSessionOpenSsl.cpp`, `TlsSessionStub.cpp` | T2 | Medium | Platform TLS session backends (Apple Network/Security framework on iOS, OpenSSL on Linux tests). |
| `src/framework/PermissionManager.cpp` | T2 | Medium | Persistent per-package Android runtime permission store. |

### 3.7 Host Bridge, Lifecycle, Fault Handling & Diagnostics

Connects the Swift/UIKit shell to the C++ core, supervises guest lifecycle, intercepts hardware signals, and records post-mortem diagnostics.

| File | Importance | Sensitivity | Responsibility |
| --- | --- | --- | --- |
| `src/kudroid_bridge.cpp` | T1 | **Critical** | Public C API facade (`kudroid_*`) invoked by the iOS shell for boot milestones, metal layer binding, and core initialization. |
| `src/bridge/GuestLibrary.cpp` | T0 | **Critical** | Orchestrates APK execution (`kudroid_run_apk`), native-activity vs Java launch paths, library preloading, and run teardown. |
| `src/bridge/AppLifecycle.cpp` | T1 | High | Foreground/background pause/resume, surface bind/unbind, rotation/resize propagation, and clean app stop. |
| `src/bridge/BridgeState.cpp` & `BridgeShared.cpp` | T1 | High | Shared global state: log directories, persistent breadcrumb writer, thread-role registry (UI/render threads), frame-present timestamps, and gentle-crash flags. |
| `src/bridge/CrashHandling.cpp` | T0 | **Critical** | Installs alternate signal stacks and `sigaction` handlers for `SIGTRAP`/`SIGSYS`/`SIGSEGV`/`SIGBUS`/`SIGILL`/`SIGABRT`; provides `JNI_OnLoad` fault guards. |
| `src/bridge/crash/SignalReport.inc` | T0 | **Critical** | Master signal dispatcher: routes `BRK`/`MRS` emulation traps first, chains guest signal handlers, applies bounded non-critical worker recovery, and writes `kudroid_crash.log`. |
| `src/bridge/crash/FaultContext.inc` | T1 | High | Signal-safe fault classification, per-thread recovery budgets, PC skip tables, and thread-role helpers. |
| `src/bridge/crash/FaultRecovery.inc` | T1 | High | ARM64 load/store instruction decoder for bounded non-critical worker fault recovery and register sanitization. |
| `src/NativeCallTelemetry.cpp` | T2 | Medium | Background watchdog thread: tracks active native/Java frames, emits periodic heartbeats, triggers `BlockingWaitRegistry` stall reports, and delivers iOS low-memory warnings to KuART. |
| `src/debug/Log.cpp` | T2 | Medium | Centralized `KLOG` / `KLOGJNI` formatting and level gates. |
| `src/debug/FrameWalk.cpp` | T2 | High | Stack-bounds-checked ARM64/x86_64 frame-pointer walker shared by `BlockingWaitRegistry` and crash reporting. |
| `src/debug/ThreadSampler.cpp` | T3 | Low | Captures Mach thread states, CPU times, and symbolized stacks on detected stalls. |
| `src/bridge/TrapDiagnostics.cpp`, `VirtualMemoryProbe.cpp`, `LogPaths.cpp`, `ShellUI.cpp`, `DiagnosticTests.cpp` | T3 | Low | Self-test harnesses, VM capability probes, log path rotation, and shell status callbacks. |
| `src/ios-pairing/src/lib.rs` | T2 | Medium | Rust static library implementing host pairing/JIT helper transport for iOS deployment. |

### 3.8 Java Android Framework & Host Shell

- **`framework/`** *(T1, High)*: Clean-room Java implementations of `android.*` (`app`, `content`, `os`, `view`, `widget`, `graphics`, `net`, `media`, `webkit`, `hardware`, etc.) and missing `java.*` / `javax.*` standard classes compiled into `framework/build/framework.dex` and embedded via `include/kudroid/framework_dex_bytes.h`.
- **`ios-app/KuDroidShell/`** *(T1, High)*: SwiftUI/UIKit iOS host shell managing app installation/export, `CAMetalLayer` presentation (`NativeRunner.swift`), touch/keyboard forwarding, JIT setup (`JITSetup.swift`, `JITHelper/`), thermal/network/camera/sensor/WebView bridges, and memory settings.

---

## 4. Highest-Sensitivity Contract Chains

When modifying any **Critical** or **High** sensitivity module, audit the entire chain end-to-end before committing:

1. **Executable Memory & ELF Chain**: `ExecMemory` -> `ElfLoader::map` -> `elf_x18_rewrite` -> `elf_raw_syscall_rewrite` -> `elf_tls_stub_rewrite` -> `ElfLoader::relocate` -> `GuestMappings` -> `ProcessMaps` (`/proc/self/maps`) -> `bionic_dladdr`.
2. **Linux ARM64 <-> Apple ARM64 ABI Chain**: `bionic_log_trampoline.S` / `jni_trampoline.S` -> `GuestVarargs` -> `GlesStackAbi.inc` / `GraphicsBooleanEntries.inc` -> `SocketAbi` -> `FileMetadata.inc` / `Memory.inc`.
3. **Signal & Concurrency Chain**: `CrashHandling` / `SignalReport.inc` -> `ThreadLocalStorage.inc` (`BRK`/`MRS` traps) -> `GuestSignals` -> `Pthread.inc` / `LooperAndSemaphore.inc` / `DescriptorsAndLoader.inc` (`futex`) -> `BlockingWaitRegistry`.
4. **KuART Dispatch & JNI Chain**: `DexClassLinker` (vtables/interfaces/proxies) -> `Interpreter` / `Resolution.inc` / `Bytecode.inc` / `JitCompiler` -> `DexReflect` / `Reflection.inc` -> `DexJniEnv` / `DexJniFunctions` -> `VmLock`.
5. **Graphics & Lifecycle Chain**: `NativeRunner.swift` -> `NativeWindows.inc` (`CAMetalLayer`) -> `EglDisplay` / `EglSurface` -> `GlesForwarding` / `Es31Shim` / `SurfaceTextureHost` -> `FramePacer` -> `GuestLibrary` / `AppLifecycle` run-end cleanup.

Every change to these chains must be verified with `python scripts/check-source-size.py` plus the `core`, `arm64`, and `framework` regression suites.
