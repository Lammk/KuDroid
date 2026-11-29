// Baseline JIT for the DEX runtime: compiles a DEX method to arm64 machine code.























#ifndef KUDROID_KUART_JITCOMPILER_H
#define KUDROID_KUART_JITCOMPILER_H

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "kudroid/kuart/DexClass.h"
#include "kudroid/kuart/DexValue.h"

namespace kudroid {
namespace kuart {

class DexFrame;

// Signature of compiled code.
//
// `registers` points at the frame's DexValue array; `out_result` receives the value a
// return instruction produced. The return value says how the method left:
//   >= 0  a return executed; the dex_pc is irrelevant and *out_result is the value
//   -1    an unsupported instruction was reached; resume the interpreter at *out_pc
using JitEntry = int32_t (*)(DexValue* registers, DexValue* out_result, uint32_t* out_pc);

// Resolves the instance field named by `field_idx` in `method`'s DEX, or returns null.
// Supplied by the caller of Compile/Generate so field offsets can be folded into code.
struct JitFieldResolver {
    DexField* (*resolve)(void* context, const DexMethod* method, uint32_t field_idx) = nullptr;
    // Interned string for a string index of `method`'s DEX. The object must stay valid for
    // as long as the compiled code can run (interned strings live as long as the linker).
    DexObject* (*string)(void* context, const DexMethod* method, uint32_t string_idx) = nullptr;
    // Static field for a field index, or null. Its slot address is folded into the code,
    // so the declaring class's static storage must never move once linked.
    DexField* (*static_field)(void* context, const DexMethod* method, uint32_t field_idx) = nullptr;
    // Class for a type index, or null; never initialises it. Class metadata is permanent.
    DexClass* (*type)(void* context, const DexMethod* method, uint32_t type_idx) = nullptr;
    // java.lang.Class object of a class, or null. It must live as long as the class.
    DexObject* (*class_object)(void* context, DexClass* klass) = nullptr;
    // Subtype test called from compiled instance-of/check-cast; returns 1 or 0. A leaf:
    // it must not allocate, throw, take locks or run bytecode.
    uint64_t (*is_instance)(const DexClass* klass, const DexClass* target) = nullptr;
    // fill-array-data: copies `payload` (an array-data payload) into `array`; returns 1, or
    // 0 without writing when the array is null, of another element width, or too short.
    // A leaf, like is_instance.
    uint64_t (*fill_array)(DexObject* array, const uint16_t* payload) = nullptr;
    // Word that is non-zero while another thread waits for the VM lock, and the function
    // compiled loops call to hand the lock over. Without both, loops are not compiled.
    const void* yield_flag = nullptr;
    void (*yield)() = nullptr;
    void* context = nullptr;
};

class JitCompiler {
public:
    // Compile `method`, or return nullptr when it cannot be compiled.
    //
    // nullptr is the normal answer for most methods and is not an error. `reason`, when
    // non-null, receives what stopped the compile — useful for deciding what to
    // implement next, and for a test to assert that a specific opcode is refused rather
    // than silently miscompiled.
    // Without a field resolver, instance-field opcodes are refused.
    static JitEntry Compile(const DexMethod* method, std::string* reason,
                            const JitFieldResolver& fields = JitFieldResolver());

    // Machine code for `method` without installing it, so hosts that cannot execute
    // ARM64 can still check which methods compile. False with `reason` when refused.
    static bool Generate(const DexMethod* method, std::vector<uint32_t>* code, std::string* reason,
                         const JitFieldResolver& fields = JitFieldResolver());

    // Whether the compiler can run at all (executable memory is available).
    static bool IsAvailable();

    // Number of methods compiled and refused this process, for diagnostics.
    static size_t CompiledCount();
    static size_t RefusedCount();

    // Everything below is the instruction encoder, exposed so a host test can check the
    // exact bytes against a real assembler. Encoding errors are invisible at runtime —
    // a wrong bit produces a valid but different instruction — so golden-byte tests are
    // the only way to know these are right.
    //
    // Register numbering is the arm64 one (0-30, 31 = zr/sp).
    struct Asm {
        std::vector<uint32_t> code;

        void Emit(uint32_t inst) { code.push_back(inst); }

