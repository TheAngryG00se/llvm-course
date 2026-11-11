// Text assembler for the RD ISA: source -> vector of decoded instructions.
#ifndef RD_ASM_PARSER_H
#define RD_ASM_PARSER_H

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace rd {

enum Opcode : uint32_t {
#define ISA_(Name, Operands, Execute) OP_##Name,
#include "isa.h"
#undef ISA_
  OP_COUNT
};

struct OpInfo {
  const char *Name;
  const char *Operands;
};

extern const OpInfo OP_INFO[OP_COUNT];

struct Instr {
  uint32_t Op = 0;
  uint32_t R1 = 0;
  uint32_t R2 = 0;
  uint32_t R3 = 0;
  uint32_t Imm = 0; // immediate, float bits or target PC
  uint32_t Line = 0;
};

struct Program {
  std::vector<Instr> Instrs;
  std::map<std::string, uint32_t> Labels;  // label -> PC
  std::map<uint32_t, std::string> PCLabels; // PC -> label (first one wins)
};

// Returns false and fills Error on a syntax error.
bool parseAsm(const std::string &FileName, Program &Prog, std::string &Error);

// One instruction back in assembler syntax.
std::string formatInstr(const Program &Prog, const Instr &I);

} // namespace rd

#endif // RD_ASM_PARSER_H
