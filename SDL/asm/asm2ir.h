// Common part of the ASM2IR generators. The program becomes one function
// `void app()`: a basic block per branch target, B/BNZ/BZ/EXIT as IR control
// flow, every other instruction emitted by a mode-specific callback. The
// register files and memory are globals regX/regF/mem.
#ifndef RD_ASM2IR_H
#define RD_ASM2IR_H

#include "asm_parser.h"

#include "llvm/IR/IRBuilder.h"
#include "llvm/IR/LLVMContext.h"
#include "llvm/IR/Module.h"

#include <functional>
#include <memory>
#include <string>

namespace rd {

class Asm2IR {
public:
  // External state: regX/regF/mem are declarations bound to the arrays of
  // machine.h at run time (the do_<NAME> functions work on them).
  // Otherwise the module owns zero-initialized globals and is self-contained.
  explicit Asm2IR(bool ExternalState);

  using EmitFn = std::function<void(const Instr &)>;
  using ResolveFn = std::function<void *(const std::string &)>;

  // Builds app(); Emit is called for every non-control-flow instruction.
  bool build(const Program &Prog, const EmitFn &Emit, std::string &Error);
  // Verifies the module and optionally prints it to DumpPath.
  bool finish(const std::string &DumpPath, std::string &Error);
  // Runs app() in MCJIT; Resolve maps external function names to addresses.
  bool run(const ResolveFn &Resolve, std::string &Error);

  llvm::Value *ptrX(uint32_t R);
  llvm::Value *ptrF(uint32_t R);
  llvm::Value *loadX(uint32_t R);
  llvm::Value *loadF(uint32_t R);
  void storeX(uint32_t R, llvm::Value *V);
  void storeF(uint32_t R, llvm::Value *V);
  llvm::Value *ptrMem(llvm::Value *Addr); // float* to mem[Addr]
  llvm::Value *floatImm(uint32_t Bits);

  llvm::LLVMContext Ctx;
  std::unique_ptr<llvm::Module> M;
  llvm::IRBuilder<> B;
  llvm::Function *App;

private:
  bool ExternalState;
  llvm::ArrayType *RegXTy, *RegFTy, *MemTy;
  llvm::GlobalVariable *RegX, *RegF, *Mem;
};

// Shared main() of the generators:
//   <tool> <file.s> [--dump=out.ll] [--no-run]
using EmitFactory = std::function<Asm2IR::EmitFn(Asm2IR &)>;
int asm2irMain(int argc, char **argv, bool ExternalState,
               const EmitFactory &MakeEmit, const Asm2IR::ResolveFn &Resolve);

} // namespace rd

#endif // RD_ASM2IR_H