        // ── loads/stores, unsigned scaled offset ──
        void LdrX(int rt, int rn, uint32_t byteOffset);   // ldr xT, [xN, #off]
        void StrX(int rt, int rn, uint32_t byteOffset);   // str xT, [xN, #off]
        void LdrW(int rt, int rn, uint32_t byteOffset);   // ldr wT, [xN, #off]
        void StrW(int rt, int rn, uint32_t byteOffset);   // str wT, [xN, #off]

        // ── loads/stores, register offset scaled by the access size: [xN, xM, lsl #size] ──
        void LdrXReg(int rt, int rn, int rm);             // ldr xT, [xN, xM, lsl #3]
        void StrXReg(int rt, int rn, int rm);             // str xT, [xN, xM, lsl #3]
        void LdrWReg(int rt, int rn, int rm);             // ldr wT, [xN, xM, lsl #2]
        void StrWReg(int rt, int rn, int rm);             // str wT, [xN, xM, lsl #2]
        void LdrhReg(int rt, int rn, int rm);             // ldrh wT, [xN, xM, lsl #1]
        void LdrshReg(int rt, int rn, int rm);            // ldrsh wT, [xN, xM, lsl #1]
        void StrhReg(int rt, int rn, int rm);             // strh wT, [xN, xM, lsl #1]
        void LdrbReg(int rt, int rn, int rm);             // ldrb wT, [xN, xM]
        void LdrsbReg(int rt, int rn, int rm);            // ldrsb wT, [xN, xM]
        void StrbReg(int rt, int rn, int rm);             // strb wT, [xN, xM]
        void AddXImm(int rd, int rn, uint16_t imm);       // add xD, xN, #imm12 (xN may be sp)

        // ── register pairs, 64-bit; offsets are bytes, multiples of 8 in [-512, 504] ──
        void StpPre(int rt1, int rt2, int rn, int32_t offset);   // stp x1, x2, [xN, #off]!
        void LdpPost(int rt1, int rt2, int rn, int32_t offset);  // ldp x1, x2, [xN], #off
        void StpOff(int rt1, int rt2, int rn, int32_t offset);   // stp x1, x2, [xN, #off]
        void LdpOff(int rt1, int rt2, int rn, int32_t offset);   // ldp x1, x2, [xN, #off]
        void Blr(int rn);                                        // blr xN

        // ── table branches ──
        void Adr(int rd, int32_t byteOffset);                    // adr xD, #off (pc-relative)
        void AddXUxtw2(int rd, int rn, int rm);                  // add xD, xN, wM, uxtw #2
        void Br(int rn);                                         // br xN

        // ── scalar floating point (s = single, d = double; registers are v0-v31) ──
        void LdrS(int rt, int rn, uint32_t byteOffset);          // ldr sT, [xN, #off]
        void LdrD(int rt, int rn, uint32_t byteOffset);          // ldr dT, [xN, #off]
        void StrD(int rt, int rn, uint32_t byteOffset);          // str dT, [xN, #off]
        void FmovWS(int rd, int rn);                             // fmov wD, sN
        void FaddS(int rd, int rn, int rm);
        void FsubS(int rd, int rn, int rm);
        void FmulS(int rd, int rn, int rm);
        void FdivS(int rd, int rn, int rm);
        void FaddD(int rd, int rn, int rm);
        void FsubD(int rd, int rn, int rm);
        void FmulD(int rd, int rn, int rm);
        void FdivD(int rd, int rn, int rm);
        void FnegS(int rd, int rn);
        void FnegD(int rd, int rn);
        void FcmpS(int rn, int rm);
        void FcmpD(int rn, int rm);
        void ScvtfSW(int rd, int rn);                            // scvtf sD, wN
        void ScvtfDW(int rd, int rn);                            // scvtf dD, wN
        void ScvtfSX(int rd, int rn);                            // scvtf sD, xN
        void ScvtfDX(int rd, int rn);                            // scvtf dD, xN
        void FcvtzsWS(int rd, int rn);                           // fcvtzs wD, sN
        void FcvtzsWD(int rd, int rn);                           // fcvtzs wD, dN
        void FcvtzsXS(int rd, int rn);                           // fcvtzs xD, sN
        void FcvtzsXD(int rd, int rn);                           // fcvtzs xD, dN
        void FcvtDS(int rd, int rn);                             // fcvt dD, sN
        void FcvtSD(int rd, int rn);                             // fcvt sD, dN

