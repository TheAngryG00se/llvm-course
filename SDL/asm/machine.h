// RD machine state and the instruction-emulating functions do_<NAME>,
// shared by the interpreter and (later) the ASM2IR generators.
#ifndef RD_MACHINE_H
#define RD_MACHINE_H

#include <cstdint>

namespace rd {

constexpr uint32_t REG_COUNT = 32;

// Memory layout (in words), see ISA.md.
constexpr uint32_t GRID_WORDS = 800u * 600u;
constexpr uint32_t MEM_U = 0u;
constexpr uint32_t MEM_V = MEM_U + GRID_WORDS;
constexpr uint32_t MEM_U_NEXT = MEM_V + GRID_WORDS;
constexpr uint32_t MEM_V_NEXT = MEM_U_NEXT + GRID_WORDS;
constexpr uint32_t MEM_PRESET_F = MEM_V_NEXT + GRID_WORDS;
constexpr uint32_t MEM_PRESET_K = MEM_PRESET_F + 5u;
constexpr uint32_t MEM_WORDS = MEM_PRESET_K + 5u;

extern uint32_t X[REG_COUNT];
extern float F[REG_COUNT];
extern uint32_t MEM[MEM_WORDS];
extern uint32_t NextPC;
extern bool Running;

// Signature shared by every instruction: the four encoding fields.
using Handler = void (*)(uint32_t R1, uint32_t R2, uint32_t R3, uint32_t Imm);

#define ISA_(Name, Operands, Execute) \
  void do_##Name(uint32_t R1, uint32_t R2, uint32_t R3, uint32_t Imm);
#include "isa.h"
#undef ISA_

} // namespace rd

#endif // RD_MACHINE_H
