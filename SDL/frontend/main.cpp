#include "language.h"

extern "C" {
#include "sim.h"
}

#include "llvm/ExecutionEngine/GenericValue.h"
#include "llvm/ExecutionEngine/MCJIT.h"
#include "llvm/IR/Module.h"
#include "llvm/IR/Verifier.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Support/TargetSelect.h"
#include "llvm/Support/raw_ostream.h"

#include <exception>

namespace {

int run(std::unique_ptr<llvm::Module> module) {
  if (llvm::InitializeNativeTarget() ||
      llvm::InitializeNativeTargetAsmPrinter()) {
    llvm::errs() << "could not initialize the native LLVM target\n";
    return 1;
  }
  auto *app = module->getFunction("app");
  auto *quit = module->getFunction("should_quit");
  auto *key = module->getFunction("is_key_pressed");
  auto *pixel = module->getFunction("put_pixel");
  auto *present = module->getFunction("flush");

  std::string error;
  std::unique_ptr<llvm::ExecutionEngine> engine(
      llvm::EngineBuilder(std::move(module))
          .setEngineKind(llvm::EngineKind::JIT)
          .setErrorStr(&error)
          .create());
  if (!engine) {
    llvm::errs() << "could not create ExecutionEngine: " << error << '\n';
    return 1;
  }

  engine->addGlobalMapping(quit, reinterpret_cast<void *>(should_quit));
  engine->addGlobalMapping(key, reinterpret_cast<void *>(is_key_pressed));
  engine->addGlobalMapping(pixel, reinterpret_cast<void *>(put_pixel));
  engine->addGlobalMapping(present, reinterpret_cast<void *>(flush));
  engine->finalizeObject();
  engine->runFunction(app, {});
  return 0;
}

void usage(llvm::raw_ostream &out, const char *name) {
  out << "Usage: " << name << " [--dump=FILE] [--no-run] SOURCE.rd\n";
}

} // namespace

int main(int argc, char **argv) {
  llvm::StringRef source, dump;
  bool execute = true;
  if (argc == 2 && llvm::StringRef(argv[1]) == "--help") {
    usage(llvm::outs(), argv[0]);
    return 0;
  }
  for (int i = 1; i < argc; ++i) {
    llvm::StringRef arg = argv[i];
    if (arg.startswith("--dump=") && arg.size() > 7 && dump.empty())
      dump = arg.drop_front(7);
    else if (arg == "--no-run")
      execute = false;
    else if (source.empty() && !arg.empty() && arg.front() != '-')
      source = arg;
    else {
      usage(llvm::errs(), argv[0]);
      return 2;
    }
  }
  if (source.empty()) {
    usage(llvm::errs(), argv[0]);
    return 2;
  }
  if (!dump.empty() &&
      (dump == source || llvm::sys::fs::equivalent(source, dump))) {
    llvm::errs() << dump << ": IR output would overwrite the source program\n";
    return 2;
  }
  auto file = llvm::MemoryBuffer::getFile(source);
  if (!file) {
    llvm::errs() << source << ": " << file.getError().message() << '\n';
    return 1;
  }
  llvm::LLVMContext ctx;
  try {
    auto module = rd::compile(rd::parse((*file)->getBuffer()), ctx);
    if (llvm::verifyModule(*module, &llvm::errs()))
      return 1;

    if (!dump.empty()) {
      std::error_code error;
      llvm::raw_fd_ostream out(dump, error, llvm::sys::fs::OF_Text);
      if (!error) {
        module->print(out, nullptr);
        out.close();
        error = out.error();
        out.clear_error();
      }
      if (error) {
        llvm::errs() << dump << ": " << error.message() << '\n';
        return 1;
      }
    }
    return execute ? run(std::move(module)) : 0;
  } catch (const std::exception &error) {
    llvm::errs() << source << ':' << error.what() << '\n';
    return 1;
  }
}
