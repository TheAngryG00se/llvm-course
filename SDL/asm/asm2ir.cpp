#include "asm2ir.h"
#include "machine.h"

#include "llvm/ExecutionEngine/ExecutionEngine.h"
#include "llvm/ExecutionEngine/GenericValue.h"
#include "llvm/ExecutionEngine/MCJIT.h"
#include "llvm/IR/Verifier.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/Host.h"
#include "llvm/Support/TargetSelect.h"
#include "llvm/Support/raw_ostream.h"

#include <vector>

using namespace llvm;

namespace rd {

Asm2IR::Asm2IR(bool ExternalState)
    : M(std::make_unique<Module>("rd_asm", Ctx)), B(Ctx),
      ExternalState(ExternalState) {
  M->setTargetTriple(sys::getDefaultTargetTriple());
  RegXTy = ArrayType::get(B.getInt32Ty(), REG_COUNT);
  RegFTy = ArrayType::get(B.getFloatTy(), REG_COUNT);
  MemTy = ArrayType::get(B.getInt32Ty(), MEM_WORDS);

  auto makeGlobal = [&](ArrayType *Ty, const char *Name) {
    if (ExternalState)
      return new GlobalVariable(*M, Ty, false, GlobalValue::ExternalLinkage,
                                nullptr, Name);
    return new GlobalVariable(*M, Ty, false, GlobalValue::InternalLinkage,
                              ConstantAggregateZero::get(Ty), Name);
  };
  RegX = makeGlobal(RegXTy, "regX");
  RegF = makeGlobal(RegFTy, "regF");
  Mem = makeGlobal(MemTy, "mem");

  App = Function::Create(FunctionType::get(B.getVoidTy(), false),
                         Function::ExternalLinkage, "app", M.get());
}

Value *Asm2IR::ptrX(uint32_t R) {
  return B.CreateConstInBoundsGEP2_32(RegXTy, RegX, 0, R);
}

Value *Asm2IR::ptrF(uint32_t R) {
  return B.CreateConstInBoundsGEP2_32(RegFTy, RegF, 0, R);
}

Value *Asm2IR::loadX(uint32_t R) { return B.CreateLoad(B.getInt32Ty(), ptrX(R)); }

Value *Asm2IR::loadF(uint32_t R) { return B.CreateLoad(B.getFloatTy(), ptrF(R)); }

void Asm2IR::storeX(uint32_t R, Value *V) { B.CreateStore(V, ptrX(R)); }

void Asm2IR::storeF(uint32_t R, Value *V) { B.CreateStore(V, ptrF(R)); }

Value *Asm2IR::ptrMem(Value *Addr) {
  Value *Index = B.CreateZExt(Addr, B.getInt64Ty());
  Value *Word = B.CreateInBoundsGEP(MemTy, Mem, {B.getInt64(0), Index});
  return B.CreateBitCast(Word, B.getFloatTy()->getPointerTo());
}

Value *Asm2IR::floatImm(uint32_t Bits) {
  return ConstantFP::get(Ctx, APFloat(APFloat::IEEEsingle(), APInt(32, Bits)));
}

static bool isTerminator(uint32_t Op) {
  return Op == OP_B || Op == OP_BNZ || Op == OP_BZ || Op == OP_EXIT;
}

bool Asm2IR::build(const Program &Prog, const EmitFn &Emit, std::string &Error) {
  const uint32_t Size = (uint32_t)Prog.Instrs.size();

  // A block starts at PC 0, at every label and after every terminator.
  std::vector<bool> Starts(Size, false);
  Starts[0] = true;
  for (auto &[Label, PC] : Prog.Labels) {
    if (PC >= Size) {
      Error = "label '" + Label + "' points past the last instruction";
      return false;
    }
    Starts[PC] = true;
  }
  for (uint32_t PC = 0; PC + 1 < Size; ++PC)
    if (isTerminator(Prog.Instrs[PC].Op))
      Starts[PC + 1] = true;

  std::vector<BasicBlock *> Blocks(Size, nullptr);
  for (uint32_t PC = 0; PC < Size; ++PC) {
    if (!Starts[PC])
      continue;
    auto It = Prog.PCLabels.find(PC);
    std::string Name = It != Prog.PCLabels.end() ? It->second : "pc" + std::to_string(PC);
    Blocks[PC] = BasicBlock::Create(Ctx, Name, App);
  }

  B.SetInsertPoint(Blocks[0]);
  for (uint32_t PC = 0; PC < Size; ++PC) {
    if (PC != 0 && Blocks[PC]) {
      if (!B.GetInsertBlock()->getTerminator())
        B.CreateBr(Blocks[PC]);
      B.SetInsertPoint(Blocks[PC]);
    }

    const Instr &I = Prog.Instrs[PC];
    if ((I.Op == OP_BNZ || I.Op == OP_BZ) && PC + 1 == Size) {
      Error = "line " + std::to_string(I.Line) + ": branch falls off the end";
      return false;
    }
    if (I.Op == OP_B) {
      B.CreateBr(Blocks[I.Imm]);
    } else if (I.Op == OP_BNZ) {
      B.CreateCondBr(B.CreateICmpNE(loadX(I.R1), B.getInt32(0)), Blocks[I.Imm],
                     Blocks[PC + 1]);
    } else if (I.Op == OP_BZ) {
      B.CreateCondBr(B.CreateICmpEQ(loadX(I.R1), B.getInt32(0)), Blocks[I.Imm],
                     Blocks[PC + 1]);
    } else if (I.Op == OP_EXIT) {
      B.CreateRetVoid();
    } else {
      Emit(I);
    }
  }
  if (!B.GetInsertBlock()->getTerminator()) {
    Error = "control falls off the end of the program";
    return false;
  }
  return true;
}

bool Asm2IR::finish(const std::string &DumpPath, std::string &Error) {
  if (!DumpPath.empty()) {
    std::error_code EC;
    raw_fd_ostream Out(DumpPath, EC, sys::fs::OF_Text);
    if (EC) {
      Error = DumpPath + ": " + EC.message();
      return false;
    }
    M->print(Out, nullptr);
  }
  raw_string_ostream Msg(Error);
  return !verifyModule(*M, &Msg);
}

bool Asm2IR::run(const ResolveFn &Resolve, std::string &Error) {
  InitializeNativeTarget();
  InitializeNativeTargetAsmPrinter();

  std::unique_ptr<ExecutionEngine> EE(EngineBuilder(std::move(M))
                                          .setEngineKind(EngineKind::JIT)
                                          .setErrorStr(&Error)
                                          .create());
  if (!EE)
    return false;
  EE->InstallLazyFunctionCreator([&](const std::string &Name) -> void * {
    if (void *Addr = Resolve(Name))
      return Addr;
    errs() << "[EE] unresolved external: " << Name << '\n';
    return nullptr;
  });
  if (ExternalState) {
    EE->addGlobalMapping(RegX, X);
    EE->addGlobalMapping(RegF, F);
    EE->addGlobalMapping(Mem, MEM);
  }
  EE->finalizeObject();
  EE->runFunction(App, {});
  return true;
}

int asm2irMain(int argc, char **argv, bool ExternalState,
               const EmitFactory &MakeEmit, const Asm2IR::ResolveFn &Resolve) {
  std::string File, DumpPath;
  bool Run = true;
  bool BadArgs = false;
  for (int I = 1; I < argc; ++I) {
    StringRef Arg(argv[I]);
    if (Arg.startswith("--dump="))
      DumpPath = Arg.drop_front(7).str();
    else if (Arg == "--no-run")
      Run = false;
    else if (File.empty() && !Arg.startswith("-"))
      File = Arg.str();
    else
      BadArgs = true;
  }
  if (File.empty() || BadArgs) {
    errs() << "usage: " << argv[0] << " <file.s> [--dump=out.ll] [--no-run]\n";
    return 1;
  }

  Program Prog;
  std::string Error;
  if (!parseAsm(File, Prog, Error)) {
    errs() << "[RD] " << Error << '\n';
    return 1;
  }

  Asm2IR Gen(ExternalState);
  if (!Gen.build(Prog, MakeEmit(Gen), Error)) {
    errs() << "[RD] " << File << ": " << Error << '\n';
    return 1;
  }
  if (!Gen.finish(DumpPath, Error)) {
    errs() << "[VERIFICATION] FAIL\n" << Error;
    return 1;
  }
  errs() << "[VERIFICATION] OK\n";

  if (Run && !Gen.run(Resolve, Error)) {
    errs() << "[EE] " << Error << '\n';
    return 1;
  }
  return 0;
}

} // namespace rd
