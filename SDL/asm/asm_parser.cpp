// Syntax: one instruction or label per line, '#' starts a comment.
//   label:
//       MNEMONIC op1 op2 ...
// Registers are x0..x31 / f0..f31, integer immediates are decimal or 0x-hex
// (negative values wrap to u32), float immediates are decimal literals.
#include "asm_parser.h"
#include "machine.h"

#include <cstring>
#include <fstream>
#include <sstream>

namespace rd {

const OpInfo OP_INFO[OP_COUNT] = {
#define ISA_(Name, Operands, Execute) {#Name, Operands},
#include "isa.h"
#undef ISA_
};

static bool parseReg(const std::string &Tok, char Kind, uint32_t &Reg) {
  if (Tok.size() < 2 || Tok[0] != Kind)
    return false;
  size_t Pos = 0;
  unsigned long Value;
  try {
    Value = std::stoul(Tok.substr(1), &Pos, 10);
  } catch (...) {
    return false;
  }
  if (Pos != Tok.size() - 1 || Value >= REG_COUNT)
    return false;
  Reg = (uint32_t)Value;
  return true;
}

static bool parseInt(const std::string &Tok, uint32_t &Imm) {
  size_t Pos = 0;
  long long Value;
  try {
    Value = std::stoll(Tok, &Pos, 0);
  } catch (...) {
    return false;
  }
  if (Pos != Tok.size() || Value < INT32_MIN || Value > UINT32_MAX)
    return false;
  Imm = (uint32_t)Value;
  return true;
}

static bool parseFloat(const std::string &Tok, uint32_t &Imm) {
  size_t Pos = 0;
  float Value;
  try {
    Value = std::stof(Tok, &Pos);
  } catch (...) {
    return false;
  }
  if (Pos != Tok.size())
    return false;
  std::memcpy(&Imm, &Value, sizeof(Imm));
  return true;
}

static bool findOpcode(const std::string &Name, uint32_t &Op) {
  for (uint32_t I = 0; I < OP_COUNT; ++I) {
    if (Name == OP_INFO[I].Name) {
      Op = I;
      return true;
    }
  }
  return false;
}

bool parseAsm(const std::string &FileName, Program &Prog, std::string &Error) {
  std::ifstream Input(FileName);
  if (!Input.is_open()) {
    Error = "can't open " + FileName;
    return false;
  }

  // Label operands are resolved after the whole file is read.
  std::vector<std::pair<size_t, std::string>> Fixups;
  std::string Line;
  uint32_t LineNo = 0;
  while (std::getline(Input, Line)) {
    ++LineNo;
    std::string Where = FileName + ":" + std::to_string(LineNo) + ": ";
    size_t Comment = Line.find('#');
    if (Comment != std::string::npos)
      Line.erase(Comment);

    std::istringstream Tokens(Line);
    std::string Tok;
    if (!(Tokens >> Tok))
      continue;

    if (Tok.back() == ':') {
      std::string Label = Tok.substr(0, Tok.size() - 1);
      uint32_t PC = (uint32_t)Prog.Instrs.size();
      if (Label.empty() || !Prog.Labels.emplace(Label, PC).second) {
        Error = Where + "bad or duplicate label '" + Label + "'";
        return false;
      }
      Prog.PCLabels.emplace(PC, Label);
      if (Tokens >> Tok) {
        Error = Where + "label must be on its own line";
        return false;
      }
      continue;
    }

    Instr I;
    I.Line = LineNo;
    if (!findOpcode(Tok, I.Op)) {
      Error = Where + "unknown instruction '" + Tok + "'";
      return false;
    }
    uint32_t *Regs[] = {&I.R1, &I.R2, &I.R3};
    size_t NextReg = 0;
    for (const char *Kind = OP_INFO[I.Op].Operands; *Kind; ++Kind) {
      if (!(Tokens >> Tok)) {
        Error = Where + "missing operand for " + OP_INFO[I.Op].Name;
        return false;
      }
      bool Ok = true;
      if (*Kind == 'x' || *Kind == 'f')
        Ok = parseReg(Tok, *Kind, *Regs[NextReg++]);
      else if (*Kind == 'i')
        Ok = parseInt(Tok, I.Imm);
      else if (*Kind == 'F')
        Ok = parseFloat(Tok, I.Imm);
      else
        Fixups.emplace_back(Prog.Instrs.size(), Tok);
      if (!Ok) {
        Error = Where + "bad operand '" + Tok + "' (expected " +
                std::string(1, *Kind) + ")";
        return false;
      }
    }
    if (Tokens >> Tok) {
      Error = Where + "extra operand '" + Tok + "'";
      return false;
    }
    Prog.Instrs.push_back(I);
  }

  for (auto &[Index, Label] : Fixups) {
    auto It = Prog.Labels.find(Label);
    if (It == Prog.Labels.end()) {
      Error = FileName + ":" + std::to_string(Prog.Instrs[Index].Line) +
              ": unknown label '" + Label + "'";
      return false;
    }
    Prog.Instrs[Index].Imm = It->second;
  }
  if (Prog.Instrs.empty()) {
    Error = FileName + ": no instructions";
    return false;
  }
  return true;
}

std::string formatInstr(const Program &Prog, const Instr &I) {
  std::ostringstream Out;
  Out << OP_INFO[I.Op].Name;
  const uint32_t Regs[] = {I.R1, I.R2, I.R3};
  size_t NextReg = 0;
  for (const char *Kind = OP_INFO[I.Op].Operands; *Kind; ++Kind) {
    Out << ' ';
    if (*Kind == 'x' || *Kind == 'f') {
      Out << *Kind << Regs[NextReg++];
    } else if (*Kind == 'i') {
      Out << (int32_t)I.Imm;
    } else if (*Kind == 'F') {
      float Value;
      std::memcpy(&Value, &I.Imm, sizeof(Value));
      Out << Value;
    } else {
      auto It = Prog.PCLabels.find(I.Imm);
      Out << (It != Prog.PCLabels.end() ? It->second : std::to_string(I.Imm));
    }
  }
  return Out.str();
}

} // namespace rd
