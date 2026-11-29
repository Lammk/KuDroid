// AOT x18 rewrite (see ElfX18.h for the soundness rules).
#include "kudroid/ElfX18.h"
#include "kudroid/ExecMemory.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <pthread.h>
#include <string>
#include <vector>

namespace kudroid {
namespace x18 {
namespace {

#include "elf/X18Decode.inc"
#include "elf/X18Rewrite.inc"
#include "elf/X18Stubs.inc"
}  // namespace
}  // namespace x18

#include "elf/X18Driver.inc"
}  // namespace
