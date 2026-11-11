// ASM2IR, variant 1: every instruction except control flow becomes a call
// to its emulating function do_<NAME>(R1, R2, R3, Imm) from machine.cpp;
// B/BNZ/BZ/EXIT become IR branches. regX/regF/mem are bound to the
// emulator's arrays.
#include "asm2ir.h"
#include "machine.h"

using namespace llvm;
using namespace rd;

static void *const HANDLERS[OP_COUNT] = {
#define ISA_(Name, Operands, Execute) reinterpret_cast<void *>(do_##Name),
#include "isa.h"
#undef ISA_
};

int main(int argc, char **argv) {
  auto MakeEmit = [](Asm2IR &G) -> Asm2IR::EmitFn {
    Type *I32 = G.B.getInt32Ty();
    FunctionType *HandlerTy =
        FunctionType::get(G.B.getVoidTy(), {I32, I32, I32, I32}, false);
    return [&G, HandlerTy](const Instr &I) {
      FunctionCallee Handler = G.M->getOrInsertFunction(
          std::string("do_") + OP_INFO[I.Op].Name, HandlerTy);
      G.B.CreateCall(Handler, {G.B.getInt32(I.R1), G.B.getInt32(I.R2),
                               G.B.getInt32(I.R3), G.B.getInt32(I.Imm)});
    };
  };
  auto Resolve = [](const std::string &Name) -> void * {
    for (uint32_t Op = 0; Op < OP_COUNT; ++Op)
      if (Name == std::string("do_") + OP_INFO[Op].Name)
        return HANDLERS[Op];
    return nullptr;
  };
  return asm2irMain(argc, argv, /*ExternalState=*/true, MakeEmit, Resolve);
}