        // Calls the C function whose address is in `fnReg` with x0 = `arg0` and
        // x1 = `arg1`, and moves its 64-bit result into `result`. x0-x2 survive the call;
        // every other caller-saved register is clobbered. `arg0`, `arg1` and `fnReg` must
        // be scratch registers outside x0-x2.
        void CallLeaf(int fnReg, int arg0, int arg1, int result);

        // ── byte/halfword loads/stores, unsigned scaled offset ──
        void Ldrb(int rt, int rn, uint32_t byteOffset);   // ldrb wT, [xN, #off]
        void Ldrsb(int rt, int rn, uint32_t byteOffset);  // ldrsb wT, [xN, #off]
        void Strb(int rt, int rn, uint32_t byteOffset);   // strb wT, [xN, #off]
        void Ldrh(int rt, int rn, uint32_t byteOffset);   // ldrh wT, [xN, #off]
        void Ldrsh(int rt, int rn, uint32_t byteOffset);  // ldrsh wT, [xN, #off]
        void Strh(int rt, int rn, uint32_t byteOffset);   // strh wT, [xN, #off]

        // ── moves ──
        void MovzW(int rd, uint16_t imm);                 // movz wD, #imm
        void MovnW(int rd, uint16_t imm);                 // movn wD, #imm
        void MovkW(int rd, uint16_t imm, int shift);      // movk wD, #imm, lsl #shift
        void MovzX(int rd, uint16_t imm);
        void MovkX(int rd, uint16_t imm, int shift);
        void MovX(int rd, int rm);                        // mov xD, xM  (orr xD, xzr, xM)

        // ── arithmetic, register form ──
        void AddW(int rd, int rn, int rm);
        void SubW(int rd, int rn, int rm);
        void MulW(int rd, int rn, int rm);
        void SdivW(int rd, int rn, int rm);
        void MsubW(int rd, int rn, int rm, int ra);       // rd = ra - rn*rm
        void AddX(int rd, int rn, int rm);
        void SubX(int rd, int rn, int rm);
        void MulX(int rd, int rn, int rm);
        void SdivX(int rd, int rn, int rm);
        void MsubX(int rd, int rn, int rm, int ra);
        void NegW(int rd, int rm);
        void NegX(int rd, int rm);
        void MvnW(int rd, int rm);
        void MvnX(int rd, int rm);

        // ── logical and shifts, register form ──
        void AndW(int rd, int rn, int rm);
        void OrrW(int rd, int rn, int rm);
        void EorW(int rd, int rn, int rm);
        void LslW(int rd, int rn, int rm);
        void LsrW(int rd, int rn, int rm);
        void AsrW(int rd, int rn, int rm);
        void AndX(int rd, int rn, int rm);
        void OrrX(int rd, int rn, int rm);
        void EorX(int rd, int rn, int rm);
        void LslX(int rd, int rn, int rm);
        void LsrX(int rd, int rn, int rm);
        void AsrX(int rd, int rn, int rm);

        // ── compare, branch, select ──
        void CmpW(int rn, int rm);
        void CmpX(int rn, int rm);
        void CmpWImm(int rn, uint16_t imm);
        void CmpXImm(int rn, uint16_t imm);              // cmp xN, #imm12
        void SxtbW(int rd, int rn);                       // sxtb wD, wN
        void SxthW(int rd, int rn);                       // sxth wD, wN
        void UxthW(int rd, int rn);                       // uxth wD, wN
        void Sxtw(int rd, int rn);                        // sxtw xD, wN

        enum Cond {
            kEQ = 0x0, kNE = 0x1, kHS = 0x2, kLO = 0x3, kMI = 0x4, kHI = 0x8, kLT = 0xB, kGE = 0xA,
            kGT = 0xC, kLE = 0xD,
        };
        void Cset(int rd, Cond cond);                     // cset wD, cond
        // Branch with a placeholder offset; returns the index in `code` to patch.
        size_t BranchPlaceholder();
        size_t BranchCondPlaceholder(Cond cond);
        // Patch a branch emitted at `at` to land on instruction index `target`.
        void PatchBranch(size_t at, size_t target);

        void Ret();
    };

private:
    static void* AllocateAndCommit(const std::vector<uint32_t>& code);
};

}  // namespace
}  // namespace

#endif  // KUDROID_KUART_JITCOMPILER_H
