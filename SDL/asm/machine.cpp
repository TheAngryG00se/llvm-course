#include "machine.h"

extern "C" {
#include "sim.h"
}

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace rd {

uint32_t X[REG_COUNT];
float F[REG_COUNT];
uint32_t MEM[MEM_WORDS];
uint32_t NextPC;
bool Running;

static float asF(uint32_t Bits) {
  float Value;
  std::memcpy(&Value, &Bits, sizeof(Value));
  return Value;
}

static void checkAddr(uint32_t Addr) {
  if (Addr >= MEM_WORDS) {
    std::fprintf(stderr, "[RD] memory access out of range: %u\n", Addr);
    std::exit(1);
  }
}

static float ldF(uint32_t Addr) {
  checkAddr(Addr);
  return asF(MEM[Addr]);
}

static void stF(uint32_t Addr, float Value) {
  checkAddr(Addr);
  std::memcpy(&MEM[Addr], &Value, sizeof(Value));
}

// Unused fields are part of the uniform signature.
#pragma clang diagnostic ignored "-Wunused-parameter"

#define ISA_(Name, Operands, Execute) \
  void do_##Name(uint32_t R1, uint32_t R2, uint32_t R3, uint32_t Imm) { Execute; }
#include "isa.h"
#undef ISA_

} // namespace rd
