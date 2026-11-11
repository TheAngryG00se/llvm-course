// RD ISA interpreter: every instruction, control flow included, is executed
// by calling its emulating function do_<NAME> (no IR is generated).
//   rd-asm <file.s> [--stats]
// --stats prints dynamic instruction counts per opcode to stderr on exit.
#include "asm_parser.h"
#include "machine.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

using namespace rd;

static const Handler HANDLERS[OP_COUNT] = {
#define ISA_(Name, Operands, Execute) do_##Name,
#include "isa.h"
#undef ISA_
};

static void printStats(const uint64_t *Counts) {
  uint64_t Total = 0;
  std::vector<uint32_t> Ops;
  for (uint32_t Op = 0; Op < OP_COUNT; ++Op) {
    Total += Counts[Op];
    if (Counts[Op] != 0)
      Ops.push_back(Op);
  }
  std::sort(Ops.begin(), Ops.end(),
            [&](uint32_t A, uint32_t B) { return Counts[A] > Counts[B]; });
  std::fprintf(stderr, "executed %llu instructions\n", (unsigned long long)Total);
  for (uint32_t Op : Ops)
    std::fprintf(stderr, "  %-12s %14llu %6.2f%%\n", OP_INFO[Op].Name,
                 (unsigned long long)Counts[Op], 100.0 * Counts[Op] / Total);
}

int main(int argc, char **argv) {
  bool Stats = argc == 3 && std::strcmp(argv[2], "--stats") == 0;
  if (argc != 2 && !Stats) {
    std::fprintf(stderr, "usage: %s <file.s> [--stats]\n", argv[0]);
    return 1;
  }

  Program Prog;
  std::string Error;
  if (!parseAsm(argv[1], Prog, Error)) {
    std::fprintf(stderr, "[RD] %s\n", Error.c_str());
    return 1;
  }

  uint64_t Counts[OP_COUNT] = {};
  const uint32_t Size = (uint32_t)Prog.Instrs.size();
  uint32_t PC = 0;
  Running = true;
  while (Running) {
    if (PC >= Size) {
      std::fprintf(stderr, "[RD] PC out of range: %u\n", PC);
      return 1;
    }
    const Instr &I = Prog.Instrs[PC];
    NextPC = PC + 1;
    HANDLERS[I.Op](I.R1, I.R2, I.R3, I.Imm);
    if (Stats)
      ++Counts[I.Op];
    PC = NextPC;
  }

  if (Stats)
    printStats(Counts);
  return 0;
}
