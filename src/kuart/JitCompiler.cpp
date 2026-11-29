#include "kudroid/kuart/JitCompiler.h"

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "dex/code_item_accessors-inl.h"
#include "dex/dex_instruction.h"
#include "dex/dex_instruction-inl.h"

#include "kudroid/kuart/JitCache.h"
#include "kudroid/kuart/DexObject.h"

#include <cstddef>

namespace kudroid {
namespace kuart {

using art::Instruction;

namespace {

std::atomic<size_t> g_compiled{0};
std::atomic<size_t> g_refused{0};

// Fixed registers: x0-x2 are live throughout; scratch starts at x9.
constexpr int kRegs = 0;      // x0: DexValue* registers
constexpr int kResult = 1;    // x1: DexValue* out_result
constexpr int kOutPc = 2;     // x2: uint32_t* out_pc
constexpr int kTmpA = 9;
constexpr int kTmpB = 10;
constexpr int kTmpC = 11;
constexpr int kZR = 31;
constexpr int kTmpD = 12;

// Object layout offsets used by compiled array access.
constexpr uint32_t kArrayLengthOffset = DexArray::kLengthOffset;
constexpr uint16_t kArrayDataOffset = static_cast<uint16_t>(sizeof(DexArray));
static_assert(sizeof(DexArray) < 4096, "array data offset must fit an add immediate");
static_assert(kArrayLengthOffset % 4 == 0, "array length must be word aligned");

// Clears the upper 32 bits after a sign-extending 32-bit load, as DexValue::Int does.
void EmitZeroExtend32(JitCompiler::Asm& a, int reg) {
    a.MovzX(kTmpD, 0xFFFF);
    a.MovkX(kTmpD, 0xFFFF, 16);
    a.AndX(reg, reg, kTmpD);
}

// Materialises a 64-bit pointer constant.
void EmitLoadPointer(JitCompiler::Asm& a, int reg, const void* pointer) {
    const uint64_t v = reinterpret_cast<uint64_t>(pointer);
    a.MovzX(reg, static_cast<uint16_t>(v & 0xFFFF));
    for (int shift = 16; shift < 64; shift += 16) {
        const uint16_t part = static_cast<uint16_t>((v >> shift) & 0xFFFF);
        if (part != 0) a.MovkX(reg, part, shift);
    }
}

// Component class of an array class, read by compiled reference stores.
constexpr uint32_t kComponentOffset = static_cast<uint32_t>(offsetof(DexClass, component_type));
static_assert(offsetof(DexClass, component_type) % 8 == 0, "component type must be word aligned");
static_assert(offsetof(DexClass, component_type) / 8 < 4096, "component type offset must be encodable");

// Class initialisation state as compiled code reads it: one 32-bit word.
constexpr uint32_t kStatusOffset = static_cast<uint32_t>(offsetof(DexClass, status));
constexpr uint32_t kStatusInitialized = static_cast<uint32_t>(DexClass::Status::kInitialized);
static_assert(sizeof(DexClass::Status) == 4, "class status must be one word");
static_assert(offsetof(DexClass, status) % 4 == 0, "class status must be word aligned");

// Floating-point remainder (Java's % is C's fmod), called with raw slot bits. Leaves: no
// allocation, no exception. A float result keeps the slot's upper half clear.
uint64_t JitRemFloat(uint64_t a_bits, uint64_t b_bits) {
    float a = 0;
    float b = 0;
    const auto a32 = static_cast<uint32_t>(a_bits);
    const auto b32 = static_cast<uint32_t>(b_bits);
    std::memcpy(&a, &a32, sizeof(a));
    std::memcpy(&b, &b32, sizeof(b));
    const float r = std::fmod(a, b);
    uint32_t out = 0;
    std::memcpy(&out, &r, sizeof(out));
    return out;
}

uint64_t JitRemDouble(uint64_t a_bits, uint64_t b_bits) {
    double a = 0;
    double b = 0;
    std::memcpy(&a, &a_bits, sizeof(a));
    std::memcpy(&b, &b_bits, sizeof(b));
    const double r = std::fmod(a, b);
    uint64_t out = 0;
    std::memcpy(&out, &r, sizeof(out));
    return out;
}

// Loads a 32-bit literal into a W register.
void EmitLoadW(JitCompiler::Asm& a, int reg, uint32_t v) {
    a.MovzW(reg, static_cast<uint16_t>(v & 0xFFFFu));
    if ((v >> 16) != 0) a.MovkW(reg, static_cast<uint16_t>(v >> 16), 16);
}

// Scratch FP registers: v16-v31 are caller-saved, so compiled code may clobber them.
constexpr int kFpA = 16;
constexpr int kFpB = 17;
constexpr int kFpC = 18;

// Byte offset of a DEX virtual register inside the frame's array.
uint32_t VRegOffset(uint32_t vreg) { return vreg * static_cast<uint32_t>(sizeof(DexValue)); }

// Bytes an instance-field opcode accesses.
uint32_t FieldWidth(Instruction::Code op) {
    switch (op) {
        case Instruction::IGET_WIDE: case Instruction::IPUT_WIDE:
        case Instruction::IGET_OBJECT: case Instruction::IPUT_OBJECT:
            return 8;
        case Instruction::IGET_BOOLEAN: case Instruction::IPUT_BOOLEAN:
        case Instruction::IGET_BYTE: case Instruction::IPUT_BYTE:
            return 1;
        case Instruction::IGET_CHAR: case Instruction::IPUT_CHAR:
        case Instruction::IGET_SHORT: case Instruction::IPUT_SHORT:
            return 2;
        default:
            return 4;
    }
}

}  // namespace

// Encoder: encodings are pinned by the golden-byte test.

void JitCompiler::Asm::LdrX(int rt, int rn, uint32_t byteOffset) {
    // LDR (immediate, unsigned offset), 64-bit: 1111 1001 01ii iiii iiii iinn nnnt tttt
    // imm12 is scaled by 8, so the offset must be a multiple of 8 and < 32768.
    const uint32_t imm12 = (byteOffset / 8) & 0xFFF;
    Emit(0xF9400000u | (imm12 << 10) | (static_cast<uint32_t>(rn) << 5) |
         static_cast<uint32_t>(rt));
}

void JitCompiler::Asm::StrX(int rt, int rn, uint32_t byteOffset) {
    const uint32_t imm12 = (byteOffset / 8) & 0xFFF;
    Emit(0xF9000000u | (imm12 << 10) | (static_cast<uint32_t>(rn) << 5) |
         static_cast<uint32_t>(rt));
}

void JitCompiler::Asm::LdrW(int rt, int rn, uint32_t byteOffset) {
    // 32-bit form scales imm12 by 4.
    const uint32_t imm12 = (byteOffset / 4) & 0xFFF;
    Emit(0xB9400000u | (imm12 << 10) | (static_cast<uint32_t>(rn) << 5) |
         static_cast<uint32_t>(rt));
}

void JitCompiler::Asm::StrW(int rt, int rn, uint32_t byteOffset) {
    const uint32_t imm12 = (byteOffset / 4) & 0xFFF;
    Emit(0xB9000000u | (imm12 << 10) | (static_cast<uint32_t>(rn) << 5) |
         static_cast<uint32_t>(rt));
}

// LDR/STR (register): size opc 111000 opc 1 Rm option(011 = lsl) S 10 Rn Rt.
// `base` carries size and opc; S selects scaling by the access size.
static uint32_t EncReg(uint32_t base, int rt, int rn, int rm, bool scaled) {
    return base | (static_cast<uint32_t>(rm) << 16) | (0x3u << 13) | ((scaled ? 1u : 0u) << 12) |
           (0x2u << 10) | (static_cast<uint32_t>(rn) << 5) | static_cast<uint32_t>(rt);
}

void JitCompiler::Asm::LdrXReg(int rt, int rn, int rm) { Emit(EncReg(0xF8600000u, rt, rn, rm, true)); }
void JitCompiler::Asm::StrXReg(int rt, int rn, int rm) { Emit(EncReg(0xF8200000u, rt, rn, rm, true)); }
void JitCompiler::Asm::LdrWReg(int rt, int rn, int rm) { Emit(EncReg(0xB8600000u, rt, rn, rm, true)); }
void JitCompiler::Asm::StrWReg(int rt, int rn, int rm) { Emit(EncReg(0xB8200000u, rt, rn, rm, true)); }
void JitCompiler::Asm::LdrhReg(int rt, int rn, int rm) { Emit(EncReg(0x78600000u, rt, rn, rm, true)); }
void JitCompiler::Asm::LdrshReg(int rt, int rn, int rm) { Emit(EncReg(0x78E00000u, rt, rn, rm, true)); }
void JitCompiler::Asm::StrhReg(int rt, int rn, int rm) { Emit(EncReg(0x78200000u, rt, rn, rm, true)); }
void JitCompiler::Asm::LdrbReg(int rt, int rn, int rm) { Emit(EncReg(0x38600000u, rt, rn, rm, false)); }
void JitCompiler::Asm::LdrsbReg(int rt, int rn, int rm) { Emit(EncReg(0x38E00000u, rt, rn, rm, false)); }
void JitCompiler::Asm::StrbReg(int rt, int rn, int rm) { Emit(EncReg(0x38200000u, rt, rn, rm, false)); }

// LDRB/LDRSB/STRB/LDRH/LDRSH/STRH (immediate, unsigned offset): imm12 scaled by the size.
static uint32_t EncImm(uint32_t base, int rt, int rn, uint32_t imm12) {
    return base | ((imm12 & 0xFFFu) << 10) | (static_cast<uint32_t>(rn) << 5) | static_cast<uint32_t>(rt);
}

void JitCompiler::Asm::Ldrb(int rt, int rn, uint32_t off) { Emit(EncImm(0x39400000u, rt, rn, off)); }
void JitCompiler::Asm::Ldrsb(int rt, int rn, uint32_t off) { Emit(EncImm(0x39C00000u, rt, rn, off)); }
void JitCompiler::Asm::Strb(int rt, int rn, uint32_t off) { Emit(EncImm(0x39000000u, rt, rn, off)); }
void JitCompiler::Asm::Ldrh(int rt, int rn, uint32_t off) { Emit(EncImm(0x79400000u, rt, rn, off / 2)); }
void JitCompiler::Asm::Ldrsh(int rt, int rn, uint32_t off) { Emit(EncImm(0x79C00000u, rt, rn, off / 2)); }
void JitCompiler::Asm::Strh(int rt, int rn, uint32_t off) { Emit(EncImm(0x79000000u, rt, rn, off / 2)); }

void JitCompiler::Asm::AddXImm(int rd, int rn, uint16_t imm) {
    // ADD (immediate), 64-bit, no shift.
    Emit(0x91000000u | ((static_cast<uint32_t>(imm) & 0xFFFu) << 10) |
         (static_cast<uint32_t>(rn) << 5) | static_cast<uint32_t>(rd));
}

// LDP/STP, 64-bit: opc=10 101 0 <mode> L imm7 Rt2 Rn Rt; imm7 is the offset scaled by 8.
static uint32_t EncPair(uint32_t base, int rt1, int rt2, int rn, int32_t offset) {
    const uint32_t imm7 = static_cast<uint32_t>(offset / 8) & 0x7Fu;
    return base | (imm7 << 15) | (static_cast<uint32_t>(rt2) << 10) | (static_cast<uint32_t>(rn) << 5) |
           static_cast<uint32_t>(rt1);
}

void JitCompiler::Asm::StpPre(int rt1, int rt2, int rn, int32_t off) { Emit(EncPair(0xA9800000u, rt1, rt2, rn, off)); }
void JitCompiler::Asm::LdpPost(int rt1, int rt2, int rn, int32_t off) { Emit(EncPair(0xA8C00000u, rt1, rt2, rn, off)); }
void JitCompiler::Asm::StpOff(int rt1, int rt2, int rn, int32_t off) { Emit(EncPair(0xA9000000u, rt1, rt2, rn, off)); }
void JitCompiler::Asm::LdpOff(int rt1, int rt2, int rn, int32_t off) { Emit(EncPair(0xA9400000u, rt1, rt2, rn, off)); }

void JitCompiler::Asm::Blr(int rn) { Emit(0xD63F0000u | (static_cast<uint32_t>(rn) << 5)); }

void JitCompiler::Asm::CallLeaf(int fnReg, int arg0, int arg1, int result) {
    // A frame record keeps the frame-pointer chain walkable through the call.
    StpPre(29, 30, 31, -48);   // stp x29, x30, [sp, #-48]!
    AddXImm(29, 31, 0);        // mov x29, sp
    StpOff(0, 1, 31, 16);      // stp x0, x1, [sp, #16]
    StrX(2, 31, 32);           // str x2, [sp, #32]
    MovX(0, arg0);
    MovX(1, arg1);
    Blr(fnReg);
    MovX(result, 0);
    LdrX(2, 31, 32);
    LdpOff(0, 1, 31, 16);
    LdpPost(29, 30, 31, 48);
}

void JitCompiler::Asm::Adr(int rd, int32_t off) {
    // ADR: op=0 immlo(2) 10000 immhi(19) Rd; the offset is in bytes.
    const uint32_t imm = static_cast<uint32_t>(off) & 0x1FFFFFu;
    Emit(0x10000000u | ((imm & 0x3u) << 29) | ((imm >> 2) << 5) | static_cast<uint32_t>(rd));
}

void JitCompiler::Asm::AddXUxtw2(int rd, int rn, int rm) {
    // ADD (extended register), 64-bit, option=UXTW, imm3=2.
    Emit(0x8B204800u | (static_cast<uint32_t>(rm) << 16) | (static_cast<uint32_t>(rn) << 5) |
         static_cast<uint32_t>(rd));
}

void JitCompiler::Asm::Br(int rn) { Emit(0xD61F0000u | (static_cast<uint32_t>(rn) << 5)); }

void JitCompiler::Asm::LdrS(int rt, int rn, uint32_t off) { Emit(EncImm(0xBD400000u, rt, rn, off / 4)); }
void JitCompiler::Asm::LdrD(int rt, int rn, uint32_t off) { Emit(EncImm(0xFD400000u, rt, rn, off / 8)); }
void JitCompiler::Asm::StrD(int rt, int rn, uint32_t off) { Emit(EncImm(0xFD000000u, rt, rn, off / 8)); }
void JitCompiler::Asm::FmovWS(int rd, int rn) {
    Emit(0x1E260000u | (static_cast<uint32_t>(rn) << 5) | static_cast<uint32_t>(rd));
}

// Two-source scalar FP: type bits select single (00) or double (01).
static uint32_t EncFp3(uint32_t base, int rd, int rn, int rm) {
    return base | (static_cast<uint32_t>(rm) << 16) | (static_cast<uint32_t>(rn) << 5) |
           static_cast<uint32_t>(rd);
}

// One-source scalar FP and FP/integer conversions.
static uint32_t EncFp2(uint32_t base, int rd, int rn) {
    return base | (static_cast<uint32_t>(rn) << 5) | static_cast<uint32_t>(rd);
}

void JitCompiler::Asm::FaddS(int rd, int rn, int rm) { Emit(EncFp3(0x1E202800u, rd, rn, rm)); }
void JitCompiler::Asm::FsubS(int rd, int rn, int rm) { Emit(EncFp3(0x1E203800u, rd, rn, rm)); }
void JitCompiler::Asm::FmulS(int rd, int rn, int rm) { Emit(EncFp3(0x1E200800u, rd, rn, rm)); }
void JitCompiler::Asm::FdivS(int rd, int rn, int rm) { Emit(EncFp3(0x1E201800u, rd, rn, rm)); }
void JitCompiler::Asm::FaddD(int rd, int rn, int rm) { Emit(EncFp3(0x1E602800u, rd, rn, rm)); }
void JitCompiler::Asm::FsubD(int rd, int rn, int rm) { Emit(EncFp3(0x1E603800u, rd, rn, rm)); }
void JitCompiler::Asm::FmulD(int rd, int rn, int rm) { Emit(EncFp3(0x1E600800u, rd, rn, rm)); }
void JitCompiler::Asm::FdivD(int rd, int rn, int rm) { Emit(EncFp3(0x1E601800u, rd, rn, rm)); }
void JitCompiler::Asm::FnegS(int rd, int rn) { Emit(EncFp2(0x1E214000u, rd, rn)); }
void JitCompiler::Asm::FnegD(int rd, int rn) { Emit(EncFp2(0x1E614000u, rd, rn)); }
void JitCompiler::Asm::FcmpS(int rn, int rm) { Emit(EncFp3(0x1E202000u, 0, rn, rm)); }
void JitCompiler::Asm::FcmpD(int rn, int rm) { Emit(EncFp3(0x1E602000u, 0, rn, rm)); }
void JitCompiler::Asm::ScvtfSW(int rd, int rn) { Emit(EncFp2(0x1E220000u, rd, rn)); }
void JitCompiler::Asm::ScvtfDW(int rd, int rn) { Emit(EncFp2(0x1E620000u, rd, rn)); }
void JitCompiler::Asm::ScvtfSX(int rd, int rn) { Emit(EncFp2(0x9E220000u, rd, rn)); }
void JitCompiler::Asm::ScvtfDX(int rd, int rn) { Emit(EncFp2(0x9E620000u, rd, rn)); }
void JitCompiler::Asm::FcvtzsWS(int rd, int rn) { Emit(EncFp2(0x1E380000u, rd, rn)); }
void JitCompiler::Asm::FcvtzsWD(int rd, int rn) { Emit(EncFp2(0x1E780000u, rd, rn)); }
void JitCompiler::Asm::FcvtzsXS(int rd, int rn) { Emit(EncFp2(0x9E380000u, rd, rn)); }
void JitCompiler::Asm::FcvtzsXD(int rd, int rn) { Emit(EncFp2(0x9E780000u, rd, rn)); }
void JitCompiler::Asm::FcvtDS(int rd, int rn) { Emit(EncFp2(0x1E22C000u, rd, rn)); }
void JitCompiler::Asm::FcvtSD(int rd, int rn) { Emit(EncFp2(0x1E624000u, rd, rn)); }

void JitCompiler::Asm::MovzW(int rd, uint16_t imm) {
    Emit(0x52800000u | (static_cast<uint32_t>(imm) << 5) | static_cast<uint32_t>(rd));
}

void JitCompiler::Asm::MovnW(int rd, uint16_t imm) {
    Emit(0x12800000u | (static_cast<uint32_t>(imm) << 5) | static_cast<uint32_t>(rd));
}

void JitCompiler::Asm::MovkW(int rd, uint16_t imm, int shift) {
    // hw field selects the 16-bit lane: shift/16.
    const uint32_t hw = (static_cast<uint32_t>(shift) / 16u) & 0x1u;
    Emit(0x72800000u | (hw << 21) | (static_cast<uint32_t>(imm) << 5) |
         static_cast<uint32_t>(rd));
}

void JitCompiler::Asm::MovzX(int rd, uint16_t imm) {
    Emit(0xD2800000u | (static_cast<uint32_t>(imm) << 5) | static_cast<uint32_t>(rd));
}

void JitCompiler::Asm::MovkX(int rd, uint16_t imm, int shift) {
    const uint32_t hw = (static_cast<uint32_t>(shift) / 16u) & 0x3u;
    Emit(0xF2800000u | (hw << 21) | (static_cast<uint32_t>(imm) << 5) |
         static_cast<uint32_t>(rd));
}

void JitCompiler::Asm::MovX(int rd, int rm) {
    // mov xD, xM is ORR xD, xzr, xM.
    Emit(0xAA0003E0u | (static_cast<uint32_t>(rm) << 16) | static_cast<uint32_t>(rd));
}

// Three-register data processing. `base` carries opcode + size bit.
static uint32_t Enc3(uint32_t base, int rd, int rn, int rm) {
    return base | (static_cast<uint32_t>(rm) << 16) | (static_cast<uint32_t>(rn) << 5) |
           static_cast<uint32_t>(rd);
}

void JitCompiler::Asm::AddW(int rd, int rn, int rm) { Emit(Enc3(0x0B000000u, rd, rn, rm)); }
void JitCompiler::Asm::SubW(int rd, int rn, int rm) { Emit(Enc3(0x4B000000u, rd, rn, rm)); }
void JitCompiler::Asm::AddX(int rd, int rn, int rm) { Emit(Enc3(0x8B000000u, rd, rn, rm)); }
void JitCompiler::Asm::SubX(int rd, int rn, int rm) { Emit(Enc3(0xCB000000u, rd, rn, rm)); }

void JitCompiler::Asm::MulW(int rd, int rn, int rm) {
    // MADD with Ra = zr.
    Emit(0x1B007C00u | (static_cast<uint32_t>(rm) << 16) | (static_cast<uint32_t>(rn) << 5) |
         static_cast<uint32_t>(rd));
}

void JitCompiler::Asm::MulX(int rd, int rn, int rm) {
    Emit(0x9B007C00u | (static_cast<uint32_t>(rm) << 16) | (static_cast<uint32_t>(rn) << 5) |
         static_cast<uint32_t>(rd));
}

void JitCompiler::Asm::SdivW(int rd, int rn, int rm) { Emit(Enc3(0x1AC00C00u, rd, rn, rm)); }
void JitCompiler::Asm::SdivX(int rd, int rn, int rm) { Emit(Enc3(0x9AC00C00u, rd, rn, rm)); }

void JitCompiler::Asm::MsubW(int rd, int rn, int rm, int ra) {
    Emit(0x1B008000u | (static_cast<uint32_t>(rm) << 16) |
         (static_cast<uint32_t>(ra) << 10) | (static_cast<uint32_t>(rn) << 5) |
         static_cast<uint32_t>(rd));
}

void JitCompiler::Asm::MsubX(int rd, int rn, int rm, int ra) {
    Emit(0x9B008000u | (static_cast<uint32_t>(rm) << 16) |
         (static_cast<uint32_t>(ra) << 10) | (static_cast<uint32_t>(rn) << 5) |
         static_cast<uint32_t>(rd));
}

void JitCompiler::Asm::NegW(int rd, int rm) {
    // neg wD, wM is SUB wD, wzr, wM.
    Emit(Enc3(0x4B000000u, rd, kZR, rm));
}

void JitCompiler::Asm::NegX(int rd, int rm) {
    Emit(Enc3(0xCB000000u, rd, kZR, rm));
}
void JitCompiler::Asm::MvnW(int rd, int rm) { Emit(0x2A2003E0u | (static_cast<uint32_t>(rm) << 16) | static_cast<uint32_t>(rd)); }
void JitCompiler::Asm::MvnX(int rd, int rm) { Emit(0xAA2003E0u | (static_cast<uint32_t>(rm) << 16) | static_cast<uint32_t>(rd)); }

void JitCompiler::Asm::AndW(int rd, int rn, int rm) { Emit(Enc3(0x0A000000u, rd, rn, rm)); }
void JitCompiler::Asm::OrrW(int rd, int rn, int rm) { Emit(Enc3(0x2A000000u, rd, rn, rm)); }
void JitCompiler::Asm::EorW(int rd, int rn, int rm) { Emit(Enc3(0x4A000000u, rd, rn, rm)); }
void JitCompiler::Asm::AndX(int rd, int rn, int rm) { Emit(Enc3(0x8A000000u, rd, rn, rm)); }
void JitCompiler::Asm::OrrX(int rd, int rn, int rm) { Emit(Enc3(0xAA000000u, rd, rn, rm)); }
void JitCompiler::Asm::EorX(int rd, int rn, int rm) { Emit(Enc3(0xCA000000u, rd, rn, rm)); }

void JitCompiler::Asm::LslW(int rd, int rn, int rm) { Emit(Enc3(0x1AC02000u, rd, rn, rm)); }
void JitCompiler::Asm::LsrW(int rd, int rn, int rm) { Emit(Enc3(0x1AC02400u, rd, rn, rm)); }
void JitCompiler::Asm::AsrW(int rd, int rn, int rm) { Emit(Enc3(0x1AC02800u, rd, rn, rm)); }
void JitCompiler::Asm::LslX(int rd, int rn, int rm) { Emit(Enc3(0x9AC02000u, rd, rn, rm)); }
void JitCompiler::Asm::LsrX(int rd, int rn, int rm) { Emit(Enc3(0x9AC02400u, rd, rn, rm)); }
void JitCompiler::Asm::AsrX(int rd, int rn, int rm) { Emit(Enc3(0x9AC02800u, rd, rn, rm)); }

void JitCompiler::Asm::CmpW(int rn, int rm) {
    // SUBS wzr, wN, wM
    Emit(Enc3(0x6B000000u, kZR, rn, rm));
}

void JitCompiler::Asm::CmpX(int rn, int rm) {
    Emit(Enc3(0xEB000000u, kZR, rn, rm));
}

void JitCompiler::Asm::CmpWImm(int rn, uint16_t imm) {
    // SUBS wzr, wN, #imm12
    Emit(0x7100001Fu | ((static_cast<uint32_t>(imm) & 0xFFFu) << 10) |
         (static_cast<uint32_t>(rn) << 5));
}

void JitCompiler::Asm::CmpXImm(int rn, uint16_t imm) {
    // SUBS xzr, xN, #imm12
    Emit(0xF100001Fu | ((static_cast<uint32_t>(imm) & 0xFFFu) << 10) |
         (static_cast<uint32_t>(rn) << 5));
}

void JitCompiler::Asm::SxtbW(int rd, int rn) {
    // SBFM wD, wN, #0, #7
    Emit(0x13001C00u | (static_cast<uint32_t>(rn) << 5) | static_cast<uint32_t>(rd));
}

void JitCompiler::Asm::SxthW(int rd, int rn) {
    // SBFM wD, wN, #0, #15
    Emit(0x13003C00u | (static_cast<uint32_t>(rn) << 5) | static_cast<uint32_t>(rd));
}

void JitCompiler::Asm::UxthW(int rd, int rn) {
    // UBFM wD, wN, #0, #15
    Emit(0x53003C00u | (static_cast<uint32_t>(rn) << 5) | static_cast<uint32_t>(rd));
}

void JitCompiler::Asm::Sxtw(int rd, int rn) {
    // SBFM xD, xN, #0, #31
    Emit(0x93407C00u | (static_cast<uint32_t>(rn) << 5) | static_cast<uint32_t>(rd));
}

void JitCompiler::Asm::Cset(int rd, Cond cond) {
    // CSINC wD, wzr, wzr, invert(cond). The condition field holds the INVERSE, which is
    // why the low bit is flipped: cset wD, eq encodes cond=ne.
    const uint32_t inv = static_cast<uint32_t>(cond) ^ 1u;
    Emit(0x1A9F07E0u | (inv << 12) | static_cast<uint32_t>(rd));
}

size_t JitCompiler::Asm::BranchPlaceholder() {
    const size_t at = code.size();
    Emit(0x14000000u);  // b #0, patched later
    return at;
}

size_t JitCompiler::Asm::BranchCondPlaceholder(Cond cond) {
    const size_t at = code.size();
    Emit(0x54000000u | static_cast<uint32_t>(cond));
    return at;
}

void JitCompiler::Asm::PatchBranch(size_t at, size_t target) {
    if (at >= code.size()) return;
    // Branch offsets are in instructions, relative to the branch itself.
    const int64_t delta = static_cast<int64_t>(target) - static_cast<int64_t>(at);
    uint32_t inst = code[at];
    if ((inst & 0xFC000000u) == 0x14000000u) {
        // B: imm26
        code[at] = 0x14000000u | (static_cast<uint32_t>(delta) & 0x03FFFFFFu);
    } else {
        // B.cond: imm19 at bit 5
        code[at] = (inst & 0xFF00001Fu) |
                   ((static_cast<uint32_t>(delta) & 0x7FFFFu) << 5);
    }
}

void JitCompiler::Asm::Ret() { Emit(0xD65F03C0u); }

// Compiler

bool JitCompiler::IsAvailable() {
    // Compiled code runs only on arm64; encoder stays available for tests.
#if defined(__aarch64__) || defined(__arm64__)
    // KUDROID_JIT=0 runs the interpreter only, without a rebuild.
    static const bool disabled = [] {
        const char* v = std::getenv("KUDROID_JIT");
        return v != nullptr && v[0] == '0' && v[1] == '\0';
    }();
    return !disabled && JitCache::IsAvailable();
#else
    return false;
#endif
}
size_t JitCompiler::CompiledCount() { return g_compiled.load(); }

size_t JitCompiler::RefusedCount() { return g_refused.load(); }

void* JitCompiler::AllocateAndCommit(const std::vector<uint32_t>& code) {
    if (code.empty()) return nullptr;
    const size_t bytes = code.size() * sizeof(uint32_t);
    ExecMemory::Region region = JitCache::Instance().Allocate(bytes);
    if (region.writeView == nullptr) {
        std::fprintf(stderr, "[KuART][JIT] allocation refused by executable-memory or pressure budget\n");
        return nullptr;
    }
    void* mem = region.writeView;
    ExecMemory::BeginWrite();
    std::memcpy(mem, code.data(), bytes);
    void* exec = JitCache::Instance().Commit(region, mem, bytes);
    return exec;
}

JitEntry JitCompiler::Compile(const DexMethod* method, std::string* reason,
                              const JitFieldResolver& fields) {
    if (!IsAvailable()) {
        if (reason != nullptr) *reason = "no executable memory";
        g_refused.fetch_add(1);
        return nullptr;
    }
    std::vector<uint32_t> code;
    if (!Generate(method, &code, reason, fields)) {
        g_refused.fetch_add(1);
        return nullptr;
    }
    void* entry = AllocateAndCommit(code);
    if (entry == nullptr) {
        if (reason != nullptr) *reason = "jit cache full";
        g_refused.fetch_add(1);
        return nullptr;
    }
    g_compiled.fetch_add(1);
    if (reason != nullptr) reason->clear();
    return reinterpret_cast<JitEntry>(entry);
}

bool JitCompiler::Generate(const DexMethod* method, std::vector<uint32_t>* out, std::string* reason,
                           const JitFieldResolver& fields) {
    const auto refuse = [&](const char* why) -> bool {
        if (reason != nullptr) *reason = why;
        return false;
    };

    if (method == nullptr || method->code_item == nullptr || method->dex_file == nullptr) {
        return refuse("no code item");
    }

    art::CodeItemDataAccessor accessor(*method->dex_file, method->code_item);
    // Methods with try blocks compile too: compiled code never throws. Every instruction
    // that can fail bails at its own dex_pc, where the interpreter raises the exception and
    // runs the matching handler; handlers start with move-exception, which bails as well.

    const uint16_t* insns = accessor.Insns();
    const uint32_t insns_size = accessor.InsnsSizeInCodeUnits();
    // 32-bit scaled load/store imm12 addresses at most 4095 * 4 = 16380 bytes (2047 vregs).
    if (method->registers_size > 2048) return refuse("too many registers");

    Asm a;
    // dex_pc to emitted index for branch patching.
    std::vector<size_t> pcToIndex(insns_size, SIZE_MAX);
    struct PendingBranch {
        size_t at;          // index in a.code
        uint32_t targetPc;  // dex_pc to land on
    };
    std::vector<PendingBranch> pending;

    // A backward branch first checks whether another thread waits for the VM lock and, if
    // so, hands the lock over (out of line) before evaluating the branch, as the
    // interpreter does every few instructions; a compiled loop never starves other threads.
    // Every vreg lives in the frame at an instruction boundary, so the hand-over sees the
    // same state the interpreter would.
    struct YieldStub {
        size_t check;   // b.ne to the stub
        size_t resume;  // instruction after the check
    };
    std::vector<YieldStub> yieldStubs;
    const auto emitYieldCheck = [&]() {
        EmitLoadPointer(a, kTmpD, fields.yield_flag);
        a.LdrW(kTmpD, kTmpD, 0);
        a.CmpWImm(kTmpD, 0);
        const size_t check = a.BranchCondPlaceholder(Asm::kNE);
        yieldStubs.push_back({check, a.code.size()});
    };

    // Bail to the interpreter at pc.
    const auto emitBail = [&](uint32_t pc) {
        // *out_pc = pc; return -1
        a.MovzW(kTmpA, static_cast<uint16_t>(pc & 0xFFFF));
        if ((pc >> 16) != 0) a.MovkW(kTmpA, static_cast<uint16_t>(pc >> 16), 16);
        a.StrW(kTmpA, kOutPc, 0);
        a.MovnW(0, 0);  // w0 = -1
        a.Ret();
    };

    for (uint32_t dex_pc = 0; dex_pc < insns_size;) {
        pcToIndex[dex_pc] = a.code.size();
        const Instruction* inst = Instruction::At(insns + dex_pc);
        const uint32_t next_pc = dex_pc + static_cast<uint32_t>(inst->SizeInCodeUnits());

        switch (inst->Opcode()) {
            case Instruction::NOP:
                break;

            // The caught exception lives in the frame object, not in the register array;
            // a handler is only ever entered from the interpreter. A throw bails so the
            // interpreter records the exception, its trace and the handler search.
            case Instruction::MOVE_EXCEPTION:
            case Instruction::THROW:
                emitBail(dex_pc);
                break;

            // fill-array-data copies a constant payload through a leaf helper. The payload is
            // validated against the code item once, at compile time; the helper checks the
            // array (null, element width, length) and returns 0 so the code bails and the
            // interpreter raises the exception.
            case Instruction::FILL_ARRAY_DATA: {
                if (fields.fill_array == nullptr) return refuse("no fill helper");
                const int32_t off = inst->VRegB_31t();
                const int64_t pbase = static_cast<int64_t>(dex_pc) + off;
                if (off <= 0 || pbase + 4 > insns_size) return refuse("array payload out of range");
                const uint16_t* payload = insns + pbase;
                uint32_t count = 0;
                std::memcpy(&count, payload + 2, sizeof(count));
                const uint64_t bytes = static_cast<uint64_t>(count) * payload[1];
                if (payload[0] != 0x0300u || payload[1] == 0 ||
                    static_cast<uint64_t>(pbase) * 2 + 8 + bytes > static_cast<uint64_t>(insns_size) * 2) {
                    return refuse("array payload out of range");
                }
                a.LdrX(kTmpB, kRegs, VRegOffset(inst->VRegA_31t()));
                EmitLoadPointer(a, kTmpC, payload);
                EmitLoadPointer(a, kTmpA, reinterpret_cast<const void*>(fields.fill_array));
                a.CallLeaf(kTmpA, kTmpB, kTmpC, kTmpD);
                a.CmpXImm(kTmpD, 0);
                const size_t filled = a.BranchCondPlaceholder(Asm::kNE);
                emitBail(dex_pc);
                a.PatchBranch(filled, a.code.size());
                break;
            }

            // Reference stores: null array and out-of-range index bail as for other stores.
            // A null value or one whose class is exactly the component type stores directly;
            // anything else asks the subtype helper and bails on a mismatch, so the
            // interpreter raises ArrayStoreException.
            case Instruction::APUT_OBJECT: {
                if (fields.is_instance == nullptr) return refuse("no type resolver");
                a.LdrX(kTmpA, kRegs, VRegOffset(inst->VRegB_23x()));
                a.CmpX(kTmpA, kZR);
                const size_t notNull = a.BranchCondPlaceholder(Asm::kNE);
                emitBail(dex_pc);
                a.PatchBranch(notNull, a.code.size());
                a.LdrW(kTmpB, kRegs, VRegOffset(inst->VRegC_23x()));
                a.LdrW(kTmpC, kTmpA, kArrayLengthOffset);
                a.CmpW(kTmpB, kTmpC);
                const size_t inRange = a.BranchCondPlaceholder(Asm::kLO);
                emitBail(dex_pc);
                a.PatchBranch(inRange, a.code.size());
                // x9 = array, x10 = value; the element check reads both classes.
                a.LdrX(kTmpB, kRegs, VRegOffset(inst->VRegA_23x()));
                a.CmpX(kTmpB, kZR);
                const size_t storeNull = a.BranchCondPlaceholder(Asm::kEQ);
                a.LdrX(kTmpC, kTmpA, 0);                       // array class
                a.CmpX(kTmpC, kZR);
                const size_t noArrayClass = a.BranchCondPlaceholder(Asm::kEQ);
                a.LdrX(kTmpC, kTmpC, kComponentOffset);        // component class
                a.CmpX(kTmpC, kZR);
                const size_t noComponent = a.BranchCondPlaceholder(Asm::kEQ);
                a.LdrX(kTmpD, kTmpB, 0);                       // value class
                a.CmpX(kTmpD, kZR);
                const size_t noValueClass = a.BranchCondPlaceholder(Asm::kEQ);
                a.CmpX(kTmpD, kTmpC);
                const size_t exact = a.BranchCondPlaceholder(Asm::kEQ);
                EmitLoadPointer(a, 13, reinterpret_cast<const void*>(fields.is_instance));
                a.CallLeaf(13, kTmpD, kTmpC, kTmpD);
                a.CmpXImm(kTmpD, 0);
                const size_t passed = a.BranchCondPlaceholder(Asm::kNE);
                emitBail(dex_pc);
                // The interpreter stores without a check when a class is missing; so does this.
                a.PatchBranch(storeNull, a.code.size());
                a.PatchBranch(noArrayClass, a.code.size());
                a.PatchBranch(noComponent, a.code.size());
                a.PatchBranch(noValueClass, a.code.size());
                a.PatchBranch(exact, a.code.size());
                a.PatchBranch(passed, a.code.size());
                // Reload after the call: only x0-x2 survive it.
                a.LdrX(kTmpA, kRegs, VRegOffset(inst->VRegB_23x()));
                a.LdrW(kTmpC, kRegs, VRegOffset(inst->VRegC_23x()));
                a.LdrX(kTmpB, kRegs, VRegOffset(inst->VRegA_23x()));
                a.Sxtw(kTmpC, kTmpC);
                a.AddXImm(kTmpD, kTmpA, kArrayDataOffset);
                a.StrXReg(kTmpB, kTmpD, kTmpC);
                break;
            }

            // Moves: one 64-bit slot copy covers every width.
            case Instruction::MOVE:
            case Instruction::MOVE_OBJECT:
            case Instruction::MOVE_WIDE:
                a.LdrX(kTmpA, kRegs, VRegOffset(inst->VRegB_12x()));
                a.StrX(kTmpA, kRegs, VRegOffset(inst->VRegA_12x()));
                break;
            case Instruction::MOVE_FROM16:
            case Instruction::MOVE_OBJECT_FROM16:
            case Instruction::MOVE_WIDE_FROM16:
                a.LdrX(kTmpA, kRegs, VRegOffset(inst->VRegB_22x()));
                a.StrX(kTmpA, kRegs, VRegOffset(inst->VRegA_22x()));
                break;
            case Instruction::MOVE_16:
            case Instruction::MOVE_OBJECT_16:
            case Instruction::MOVE_WIDE_16:
                a.LdrX(kTmpA, kRegs, VRegOffset(inst->VRegB_32x()));
                a.StrX(kTmpA, kRegs, VRegOffset(inst->VRegA_32x()));
                break;

            // Constants.
            case Instruction::CONST_4: {
                // The 4-bit literal is signed; DexValue::Int zero-extends the upper
                // half, so the whole slot is written to keep it consistent with the
                // interpreter (which assigns a fresh DexValue).
                const int32_t v = inst->VRegB_11n();
                a.MovzX(kTmpA, static_cast<uint16_t>(static_cast<uint32_t>(v) & 0xFFFF));
                if ((static_cast<uint32_t>(v) >> 16) != 0) {
                    a.MovkX(kTmpA, static_cast<uint16_t>(static_cast<uint32_t>(v) >> 16), 16);
                }
                a.StrX(kTmpA, kRegs, VRegOffset(inst->VRegA_11n()));
                break;
            }
            case Instruction::CONST_16: {
                const int32_t v = inst->VRegB_21s();
                a.MovzX(kTmpA, static_cast<uint16_t>(static_cast<uint32_t>(v) & 0xFFFF));
                if ((static_cast<uint32_t>(v) >> 16) != 0) {
                    a.MovkX(kTmpA, static_cast<uint16_t>(static_cast<uint32_t>(v) >> 16), 16);
                }
                a.StrX(kTmpA, kRegs, VRegOffset(inst->VRegA_21s()));
                break;
            }
            case Instruction::CONST: {
                const uint32_t v = static_cast<uint32_t>(inst->VRegB_31i());
                a.MovzX(kTmpA, static_cast<uint16_t>(v & 0xFFFF));
                if ((v >> 16) != 0) a.MovkX(kTmpA, static_cast<uint16_t>(v >> 16), 16);
                a.StrX(kTmpA, kRegs, VRegOffset(inst->VRegA_31i()));
                break;
            }
            case Instruction::CONST_HIGH16: {
                const uint16_t hi = static_cast<uint16_t>(inst->VRegB_21h());
                a.MovzX(kTmpA, 0);
                if (hi != 0) a.MovkX(kTmpA, hi, 16);
                a.StrX(kTmpA, kRegs, VRegOffset(inst->VRegA_21h()));
                break;
            }
            case Instruction::CONST_WIDE_16:
            case Instruction::CONST_WIDE_32:
            case Instruction::CONST_WIDE:
            case Instruction::CONST_WIDE_HIGH16: {
                uint64_t v = 0;
                uint32_t dst = 0;
                switch (inst->Opcode()) {
                    case Instruction::CONST_WIDE_16:
                        v = static_cast<uint64_t>(static_cast<int64_t>(inst->VRegB_21s()));
                        dst = inst->VRegA_21s();
                        break;
                    case Instruction::CONST_WIDE_32:
                        v = static_cast<uint64_t>(static_cast<int64_t>(inst->VRegB_31i()));
                        dst = inst->VRegA_31i();
                        break;
                    case Instruction::CONST_WIDE:
                        v = static_cast<uint64_t>(inst->VRegB_51l());
                        dst = inst->VRegA_51l();
                        break;
                    default:
                        v = static_cast<uint64_t>(static_cast<uint16_t>(inst->VRegB_21h())) << 48;
                        dst = inst->VRegA_21h();
                        break;
                }
                a.MovzX(kTmpA, static_cast<uint16_t>(v & 0xFFFFu));
                if (((v >> 16) & 0xFFFFu) != 0) {
                    a.MovkX(kTmpA, static_cast<uint16_t>((v >> 16) & 0xFFFFu), 16);
                }
                if (((v >> 32) & 0xFFFFu) != 0) {
                    a.MovkX(kTmpA, static_cast<uint16_t>((v >> 32) & 0xFFFFu), 32);
                }
                if (((v >> 48) & 0xFFFFu) != 0) {
                    a.MovkX(kTmpA, static_cast<uint16_t>((v >> 48) & 0xFFFFu), 48);
                }
                a.StrX(kTmpA, kRegs, VRegOffset(dst));
                break;
            }

            // Returns.
            case Instruction::RETURN_VOID:
            case Instruction::RETURN_VOID_NO_BARRIER:
                // Nothing is written to *out_result: the caller ignores it for a void
                // method, exactly as the interpreter's default-constructed DexValue is
                // ignored.
                a.MovzW(0, 0);
                a.Ret();
                break;
            case Instruction::RETURN:
            case Instruction::RETURN_OBJECT:
            case Instruction::RETURN_WIDE:
                a.LdrX(kTmpA, kRegs, VRegOffset(inst->VRegA_11x()));
                a.StrX(kTmpA, kResult, 0);
                a.MovzW(0, 0);
                a.Ret();
                break;

            // Int arithmetic, two source registers.
            case Instruction::ADD_INT:
            case Instruction::SUB_INT:
            case Instruction::MUL_INT:
            case Instruction::AND_INT:
            case Instruction::OR_INT:
            case Instruction::XOR_INT:
            case Instruction::SHL_INT:
            case Instruction::SHR_INT:
            case Instruction::USHR_INT: {
                a.LdrW(kTmpA, kRegs, VRegOffset(inst->VRegB_23x()));
                a.LdrW(kTmpB, kRegs, VRegOffset(inst->VRegC_23x()));
                switch (inst->Opcode()) {
                    case Instruction::ADD_INT: a.AddW(kTmpC, kTmpA, kTmpB); break;
                    case Instruction::SUB_INT: a.SubW(kTmpC, kTmpA, kTmpB); break;
                    case Instruction::MUL_INT: a.MulW(kTmpC, kTmpA, kTmpB); break;
                    case Instruction::AND_INT: a.AndW(kTmpC, kTmpA, kTmpB); break;
                    case Instruction::OR_INT:  a.OrrW(kTmpC, kTmpA, kTmpB); break;
                    case Instruction::XOR_INT: a.EorW(kTmpC, kTmpA, kTmpB); break;
                    // DEX masks the shift amount to 5 bits for int; arm64's variable
                    // shift already uses only the low 5 bits of the amount for the
                    // 32-bit form, so no explicit mask is needed.
                    case Instruction::SHL_INT: a.LslW(kTmpC, kTmpA, kTmpB); break;
                    case Instruction::SHR_INT: a.AsrW(kTmpC, kTmpA, kTmpB); break;
                    default:                   a.LsrW(kTmpC, kTmpA, kTmpB); break;
                }
                // Store the full slot so the upper 32 bits are defined: an int vreg
                // later read as part of a wide pair would otherwise see stale bytes.
                a.MovzX(kTmpA, 0);
                a.OrrX(kTmpA, kTmpA, kTmpC);
                a.MovzX(kTmpB, 0xFFFF);
                a.MovkX(kTmpB, 0xFFFF, 16);
                a.AndX(kTmpA, kTmpA, kTmpB);
                a.StrX(kTmpA, kRegs, VRegOffset(inst->VRegA_23x()));
                break;
            }

            // Long arithmetic.
            case Instruction::ADD_LONG:
            case Instruction::SUB_LONG:
            case Instruction::MUL_LONG:
            case Instruction::AND_LONG:
            case Instruction::OR_LONG:
            case Instruction::XOR_LONG:
            case Instruction::SHL_LONG:
            case Instruction::SHR_LONG:
            case Instruction::USHR_LONG: {
                a.LdrX(kTmpA, kRegs, VRegOffset(inst->VRegB_23x()));
                a.LdrX(kTmpB, kRegs, VRegOffset(inst->VRegC_23x()));
                switch (inst->Opcode()) {
                    case Instruction::ADD_LONG:  a.AddX(kTmpC, kTmpA, kTmpB); break;
                    case Instruction::SUB_LONG:  a.SubX(kTmpC, kTmpA, kTmpB); break;
                    case Instruction::MUL_LONG:  a.MulX(kTmpC, kTmpA, kTmpB); break;
                    case Instruction::AND_LONG:  a.AndX(kTmpC, kTmpA, kTmpB); break;
                    case Instruction::OR_LONG:   a.OrrX(kTmpC, kTmpA, kTmpB); break;
                    case Instruction::XOR_LONG:  a.EorX(kTmpC, kTmpA, kTmpB); break;
                    case Instruction::SHL_LONG:  a.LslX(kTmpC, kTmpA, kTmpB); break;
                    case Instruction::SHR_LONG:  a.AsrX(kTmpC, kTmpA, kTmpB); break;
                    default:                     a.LsrX(kTmpC, kTmpA, kTmpB); break;
                }
                a.StrX(kTmpC, kRegs, VRegOffset(inst->VRegA_23x()));
                break;
            }

            // Unary.
            case Instruction::NEG_INT:
            case Instruction::NOT_INT: {
                a.LdrW(kTmpA, kRegs, VRegOffset(inst->VRegB_12x()));
                if (inst->Opcode() == Instruction::NEG_INT) a.NegW(kTmpB, kTmpA);
                else a.MvnW(kTmpB, kTmpA);
                a.MovzX(kTmpC, 0xFFFF);
                a.MovkX(kTmpC, 0xFFFF, 16);
                a.AndX(kTmpB, kTmpB, kTmpC);
                a.StrX(kTmpB, kRegs, VRegOffset(inst->VRegA_12x()));
                break;
            }
            case Instruction::NEG_LONG:
            case Instruction::NOT_LONG: {
                a.LdrX(kTmpA, kRegs, VRegOffset(inst->VRegB_12x()));
                if (inst->Opcode() == Instruction::NEG_LONG) a.NegX(kTmpB, kTmpA);
                else a.MvnX(kTmpB, kTmpA);
                a.StrX(kTmpB, kRegs, VRegOffset(inst->VRegA_12x()));
                break;
            }
            case Instruction::INT_TO_LONG: {
                a.LdrW(kTmpA, kRegs, VRegOffset(inst->VRegB_12x()));
                a.Sxtw(kTmpB, kTmpA);
                a.StrX(kTmpB, kRegs, VRegOffset(inst->VRegA_12x()));
                break;
            }
            case Instruction::LONG_TO_INT: {
                a.LdrX(kTmpA, kRegs, VRegOffset(inst->VRegB_12x()));
                a.MovzX(kTmpC, 0xFFFF);
                a.MovkX(kTmpC, 0xFFFF, 16);
                a.AndX(kTmpA, kTmpA, kTmpC);
                a.StrX(kTmpA, kRegs, VRegOffset(inst->VRegA_12x()));
                break;
            }
            case Instruction::INT_TO_BYTE:
            case Instruction::INT_TO_CHAR:
            case Instruction::INT_TO_SHORT: {
                a.LdrW(kTmpA, kRegs, VRegOffset(inst->VRegB_12x()));
                if (inst->Opcode() == Instruction::INT_TO_BYTE) a.SxtbW(kTmpB, kTmpA);
                else if (inst->Opcode() == Instruction::INT_TO_CHAR) a.UxthW(kTmpB, kTmpA);
                else a.SxthW(kTmpB, kTmpA);
                a.StrX(kTmpB, kRegs, VRegOffset(inst->VRegA_12x()));
                break;
            }

            // Int arithmetic, 16-bit literal operand.
            case Instruction::ADD_INT_LIT16:
            case Instruction::RSUB_INT:
            case Instruction::MUL_INT_LIT16:
            case Instruction::AND_INT_LIT16:
            case Instruction::OR_INT_LIT16:
            case Instruction::XOR_INT_LIT16: {
                const int32_t lit = inst->VRegC_22s();
                a.LdrW(kTmpA, kRegs, VRegOffset(inst->VRegB_22s()));
                a.MovzW(kTmpB, static_cast<uint16_t>(static_cast<uint32_t>(lit) & 0xFFFF));
                if ((static_cast<uint32_t>(lit) >> 16) != 0) {
                    a.MovkW(kTmpB, static_cast<uint16_t>(static_cast<uint32_t>(lit) >> 16), 16);
                }
                switch (inst->Opcode()) {
                    case Instruction::ADD_INT_LIT16: a.AddW(kTmpC, kTmpA, kTmpB); break;
                    case Instruction::RSUB_INT:      a.SubW(kTmpC, kTmpB, kTmpA); break;
                    case Instruction::MUL_INT_LIT16: a.MulW(kTmpC, kTmpA, kTmpB); break;
                    case Instruction::AND_INT_LIT16: a.AndW(kTmpC, kTmpA, kTmpB); break;
                    case Instruction::OR_INT_LIT16:  a.OrrW(kTmpC, kTmpA, kTmpB); break;
                    default:                         a.EorW(kTmpC, kTmpA, kTmpB); break;
                }
                a.StrX(kTmpC, kRegs, VRegOffset(inst->VRegA_22s()));
                break;
            }

            // Int arithmetic, 8-bit literal operand.
            case Instruction::ADD_INT_LIT8:
            case Instruction::RSUB_INT_LIT8:
            case Instruction::MUL_INT_LIT8:
            case Instruction::AND_INT_LIT8:
            case Instruction::OR_INT_LIT8:
            case Instruction::XOR_INT_LIT8:
            case Instruction::SHL_INT_LIT8:
            case Instruction::SHR_INT_LIT8:
            case Instruction::USHR_INT_LIT8: {
                const int32_t lit = inst->VRegC_22b();
                a.LdrW(kTmpA, kRegs, VRegOffset(inst->VRegB_22b()));
                a.MovzW(kTmpB, static_cast<uint16_t>(static_cast<uint32_t>(lit) & 0xFFFF));
                if ((static_cast<uint32_t>(lit) >> 16) != 0) {
                    a.MovkW(kTmpB, static_cast<uint16_t>(static_cast<uint32_t>(lit) >> 16), 16);
                }
                switch (inst->Opcode()) {
                    case Instruction::ADD_INT_LIT8:  a.AddW(kTmpC, kTmpA, kTmpB); break;
                    case Instruction::RSUB_INT_LIT8: a.SubW(kTmpC, kTmpB, kTmpA); break;
                    case Instruction::MUL_INT_LIT8:  a.MulW(kTmpC, kTmpA, kTmpB); break;
                    case Instruction::AND_INT_LIT8:  a.AndW(kTmpC, kTmpA, kTmpB); break;
                    case Instruction::OR_INT_LIT8:   a.OrrW(kTmpC, kTmpA, kTmpB); break;
                    case Instruction::XOR_INT_LIT8:  a.EorW(kTmpC, kTmpA, kTmpB); break;
                    case Instruction::SHL_INT_LIT8:  a.LslW(kTmpC, kTmpA, kTmpB); break;
                    case Instruction::SHR_INT_LIT8:  a.AsrW(kTmpC, kTmpA, kTmpB); break;
                    default:                         a.LsrW(kTmpC, kTmpA, kTmpB); break;
                }
                a.StrX(kTmpC, kRegs, VRegOffset(inst->VRegA_22b()));
                break;
            }

            // /2addr forms: destination is also the first source.
            case Instruction::ADD_INT_2ADDR:
            case Instruction::SUB_INT_2ADDR:
            case Instruction::MUL_INT_2ADDR:
            case Instruction::AND_INT_2ADDR:
            case Instruction::OR_INT_2ADDR:
            case Instruction::XOR_INT_2ADDR:
            case Instruction::SHL_INT_2ADDR:
            case Instruction::SHR_INT_2ADDR:
            case Instruction::USHR_INT_2ADDR: {
                a.LdrW(kTmpA, kRegs, VRegOffset(inst->VRegA_12x()));
                a.LdrW(kTmpB, kRegs, VRegOffset(inst->VRegB_12x()));
                switch (inst->Opcode()) {
                    case Instruction::ADD_INT_2ADDR: a.AddW(kTmpC, kTmpA, kTmpB); break;
                    case Instruction::SUB_INT_2ADDR: a.SubW(kTmpC, kTmpA, kTmpB); break;
                    case Instruction::MUL_INT_2ADDR: a.MulW(kTmpC, kTmpA, kTmpB); break;
                    case Instruction::AND_INT_2ADDR: a.AndW(kTmpC, kTmpA, kTmpB); break;
                    case Instruction::OR_INT_2ADDR:  a.OrrW(kTmpC, kTmpA, kTmpB); break;
                    case Instruction::XOR_INT_2ADDR: a.EorW(kTmpC, kTmpA, kTmpB); break;
                    case Instruction::SHL_INT_2ADDR: a.LslW(kTmpC, kTmpA, kTmpB); break;
                    case Instruction::SHR_INT_2ADDR: a.AsrW(kTmpC, kTmpA, kTmpB); break;
                    default:                         a.LsrW(kTmpC, kTmpA, kTmpB); break;
                }
                a.MovzX(kTmpA, 0xFFFF);
                a.MovkX(kTmpA, 0xFFFF, 16);
                a.AndX(kTmpC, kTmpC, kTmpA);
                a.StrX(kTmpC, kRegs, VRegOffset(inst->VRegA_12x()));
                break;
            }
            case Instruction::ADD_LONG_2ADDR:
            case Instruction::SUB_LONG_2ADDR:
            case Instruction::MUL_LONG_2ADDR:
            case Instruction::AND_LONG_2ADDR:
            case Instruction::OR_LONG_2ADDR:
            case Instruction::XOR_LONG_2ADDR:
            case Instruction::SHL_LONG_2ADDR:
            case Instruction::SHR_LONG_2ADDR:
            case Instruction::USHR_LONG_2ADDR: {
                a.LdrX(kTmpA, kRegs, VRegOffset(inst->VRegA_12x()));
                a.LdrX(kTmpB, kRegs, VRegOffset(inst->VRegB_12x()));
                switch (inst->Opcode()) {
                    case Instruction::ADD_LONG_2ADDR:  a.AddX(kTmpC, kTmpA, kTmpB); break;
                    case Instruction::SUB_LONG_2ADDR:  a.SubX(kTmpC, kTmpA, kTmpB); break;
                    case Instruction::MUL_LONG_2ADDR:  a.MulX(kTmpC, kTmpA, kTmpB); break;
                    case Instruction::AND_LONG_2ADDR:  a.AndX(kTmpC, kTmpA, kTmpB); break;
                    case Instruction::OR_LONG_2ADDR:   a.OrrX(kTmpC, kTmpA, kTmpB); break;
                    case Instruction::XOR_LONG_2ADDR:  a.EorX(kTmpC, kTmpA, kTmpB); break;
                    case Instruction::SHL_LONG_2ADDR:  a.LslX(kTmpC, kTmpA, kTmpB); break;
                    case Instruction::SHR_LONG_2ADDR:  a.AsrX(kTmpC, kTmpA, kTmpB); break;
                    default:                           a.LsrX(kTmpC, kTmpA, kTmpB); break;
                }
                a.StrX(kTmpC, kRegs, VRegOffset(inst->VRegA_12x()));
                break;
            }

            // Comparisons producing -1/0/1.
            case Instruction::CMP_LONG: {
                // (b > c) - (b < c), via two csets. Branchless, and the only shape that
                // gives all three results without a jump.
                a.LdrX(kTmpA, kRegs, VRegOffset(inst->VRegB_23x()));
                a.LdrX(kTmpB, kRegs, VRegOffset(inst->VRegC_23x()));
                a.CmpX(kTmpA, kTmpB);
                a.Cset(kTmpC, Asm::kGT);
                a.Cset(kTmpA, Asm::kLT);
                a.SubW(kTmpC, kTmpC, kTmpA);
                a.MovzX(kTmpA, 0xFFFF);
                a.MovkX(kTmpA, 0xFFFF, 16);
                a.AndX(kTmpC, kTmpC, kTmpA);
                a.StrX(kTmpC, kRegs, VRegOffset(inst->VRegA_23x()));
                break;
            }

            // Unconditional branches.
            case Instruction::GOTO:
            case Instruction::GOTO_16:
            case Instruction::GOTO_32: {
                int32_t offset = 0;
                if (inst->Opcode() == Instruction::GOTO) offset = inst->VRegA_10t();
                else if (inst->Opcode() == Instruction::GOTO_16) offset = inst->VRegA_20t();
                else offset = inst->VRegA_30t();
                const int64_t target = static_cast<int64_t>(dex_pc) + offset;
                if (target < 0 || target >= insns_size) return refuse("goto out of range");
                if (target <= dex_pc) {
                    if (fields.yield_flag == nullptr || fields.yield == nullptr) return refuse("loop without yield hook");
                    emitYieldCheck();
                }
                pending.push_back({a.BranchPlaceholder(), static_cast<uint32_t>(target)});
                break;
            }

            // Conditional branches, two registers.
            // IF_EQ and IF_NE also compare 64-bit object references, while relational
            // branches operate on signed 32-bit ints.
            case Instruction::IF_EQ:
            case Instruction::IF_NE:
            case Instruction::IF_LT:
            case Instruction::IF_GE:
            case Instruction::IF_GT:
            case Instruction::IF_LE: {
                const int64_t target =
                    static_cast<int64_t>(dex_pc) + inst->VRegC_22t();
                if (target < 0 || target >= insns_size) return refuse("if out of range");
                if (target <= dex_pc) {
                    if (fields.yield_flag == nullptr || fields.yield == nullptr) return refuse("loop without yield hook");
                    emitYieldCheck();
                }
                if (inst->Opcode() == Instruction::IF_EQ || inst->Opcode() == Instruction::IF_NE) {
                    a.LdrX(kTmpA, kRegs, VRegOffset(inst->VRegA_22t()));
                    a.LdrX(kTmpB, kRegs, VRegOffset(inst->VRegB_22t()));
                    a.CmpX(kTmpA, kTmpB);
                } else {
                    a.LdrW(kTmpA, kRegs, VRegOffset(inst->VRegA_22t()));
                    a.LdrW(kTmpB, kRegs, VRegOffset(inst->VRegB_22t()));
                    a.CmpW(kTmpA, kTmpB);
                }
                Asm::Cond cond = Asm::kEQ;
                switch (inst->Opcode()) {
                    case Instruction::IF_EQ: cond = Asm::kEQ; break;
                    case Instruction::IF_NE: cond = Asm::kNE; break;
                    case Instruction::IF_LT: cond = Asm::kLT; break;
                    case Instruction::IF_GE: cond = Asm::kGE; break;
                    case Instruction::IF_GT: cond = Asm::kGT; break;
                    default:                 cond = Asm::kLE; break;
                }
                pending.push_back({a.BranchCondPlaceholder(cond),
                                   static_cast<uint32_t>(target)});
                break;
            }

            // Conditional branches against zero / null.
            case Instruction::IF_EQZ:
            case Instruction::IF_NEZ:
            case Instruction::IF_LTZ:
            case Instruction::IF_GEZ:
            case Instruction::IF_GTZ:
            case Instruction::IF_LEZ: {
                const int64_t target =
                    static_cast<int64_t>(dex_pc) + inst->VRegB_21t();
                if (target < 0 || target >= insns_size) return refuse("ifz out of range");
                if (target <= dex_pc) {
                    if (fields.yield_flag == nullptr || fields.yield == nullptr) return refuse("loop without yield hook");
                    emitYieldCheck();
                }
                if (inst->Opcode() == Instruction::IF_EQZ || inst->Opcode() == Instruction::IF_NEZ) {
                    a.LdrX(kTmpA, kRegs, VRegOffset(inst->VRegA_21t()));
                    a.CmpX(kTmpA, kZR);
                } else {
                    a.LdrW(kTmpA, kRegs, VRegOffset(inst->VRegA_21t()));
                    a.CmpWImm(kTmpA, 0);
                }
                Asm::Cond cond = Asm::kEQ;
                switch (inst->Opcode()) {
                    case Instruction::IF_EQZ: cond = Asm::kEQ; break;
                    case Instruction::IF_NEZ: cond = Asm::kNE; break;
                    case Instruction::IF_LTZ: cond = Asm::kLT; break;
                    case Instruction::IF_GEZ: cond = Asm::kGE; break;
                    case Instruction::IF_GTZ: cond = Asm::kGT; break;
                    default:                  cond = Asm::kLE; break;
                }
                pending.push_back({a.BranchCondPlaceholder(cond),
                                   static_cast<uint32_t>(target)});
                break;
            }

            // Arrays. A null array or an out-of-range index bails to the interpreter at this
            // instruction, which raises the exception; reference stores keep the
            // interpreter's ArrayStoreException check, so only primitive stores compile.
            case Instruction::ARRAY_LENGTH: {
                a.LdrX(kTmpA, kRegs, VRegOffset(inst->VRegB_12x()));
                a.CmpX(kTmpA, kZR);
                const size_t notNull = a.BranchCondPlaceholder(Asm::kNE);
                emitBail(dex_pc);
                a.PatchBranch(notNull, a.code.size());
                // A 32-bit load zero-extends, matching DexValue::Int's clean upper half.
                a.LdrW(kTmpB, kTmpA, kArrayLengthOffset);
                a.StrX(kTmpB, kRegs, VRegOffset(inst->VRegA_12x()));
                break;
            }
            case Instruction::AGET:
            case Instruction::AGET_WIDE:
            case Instruction::AGET_OBJECT:
            case Instruction::AGET_BOOLEAN:
            case Instruction::AGET_BYTE:
            case Instruction::AGET_CHAR:
            case Instruction::AGET_SHORT:
            case Instruction::APUT:
            case Instruction::APUT_WIDE:
            case Instruction::APUT_BOOLEAN:
            case Instruction::APUT_BYTE:
            case Instruction::APUT_CHAR:
            case Instruction::APUT_SHORT: {
                // kTmpA = array, kTmpB = index (sign-extended), kTmpC = element base.
                a.LdrX(kTmpA, kRegs, VRegOffset(inst->VRegB_23x()));
                a.CmpX(kTmpA, kZR);
                const size_t notNull = a.BranchCondPlaceholder(Asm::kNE);
                emitBail(dex_pc);
                a.PatchBranch(notNull, a.code.size());
                a.LdrW(kTmpB, kRegs, VRegOffset(inst->VRegC_23x()));
                a.LdrW(kTmpC, kTmpA, kArrayLengthOffset);
                // Unsigned compare covers both index < 0 and index >= length.
                a.CmpW(kTmpB, kTmpC);
                const size_t inRange = a.BranchCondPlaceholder(Asm::kLO);
                emitBail(dex_pc);
                a.PatchBranch(inRange, a.code.size());
                a.Sxtw(kTmpB, kTmpB);
                a.AddXImm(kTmpC, kTmpA, kArrayDataOffset);
                const uint32_t value = inst->VRegA_23x();
                switch (inst->Opcode()) {
                    case Instruction::AGET:
                        a.LdrWReg(kTmpA, kTmpC, kTmpB);
                        a.StrX(kTmpA, kRegs, VRegOffset(value));
                        break;
                    case Instruction::AGET_WIDE:
                    case Instruction::AGET_OBJECT:
                        a.LdrXReg(kTmpA, kTmpC, kTmpB);
                        a.StrX(kTmpA, kRegs, VRegOffset(value));
                        break;
                    case Instruction::AGET_BOOLEAN:
                        // Booleans are stored as 0/1; normalise like the interpreter.
                        a.LdrbReg(kTmpA, kTmpC, kTmpB);
                        a.CmpWImm(kTmpA, 0);
                        a.Cset(kTmpA, Asm::kNE);
                        a.StrX(kTmpA, kRegs, VRegOffset(value));
                        break;
                    case Instruction::AGET_BYTE:
                        a.LdrsbReg(kTmpA, kTmpC, kTmpB);
                        a.MovzX(kTmpB, 0xFFFF);
                        a.MovkX(kTmpB, 0xFFFF, 16);
                        a.AndX(kTmpA, kTmpA, kTmpB);
                        a.StrX(kTmpA, kRegs, VRegOffset(value));
                        break;
                    case Instruction::AGET_CHAR:
                        a.LdrhReg(kTmpA, kTmpC, kTmpB);
                        a.StrX(kTmpA, kRegs, VRegOffset(value));
                        break;
                    case Instruction::AGET_SHORT:
                        a.LdrshReg(kTmpA, kTmpC, kTmpB);
                        a.MovzX(kTmpB, 0xFFFF);
                        a.MovkX(kTmpB, 0xFFFF, 16);
                        a.AndX(kTmpA, kTmpA, kTmpB);
                        a.StrX(kTmpA, kRegs, VRegOffset(value));
                        break;
                    case Instruction::APUT:
                        a.LdrW(kTmpA, kRegs, VRegOffset(value));
                        a.StrWReg(kTmpA, kTmpC, kTmpB);
                        break;
                    case Instruction::APUT_WIDE:
                        a.LdrX(kTmpA, kRegs, VRegOffset(value));
                        a.StrXReg(kTmpA, kTmpC, kTmpB);
                        break;
                    case Instruction::APUT_BOOLEAN: {
                        a.LdrW(kTmpA, kRegs, VRegOffset(value));
                        a.MovzW(kTmpD, 1);
                        a.AndW(kTmpA, kTmpA, kTmpD);
                        a.StrbReg(kTmpA, kTmpC, kTmpB);
                        break;
                    }
                    case Instruction::APUT_BYTE:
                        a.LdrW(kTmpA, kRegs, VRegOffset(value));
                        a.StrbReg(kTmpA, kTmpC, kTmpB);
                        break;
                    default:  // APUT_CHAR, APUT_SHORT
                        a.LdrW(kTmpA, kRegs, VRegOffset(value));
                        a.StrhReg(kTmpA, kTmpC, kTmpB);
                        break;
                }
                break;
            }

            // String constants are interned objects that live as long as the linker, so the
            // pointer is embedded in the code.
            case Instruction::CONST_STRING:
            case Instruction::CONST_STRING_JUMBO: {
                if (fields.string == nullptr) return refuse("no string resolver");
                const bool jumbo = inst->Opcode() == Instruction::CONST_STRING_JUMBO;
                const uint32_t sidx = jumbo ? inst->VRegB_31c() : inst->VRegB_21c();
                if (sidx >= method->dex_file->NumStringIds()) return refuse("string index out of range");
                DexObject* str = fields.string(fields.context, method, sidx);
                if (str == nullptr) return refuse("unresolved string");
                EmitLoadPointer(a, kTmpA, str);
                a.StrX(kTmpA, kRegs, VRegOffset(jumbo ? inst->VRegA_31c() : inst->VRegA_21c()));
                break;
            }

            // Class constants and type checks. The class is resolved (never initialised) at
            // compile time; class metadata and class objects live as long as the linker.
            case Instruction::CONST_CLASS: {
                if (fields.type == nullptr || fields.class_object == nullptr) return refuse("no type resolver");
                DexClass* klass = fields.type(fields.context, method, inst->VRegB_21c());
                if (klass == nullptr) return refuse("unresolved class");
                DexObject* object = fields.class_object(fields.context, klass);
                if (object == nullptr) return refuse("no class object");
                EmitLoadPointer(a, kTmpA, object);
                a.StrX(kTmpA, kRegs, VRegOffset(inst->VRegA_21c()));
                break;
            }
            case Instruction::INSTANCE_OF: {
                if (fields.type == nullptr || fields.is_instance == nullptr) return refuse("no type resolver");
                DexClass* target = fields.type(fields.context, method, inst->VRegC_22c());
                if (target == nullptr) return refuse("unresolved class");
                // null gives 0, the exact class gives 1, anything else asks the subtype helper.
                a.LdrX(kTmpA, kRegs, VRegOffset(inst->VRegB_22c()));
                a.MovzX(kTmpD, 0);
                a.CmpX(kTmpA, kZR);
                const size_t isNull = a.BranchCondPlaceholder(Asm::kEQ);
                a.LdrX(kTmpB, kTmpA, 0);
                EmitLoadPointer(a, kTmpC, target);
                a.MovzX(kTmpD, 1);
                a.CmpX(kTmpB, kTmpC);
                const size_t exact = a.BranchCondPlaceholder(Asm::kEQ);
                EmitLoadPointer(a, kTmpA, reinterpret_cast<const void*>(fields.is_instance));
                a.CallLeaf(kTmpA, kTmpB, kTmpC, kTmpD);
                a.PatchBranch(isNull, a.code.size());
                a.PatchBranch(exact, a.code.size());
                a.StrX(kTmpD, kRegs, VRegOffset(inst->VRegA_22c()));
                break;
            }
            case Instruction::CHECK_CAST: {
                if (fields.type == nullptr || fields.is_instance == nullptr) return refuse("no type resolver");
                DexClass* target = fields.type(fields.context, method, inst->VRegB_21c());
                if (target == nullptr) return refuse("unresolved class");
                // A failing cast bails so the interpreter raises ClassCastException.
                a.LdrX(kTmpA, kRegs, VRegOffset(inst->VRegA_21c()));
                a.CmpX(kTmpA, kZR);
                const size_t isNull = a.BranchCondPlaceholder(Asm::kEQ);
                a.LdrX(kTmpB, kTmpA, 0);
                EmitLoadPointer(a, kTmpC, target);
                a.CmpX(kTmpB, kTmpC);
                const size_t exact = a.BranchCondPlaceholder(Asm::kEQ);
                EmitLoadPointer(a, kTmpA, reinterpret_cast<const void*>(fields.is_instance));
                a.CallLeaf(kTmpA, kTmpB, kTmpC, kTmpD);
                a.CmpXImm(kTmpD, 0);
                const size_t passed = a.BranchCondPlaceholder(Asm::kNE);
                emitBail(dex_pc);
                a.PatchBranch(isNull, a.code.size());
                a.PatchBranch(exact, a.code.size());
                a.PatchBranch(passed, a.code.size());
                break;
            }

            // Integer division. A zero divisor bails so the interpreter raises
            // ArithmeticException; sdiv already yields MIN_VALUE for MIN_VALUE / -1 and the
            // remainder is computed as a - (a / b) * b, which gives 0 there, as Java requires.
            case Instruction::DIV_INT:
            case Instruction::REM_INT:
            case Instruction::DIV_INT_2ADDR:
            case Instruction::REM_INT_2ADDR:
            case Instruction::DIV_LONG:
            case Instruction::REM_LONG:
            case Instruction::DIV_LONG_2ADDR:
            case Instruction::REM_LONG_2ADDR: {
                const Instruction::Code op = inst->Opcode();
                const bool twoAddr = op == Instruction::DIV_INT_2ADDR || op == Instruction::REM_INT_2ADDR ||
                                     op == Instruction::DIV_LONG_2ADDR || op == Instruction::REM_LONG_2ADDR;
                const bool wide = op == Instruction::DIV_LONG || op == Instruction::REM_LONG ||
                                  op == Instruction::DIV_LONG_2ADDR || op == Instruction::REM_LONG_2ADDR;
                const bool rem = op == Instruction::REM_INT || op == Instruction::REM_INT_2ADDR ||
                                 op == Instruction::REM_LONG || op == Instruction::REM_LONG_2ADDR;
                const uint32_t dst = twoAddr ? inst->VRegA_12x() : inst->VRegA_23x();
                const uint32_t lhs = twoAddr ? inst->VRegA_12x() : inst->VRegB_23x();
                const uint32_t rhs = twoAddr ? inst->VRegB_12x() : inst->VRegC_23x();
                if (wide) {
                    a.LdrX(kTmpA, kRegs, VRegOffset(lhs));
                    a.LdrX(kTmpB, kRegs, VRegOffset(rhs));
                    a.CmpXImm(kTmpB, 0);
                } else {
                    a.LdrW(kTmpA, kRegs, VRegOffset(lhs));
                    a.LdrW(kTmpB, kRegs, VRegOffset(rhs));
                    a.CmpWImm(kTmpB, 0);
                }
                const size_t nonZero = a.BranchCondPlaceholder(Asm::kNE);
                emitBail(dex_pc);
                a.PatchBranch(nonZero, a.code.size());
                if (wide) {
                    a.SdivX(kTmpC, kTmpA, kTmpB);
                    if (rem) a.MsubX(kTmpC, kTmpC, kTmpB, kTmpA);
                } else {
                    // W results clear the upper half, as DexValue::Int does.
                    a.SdivW(kTmpC, kTmpA, kTmpB);
                    if (rem) a.MsubW(kTmpC, kTmpC, kTmpB, kTmpA);
                }
                a.StrX(kTmpC, kRegs, VRegOffset(dst));
                break;
            }
            case Instruction::DIV_INT_LIT16:
            case Instruction::REM_INT_LIT16:
            case Instruction::DIV_INT_LIT8:
            case Instruction::REM_INT_LIT8: {
                const bool lit16 = inst->Opcode() == Instruction::DIV_INT_LIT16 ||
                                   inst->Opcode() == Instruction::REM_INT_LIT16;
                const bool rem = inst->Opcode() == Instruction::REM_INT_LIT16 ||
                                 inst->Opcode() == Instruction::REM_INT_LIT8;
                const int32_t lit = lit16 ? inst->VRegC_22s() : inst->VRegC_22b();
                const uint32_t dst = lit16 ? inst->VRegA_22s() : inst->VRegA_22b();
                const uint32_t src = lit16 ? inst->VRegB_22s() : inst->VRegB_22b();
                if (lit == 0) {
                    emitBail(dex_pc);
                    break;
                }
                a.LdrW(kTmpA, kRegs, VRegOffset(src));
                EmitLoadW(a, kTmpB, static_cast<uint32_t>(lit));
                a.SdivW(kTmpC, kTmpA, kTmpB);
                if (rem) a.MsubW(kTmpC, kTmpC, kTmpB, kTmpA);
                a.StrX(kTmpC, kRegs, VRegOffset(dst));
                break;
            }

            // Float and double arithmetic. AArch64 scalar FP is IEEE 754 with round to
            // nearest, the semantics Java mandates; a float result keeps the slot's upper
            // half clear, as DexValue::Float does. Remainders need fmod and stay interpreted.
            case Instruction::ADD_FLOAT:
            case Instruction::SUB_FLOAT:
            case Instruction::MUL_FLOAT:
            case Instruction::DIV_FLOAT:
            case Instruction::ADD_FLOAT_2ADDR:
            case Instruction::SUB_FLOAT_2ADDR:
            case Instruction::MUL_FLOAT_2ADDR:
            case Instruction::DIV_FLOAT_2ADDR:
            case Instruction::ADD_DOUBLE:
            case Instruction::SUB_DOUBLE:
            case Instruction::MUL_DOUBLE:
            case Instruction::DIV_DOUBLE:
            case Instruction::ADD_DOUBLE_2ADDR:
            case Instruction::SUB_DOUBLE_2ADDR:
            case Instruction::MUL_DOUBLE_2ADDR:
            case Instruction::DIV_DOUBLE_2ADDR: {
                const Instruction::Code op = inst->Opcode();
                const bool twoAddr = (op >= Instruction::ADD_FLOAT_2ADDR && op <= Instruction::DIV_FLOAT_2ADDR) ||
                                     (op >= Instruction::ADD_DOUBLE_2ADDR && op <= Instruction::DIV_DOUBLE_2ADDR);
                const bool wide = (op >= Instruction::ADD_DOUBLE && op <= Instruction::DIV_DOUBLE) ||
                                  (op >= Instruction::ADD_DOUBLE_2ADDR && op <= Instruction::DIV_DOUBLE_2ADDR);
                const uint32_t dst = twoAddr ? inst->VRegA_12x() : inst->VRegA_23x();
                const uint32_t lhs = twoAddr ? inst->VRegA_12x() : inst->VRegB_23x();
                const uint32_t rhs = twoAddr ? inst->VRegB_12x() : inst->VRegC_23x();
                // Position of the operation within its group of four: add, sub, mul, div.
                const Instruction::Code first = twoAddr ? (wide ? Instruction::ADD_DOUBLE_2ADDR : Instruction::ADD_FLOAT_2ADDR)
                                                        : (wide ? Instruction::ADD_DOUBLE : Instruction::ADD_FLOAT);
                const int kind = static_cast<int>(op) - static_cast<int>(first);
                if (wide) {
                    a.LdrD(kFpA, kRegs, VRegOffset(lhs));
                    a.LdrD(kFpB, kRegs, VRegOffset(rhs));
                    if (kind == 0) a.FaddD(kFpC, kFpA, kFpB);
                    else if (kind == 1) a.FsubD(kFpC, kFpA, kFpB);
                    else if (kind == 2) a.FmulD(kFpC, kFpA, kFpB);
                    else a.FdivD(kFpC, kFpA, kFpB);
                    a.StrD(kFpC, kRegs, VRegOffset(dst));
                } else {
                    a.LdrS(kFpA, kRegs, VRegOffset(lhs));
                    a.LdrS(kFpB, kRegs, VRegOffset(rhs));
                    if (kind == 0) a.FaddS(kFpC, kFpA, kFpB);
                    else if (kind == 1) a.FsubS(kFpC, kFpA, kFpB);
                    else if (kind == 2) a.FmulS(kFpC, kFpA, kFpB);
                    else a.FdivS(kFpC, kFpA, kFpB);
                    a.FmovWS(kTmpA, kFpC);
                    a.StrX(kTmpA, kRegs, VRegOffset(dst));
                }
                break;
            }
            case Instruction::REM_FLOAT:
            case Instruction::REM_DOUBLE:
            case Instruction::REM_FLOAT_2ADDR:
            case Instruction::REM_DOUBLE_2ADDR: {
                const Instruction::Code op = inst->Opcode();
                const bool twoAddr = op == Instruction::REM_FLOAT_2ADDR || op == Instruction::REM_DOUBLE_2ADDR;
                const bool wide = op == Instruction::REM_DOUBLE || op == Instruction::REM_DOUBLE_2ADDR;
                const uint32_t dst = twoAddr ? inst->VRegA_12x() : inst->VRegA_23x();
                const uint32_t lhs = twoAddr ? inst->VRegA_12x() : inst->VRegB_23x();
                const uint32_t rhs = twoAddr ? inst->VRegB_12x() : inst->VRegC_23x();
                a.LdrX(kTmpB, kRegs, VRegOffset(lhs));
                a.LdrX(kTmpC, kRegs, VRegOffset(rhs));
                EmitLoadPointer(a, kTmpA, reinterpret_cast<const void*>(wide ? &JitRemDouble : &JitRemFloat));
                a.CallLeaf(kTmpA, kTmpB, kTmpC, kTmpD);
                a.StrX(kTmpD, kRegs, VRegOffset(dst));
                break;
            }
            case Instruction::NEG_FLOAT:
                a.LdrS(kFpA, kRegs, VRegOffset(inst->VRegB_12x()));
                a.FnegS(kFpB, kFpA);
                a.FmovWS(kTmpA, kFpB);
                a.StrX(kTmpA, kRegs, VRegOffset(inst->VRegA_12x()));
                break;
            case Instruction::NEG_DOUBLE:
                a.LdrD(kFpA, kRegs, VRegOffset(inst->VRegB_12x()));
                a.FnegD(kFpB, kFpA);
                a.StrD(kFpB, kRegs, VRegOffset(inst->VRegA_12x()));
                break;

            // cmpl/cmpg: an unordered compare (NaN) gives -1 for cmpl and 1 for cmpg.
            // After fcmp, GT/MI hold only for ordered results and LT/HI also for unordered.
            case Instruction::CMPL_FLOAT:
            case Instruction::CMPG_FLOAT:
            case Instruction::CMPL_DOUBLE:
            case Instruction::CMPG_DOUBLE: {
                const Instruction::Code op = inst->Opcode();
                const bool wide = op == Instruction::CMPL_DOUBLE || op == Instruction::CMPG_DOUBLE;
                const bool nanIsGreater = op == Instruction::CMPG_FLOAT || op == Instruction::CMPG_DOUBLE;
                if (wide) {
                    a.LdrD(kFpA, kRegs, VRegOffset(inst->VRegB_23x()));
                    a.LdrD(kFpB, kRegs, VRegOffset(inst->VRegC_23x()));
                    a.FcmpD(kFpA, kFpB);
                } else {
                    a.LdrS(kFpA, kRegs, VRegOffset(inst->VRegB_23x()));
                    a.LdrS(kFpB, kRegs, VRegOffset(inst->VRegC_23x()));
                    a.FcmpS(kFpA, kFpB);
                }
                a.Cset(kTmpC, nanIsGreater ? Asm::kHI : Asm::kGT);
                a.Cset(kTmpA, nanIsGreater ? Asm::kMI : Asm::kLT);
                a.SubW(kTmpC, kTmpC, kTmpA);
                a.StrX(kTmpC, kRegs, VRegOffset(inst->VRegA_23x()));
                break;
            }

            // Conversions. fcvtzs maps NaN to 0 and saturates out-of-range values, exactly
            // the Java narrowing rule; scvtf and fcvt round to nearest.
            case Instruction::INT_TO_FLOAT:
            case Instruction::INT_TO_DOUBLE:
            case Instruction::LONG_TO_FLOAT:
            case Instruction::LONG_TO_DOUBLE:
            case Instruction::FLOAT_TO_INT:
            case Instruction::FLOAT_TO_LONG:
            case Instruction::FLOAT_TO_DOUBLE:
            case Instruction::DOUBLE_TO_INT:
            case Instruction::DOUBLE_TO_LONG:
            case Instruction::DOUBLE_TO_FLOAT: {
                const uint32_t dst = inst->VRegA_12x();
                const uint32_t src = inst->VRegB_12x();
                switch (inst->Opcode()) {
                    case Instruction::INT_TO_FLOAT:
                        a.LdrW(kTmpA, kRegs, VRegOffset(src));
                        a.ScvtfSW(kFpA, kTmpA);
                        a.FmovWS(kTmpB, kFpA);
                        a.StrX(kTmpB, kRegs, VRegOffset(dst));
                        break;
                    case Instruction::INT_TO_DOUBLE:
                        a.LdrW(kTmpA, kRegs, VRegOffset(src));
                        a.ScvtfDW(kFpA, kTmpA);
                        a.StrD(kFpA, kRegs, VRegOffset(dst));
                        break;
                    case Instruction::LONG_TO_FLOAT:
                        a.LdrX(kTmpA, kRegs, VRegOffset(src));
                        a.ScvtfSX(kFpA, kTmpA);
                        a.FmovWS(kTmpB, kFpA);
                        a.StrX(kTmpB, kRegs, VRegOffset(dst));
                        break;
                    case Instruction::LONG_TO_DOUBLE:
                        a.LdrX(kTmpA, kRegs, VRegOffset(src));
                        a.ScvtfDX(kFpA, kTmpA);
                        a.StrD(kFpA, kRegs, VRegOffset(dst));
                        break;
                    case Instruction::FLOAT_TO_INT:
                        a.LdrS(kFpA, kRegs, VRegOffset(src));
                        a.FcvtzsWS(kTmpA, kFpA);
                        a.StrX(kTmpA, kRegs, VRegOffset(dst));
                        break;
                    case Instruction::FLOAT_TO_LONG:
                        a.LdrS(kFpA, kRegs, VRegOffset(src));
                        a.FcvtzsXS(kTmpA, kFpA);
                        a.StrX(kTmpA, kRegs, VRegOffset(dst));
                        break;
                    case Instruction::FLOAT_TO_DOUBLE:
                        a.LdrS(kFpA, kRegs, VRegOffset(src));
                        a.FcvtDS(kFpB, kFpA);
                        a.StrD(kFpB, kRegs, VRegOffset(dst));
                        break;
                    case Instruction::DOUBLE_TO_INT:
                        a.LdrD(kFpA, kRegs, VRegOffset(src));
                        a.FcvtzsWD(kTmpA, kFpA);
                        a.StrX(kTmpA, kRegs, VRegOffset(dst));
                        break;
                    case Instruction::DOUBLE_TO_LONG:
                        a.LdrD(kFpA, kRegs, VRegOffset(src));
                        a.FcvtzsXD(kTmpA, kFpA);
                        a.StrX(kTmpA, kRegs, VRegOffset(dst));
                        break;
                    default:  // DOUBLE_TO_FLOAT
                        a.LdrD(kFpA, kRegs, VRegOffset(src));
                        a.FcvtSD(kFpB, kFpA);
                        a.FmovWS(kTmpA, kFpB);
                        a.StrX(kTmpA, kRegs, VRegOffset(dst));
                        break;
                }
                break;
            }

            // Switches. Targets are relative to the switch instruction; no match falls
            // through. A table entry is an unconditional branch patched like any other.
            case Instruction::PACKED_SWITCH:
            case Instruction::SPARSE_SWITCH: {
                const bool packed = inst->Opcode() == Instruction::PACKED_SWITCH;
                const int32_t off = inst->VRegB_31t();
                const int64_t pbase = static_cast<int64_t>(dex_pc) + off;
                if (off <= 0 || pbase + 2 > insns_size) return refuse("switch payload out of range");
                const uint16_t* payload = insns + pbase;
                const uint16_t count = payload[1];
                const uint64_t need = packed ? 4u + 2u * static_cast<uint64_t>(count)
                                             : 2u + 4u * static_cast<uint64_t>(count);
                if (payload[0] != (packed ? 0x0100u : 0x0200u) ||
                    static_cast<uint64_t>(pbase) + need > insns_size) {
                    return refuse("switch payload out of range");
                }
                if (!packed && count > 1024) return refuse("sparse switch too large");
                std::vector<uint32_t> targets(count);
                bool backward = false;
                for (uint16_t i = 0; i < count; ++i) {
                    int32_t rel = 0;
                    const uint16_t* word = packed ? payload + 4 + 2 * i : payload + 2 + 2 * count + 2 * i;
                    std::memcpy(&rel, word, sizeof(rel));
                    const int64_t dest = static_cast<int64_t>(dex_pc) + rel;
                    if (dest < 0 || dest >= insns_size) return refuse("switch target out of range");
                    targets[i] = static_cast<uint32_t>(dest);
                    backward = backward || dest <= dex_pc;
                }
                if (count == 0) break;
                if (backward) {
                    if (fields.yield_flag == nullptr || fields.yield == nullptr) return refuse("loop without yield hook");
                    emitYieldCheck();
                }
                a.LdrW(kTmpA, kRegs, VRegOffset(inst->VRegA_31t()));
                if (packed) {
                    int32_t firstKey = 0;
                    std::memcpy(&firstKey, payload + 2, sizeof(firstKey));
                    EmitLoadW(a, kTmpB, static_cast<uint32_t>(firstKey));
                    a.SubW(kTmpA, kTmpA, kTmpB);
                    EmitLoadW(a, kTmpB, count);
                    a.CmpW(kTmpA, kTmpB);
                    const size_t outside = a.BranchCondPlaceholder(Asm::kHS);
                    // adr points past itself, the add and the br: at the first table entry.
                    a.Adr(kTmpC, 12);
                    a.AddXUxtw2(kTmpC, kTmpC, kTmpA);
                    a.Br(kTmpC);
                    for (uint16_t i = 0; i < count; ++i) pending.push_back({a.BranchPlaceholder(), targets[i]});
                    a.PatchBranch(outside, a.code.size());
                } else {
                    for (uint16_t i = 0; i < count; ++i) {
                        int32_t key = 0;
                        std::memcpy(&key, payload + 2 + 2 * i, sizeof(key));
                        EmitLoadW(a, kTmpB, static_cast<uint32_t>(key));
                        a.CmpW(kTmpA, kTmpB);
                        pending.push_back({a.BranchCondPlaceholder(Asm::kEQ), targets[i]});
                    }
                }
                break;
            }

            // Static fields. The slot address is folded in at compile time: static storage is
            // sized once when the class is loaded and never moves. Until the declaring class
            // is initialised the instruction bails, so the interpreter runs <clinit> (and
            // reports its failure) exactly as before; afterwards a slot is read or written
            // whole, which is what the interpreter does for every static width.
            case Instruction::SGET:
            case Instruction::SGET_WIDE:
            case Instruction::SGET_OBJECT:
            case Instruction::SGET_BOOLEAN:
            case Instruction::SGET_BYTE:
            case Instruction::SGET_CHAR:
            case Instruction::SGET_SHORT:
            case Instruction::SPUT:
            case Instruction::SPUT_WIDE:
            case Instruction::SPUT_OBJECT:
            case Instruction::SPUT_BOOLEAN:
            case Instruction::SPUT_BYTE:
            case Instruction::SPUT_CHAR:
            case Instruction::SPUT_SHORT: {
                if (fields.static_field == nullptr) return refuse("no static field resolver");
                DexField* field = fields.static_field(fields.context, method, inst->VRegB_21c());
                if (field == nullptr || !field->IsStatic() || field->declaring_class == nullptr) {
                    return refuse("unresolved static field");
                }
                DexClass* owner = field->declaring_class;
                if (field->offset_or_slot >= owner->static_values.size()) {
                    return refuse("static slot out of range");
                }
                const DexValue* slot = owner->static_values.data() + field->offset_or_slot;
                if (owner->status != DexClass::Status::kInitialized) {
                    EmitLoadPointer(a, kTmpB, owner);
                    a.LdrW(kTmpC, kTmpB, kStatusOffset);
                    a.CmpWImm(kTmpC, static_cast<uint16_t>(kStatusInitialized));
                    const size_t ready = a.BranchCondPlaceholder(Asm::kEQ);
                    emitBail(dex_pc);
                    a.PatchBranch(ready, a.code.size());
                }
                EmitLoadPointer(a, kTmpB, slot);
                const uint32_t value = inst->VRegA_21c();
                const bool is_get = inst->Opcode() >= Instruction::SGET && inst->Opcode() <= Instruction::SGET_SHORT;
                if (is_get) {
                    a.LdrX(kTmpA, kTmpB, 0);
                    a.StrX(kTmpA, kRegs, VRegOffset(value));
                } else {
                    a.LdrX(kTmpA, kRegs, VRegOffset(value));
                    a.StrX(kTmpA, kTmpB, 0);
                }
                break;
            }

            // Instance fields. The offset is folded in at compile time and the receiver's
            // class must be exactly the field's declaring class; any other receiver class
            // bails so the interpreter runs its subclass and layout checks.
            case Instruction::IGET:
            case Instruction::IGET_WIDE:
            case Instruction::IGET_OBJECT:
            case Instruction::IGET_BOOLEAN:
            case Instruction::IGET_BYTE:
            case Instruction::IGET_CHAR:
            case Instruction::IGET_SHORT:
            case Instruction::IPUT:
            case Instruction::IPUT_WIDE:
            case Instruction::IPUT_OBJECT:
            case Instruction::IPUT_BOOLEAN:
            case Instruction::IPUT_BYTE:
            case Instruction::IPUT_CHAR:
            case Instruction::IPUT_SHORT: {
                if (fields.resolve == nullptr) return refuse("no field resolver");
                DexField* field = fields.resolve(fields.context, method, inst->VRegC_22c());
                if (field == nullptr || field->IsStatic() || field->declaring_class == nullptr) {
                    return refuse("unresolved field");
                }
                const Instruction::Code op = inst->Opcode();
                const uint32_t width = FieldWidth(op);
                const DexClass* owner = field->declaring_class;
                if (owner->object_size != 0 &&
                    static_cast<uint64_t>(field->offset_or_slot) + width > owner->object_size) {
                    return refuse("field outside object");
                }
                const uint64_t payload = static_cast<uint64_t>(sizeof(DexObject)) + field->offset_or_slot;
                // Scaled immediates need natural alignment and a 12-bit scaled offset.
                if (payload % width != 0 || payload / width > 4095u) return refuse("field offset not encodable");
                const uint32_t off = static_cast<uint32_t>(payload);
                const uint32_t value = inst->VRegA_22c();
                a.LdrX(kTmpA, kRegs, VRegOffset(inst->VRegB_22c()));
                a.CmpX(kTmpA, kZR);
                const size_t notNull = a.BranchCondPlaceholder(Asm::kNE);
                emitBail(dex_pc);
                a.PatchBranch(notNull, a.code.size());
                a.LdrX(kTmpB, kTmpA, 0);
                EmitLoadPointer(a, kTmpC, owner);
                a.CmpX(kTmpB, kTmpC);
                const size_t sameClass = a.BranchCondPlaceholder(Asm::kEQ);
                emitBail(dex_pc);
                a.PatchBranch(sameClass, a.code.size());
                switch (op) {
                    case Instruction::IGET:
                        a.LdrW(kTmpB, kTmpA, off);
                        a.StrX(kTmpB, kRegs, VRegOffset(value));
                        break;
                    case Instruction::IGET_WIDE:
                    case Instruction::IGET_OBJECT:
                        a.LdrX(kTmpB, kTmpA, off);
                        a.StrX(kTmpB, kRegs, VRegOffset(value));
                        break;
                    case Instruction::IGET_BOOLEAN:
                        a.Ldrb(kTmpB, kTmpA, off);
                        a.CmpWImm(kTmpB, 0);
                        a.Cset(kTmpB, Asm::kNE);
                        a.StrX(kTmpB, kRegs, VRegOffset(value));
                        break;
                    case Instruction::IGET_BYTE:
                        a.Ldrsb(kTmpB, kTmpA, off);
                        EmitZeroExtend32(a, kTmpB);
                        a.StrX(kTmpB, kRegs, VRegOffset(value));
                        break;
                    case Instruction::IGET_CHAR:
                        a.Ldrh(kTmpB, kTmpA, off);
                        a.StrX(kTmpB, kRegs, VRegOffset(value));
                        break;
                    case Instruction::IGET_SHORT:
                        a.Ldrsh(kTmpB, kTmpA, off);
                        EmitZeroExtend32(a, kTmpB);
                        a.StrX(kTmpB, kRegs, VRegOffset(value));
                        break;
                    case Instruction::IPUT:
                        a.LdrW(kTmpB, kRegs, VRegOffset(value));
                        a.StrW(kTmpB, kTmpA, off);
                        break;
                    case Instruction::IPUT_WIDE:
                    case Instruction::IPUT_OBJECT:
                        a.LdrX(kTmpB, kRegs, VRegOffset(value));
                        a.StrX(kTmpB, kTmpA, off);
                        break;
                    case Instruction::IPUT_BOOLEAN:
                        a.LdrW(kTmpB, kRegs, VRegOffset(value));
                        a.MovzW(kTmpD, 1);
                        a.AndW(kTmpB, kTmpB, kTmpD);
                        a.Strb(kTmpB, kTmpA, off);
                        break;
                    case Instruction::IPUT_BYTE:
                        a.LdrW(kTmpB, kRegs, VRegOffset(value));
                        a.Strb(kTmpB, kTmpA, off);
                        break;
                    default:  // IPUT_CHAR, IPUT_SHORT
                        a.LdrW(kTmpB, kRegs, VRegOffset(value));
                        a.Strh(kTmpB, kTmpA, off);
                        break;
                }
                break;
            }

            default:
                // Uncompiled opcodes refuse the method; partial compile gains nothing.
                return refuse(Instruction::Name(inst->Opcode()));
        }

        dex_pc = next_pc;
    }

    // Fall off the end: the verifier guarantees this is unreachable, but emitting a bail
    // means an unreachable path cannot run into whatever code follows in the block.
    emitBail(insns_size);

    // Yield stubs: hand the VM lock over, then continue with the branch that asked.
    for (const YieldStub& stub : yieldStubs) {
        const int64_t delta = static_cast<int64_t>(a.code.size()) - static_cast<int64_t>(stub.check);
        if (delta >= (1LL << 18)) return refuse("branch displacement overflow");
        a.PatchBranch(stub.check, a.code.size());
        EmitLoadPointer(a, kTmpA, reinterpret_cast<const void*>(fields.yield));
        a.CallLeaf(kTmpA, kZR, kZR, kTmpD);
        a.PatchBranch(a.BranchPlaceholder(), stub.resume);
    }

    for (const PendingBranch& b : pending) {
        if (b.targetPc >= pcToIndex.size() || pcToIndex[b.targetPc] == SIZE_MAX) {
            return refuse("branch target not an instruction boundary");
        }
        const int64_t delta =
            static_cast<int64_t>(pcToIndex[b.targetPc]) - static_cast<int64_t>(b.at);
        const bool uncond = (a.code[b.at] & 0xFC000000u) == 0x14000000u;
        const int64_t limit = uncond ? (1LL << 25) : (1LL << 18);
        if (delta < -limit || delta >= limit) {
            return refuse("branch displacement overflow");
        }
        a.PatchBranch(b.at, pcToIndex[b.targetPc]);
    }

    *out = std::move(a.code);
    if (reason != nullptr) reason->clear();
    return true;
}

}  // namespace
}  // namespace
