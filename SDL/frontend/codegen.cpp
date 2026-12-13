#include "language.h"

#include "llvm/ADT/APFloat.h"
#include "llvm/IR/Constants.h"
#include "llvm/IR/IRBuilder.h"
#include "llvm/IR/Module.h"
#include "llvm/Support/Error.h"

#include <charconv>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <unordered_map>

namespace rd {
namespace {

using namespace llvm;

struct Binding {
  Value *value;
  // Null for a direct SSA value. Otherwise value is a pointer to storage.
  llvm::Type *storage = nullptr;
  bool writable = false;
};

uint32_t parseUInt(Token token) {
  uint32_t result;
  auto digits = token.text;
  int base = 10;
  if (digits.size() > 2 && (digits[1] == 'x' || digits[1] == 'X')) {
    digits.remove_prefix(2);
    base = 16;
  }
  auto parsed = std::from_chars(digits.data(), digits.data() + digits.size(),
                                result, base);
  if (parsed.ec != std::errc{} || parsed.ptr != digits.data() + digits.size())
    error(token, "integer literal out of range for u32");
  return result;
}

bool intrinsic(std::string_view name) {
  return name == "prev" || name == "next" || name == "clamp01";
}

const char *typeName(llvm::Type *type) {
  if (type->isIntegerTy(32))
    return "u32";
  if (type->isFloatTy())
    return "f32";
  if (type->isIntegerTy(1))
    return "bool";
  return "void";
}

class Codegen {
  using Scope = std::unordered_map<std::string_view, Binding>;

  LLVMContext &ctx;
  std::unique_ptr<Module> module;
  IRBuilder<> builder;
  Scope globals;
  std::vector<Scope> scopes;
  llvm::Function *currentFunction = nullptr;

  llvm::Type *irType(Type type) {
    switch (type) {
    case Type::U32:
      return builder.getInt32Ty();
    case Type::F32:
      return builder.getFloatTy();
    case Type::Bool:
      return builder.getInt1Ty();
    case Type::Void:
      return builder.getVoidTy();
    }
    llvm_unreachable("unknown type");
  }

  Value *require(Value *value, llvm::Type *expected, Token at) {
    if (value->getType() != expected)
      error(at, std::string("expected ") + typeName(expected) + ", got " +
                    typeName(value->getType()));
    return value;
  }

  BasicBlock *block(const char *label) {
    return BasicBlock::Create(ctx, label, currentFunction);
  }

  bool terminated() { return builder.GetInsertBlock()->getTerminator(); }

  Binding *local(std::string_view name) {
    for (auto scope = scopes.rbegin(); scope != scopes.rend(); ++scope) {
      auto found = scope->find(name);
      if (found != scope->end())
        return &found->second;
    }
    return nullptr;
  }

  Binding lookup(Token token) {
    if (auto *binding = local(token.text))
      return *binding;
    auto found = globals.find(token.text);
    if (found == globals.end())
      error(token, "unknown variable '" + std::string(token.text) + "'");
    return found->second;
  }

  void checkGlobalName(Token name) {
    if (globals.count(name.text) || module->getFunction(name.text) ||
        intrinsic(name.text))
      error(name,
            "duplicate or reserved name '" + std::string(name.text) + "'");
  }

  void bind(Token name, Binding binding) {
    if (!scopes.back().emplace(name.text, binding).second)
      error(name, "duplicate local name '" + std::string(name.text) + "'");
  }

  void variable(Token name, Value *value) {
    // Declarations inside loops reuse a slot in the function's entry block.
    BasicBlock &entry = currentFunction->getEntryBlock();
    IRBuilder<> allocas(&entry, entry.begin());
    auto *slot = allocas.CreateAlloca(value->getType(), nullptr, name.text);
    builder.CreateStore(value, slot);
    bind(name, {slot, value->getType(), true});
  }

  Constant *literal(const Expr &expr) {
    switch (expr.token.kind) {
    case Kind::UInt:
      return builder.getInt32(parseUInt(expr.token));
    case Kind::True:
      return builder.getTrue();
    case Kind::False:
      return builder.getFalse();
    case Kind::Float: {
      APFloat number(APFloat::IEEEsingle());
      auto status = number.convertFromString(expr.token.text,
                                             APFloat::rmNearestTiesToEven);
      if (!status) {
        consumeError(status.takeError());
        error(expr.token, "invalid f32 literal");
      }
      if (*status & APFloat::opOverflow)
        error(expr.token, "floating-point literal out of range for f32");
      return ConstantFP::get(ctx, number);
    }
    default:
      llvm_unreachable("not a literal");
    }
  }

  Value *negate(Value *value, Token token) {
    auto *type = value->getType();
    if (type->isFloatTy())
      return builder.CreateFNeg(value);
    return builder.CreateNeg(require(value, builder.getInt32Ty(), token));
  }

  Constant *constant(const Expr &expr, llvm::Type *expected) {
    Value *value = expr.form == Expr::Unary
                       ? negate(literal(expr.operands.front()), expr.token)
                       : literal(expr);
    return cast<Constant>(require(value, expected, expr.token));
  }

  uint32_t dimension(Token token) {
    uint32_t size;
    if (token.kind == Kind::UInt) {
      size = parseUInt(token);
    } else {
      auto found = globals.find(token.text);
      auto *value = found == globals.end() || found->second.storage
                        ? nullptr
                        : dyn_cast<ConstantInt>(found->second.value);
      if (!value || !value->getType()->isIntegerTy(32))
        error(token, "dimension must name an earlier u32 constant");
      size = value->getZExtValue();
    }
    if (size == 0)
      error(token, "dimension must be positive");
    return size;
  }

  void global(const Global &decl) {
    checkGlobalName(decl.name);
    auto *element = irType(decl.type);
    if (decl.dimensions.empty()) {
      globals.emplace(decl.name.text,
                      Binding{constant(decl.initializer.front(), element)});
      return;
    }

    llvm::Type *storage;
    Constant *init;
    uint32_t first = dimension(decl.dimensions.front());
    if (decl.field) {
      uint32_t cols = dimension(decl.dimensions.back());
      uint64_t bytesPerRow = uint64_t(cols) * (decl.type == Type::Bool ? 1 : 4);
      if (first > std::numeric_limits<int64_t>::max() / bytesPerRow)
        error(decl.name, "field size exceeds the LLVM address range");
      storage = ArrayType::get(ArrayType::get(element, cols), first);
      init = ConstantAggregateZero::get(storage);
    } else {
      if (decl.initializer.size() != first)
        error(decl.name,
              "table initializer length does not match its dimension");
      auto *array = ArrayType::get(element, first);
      std::vector<Constant *> values;
      for (const Expr &expr : decl.initializer)
        values.push_back(constant(expr, element));
      storage = array;
      init = ConstantArray::get(array, values);
    }
    auto *address =
        new GlobalVariable(*module, storage, !decl.field,
                           GlobalValue::InternalLinkage, init, decl.name.text);
    globals.emplace(decl.name.text, Binding{address, storage, decl.field});
  }

  Binding place(const Expr &expr) {
    Binding binding = lookup(expr.token);
    auto *type = binding.storage;
    const auto *array = dyn_cast_or_null<ArrayType>(type);
    unsigned rank = array ? (array->getElementType()->isArrayTy() ? 2 : 1) : 0;
    if (expr.operands.size() != rank)
      error(expr.token, "expected " + std::to_string(rank) + " indices for '" +
                            std::string(expr.token.text) + "'");
    if (!rank)
      return binding;

    std::vector<Value *> indices{builder.getInt64(0)};
    for (const Expr &index : expr.operands) {
      Value *value = require(emit(index), builder.getInt32Ty(), index.token);
      indices.push_back(builder.CreateZExt(value, builder.getInt64Ty()));
    }
    auto *address = builder.CreateGEP(type, binding.value, indices);
    auto *element = array->getElementType();
    if (rank == 2)
      element = cast<ArrayType>(element)->getElementType();
    return {address, element, binding.writable};
  }

  llvm::Function *declare(StringRef name, llvm::Type *result,
                          ArrayRef<llvm::Type *> params, bool external) {
    return llvm::Function::Create(FunctionType::get(result, params, false),
                                  external ? GlobalValue::ExternalLinkage
                                           : GlobalValue::InternalLinkage,
                                  name, *module);
  }

  void declareSim() {
    auto *boolean = builder.getInt1Ty();
    auto *u32 = builder.getInt32Ty();
    auto *nothing = builder.getVoidTy();
    declare("should_quit", boolean, {}, true)->addRetAttr(Attribute::ZExt);
    declare("is_key_pressed", boolean, {u32}, true)
        ->addRetAttr(Attribute::ZExt);
    declare("put_pixel", nothing, {u32, u32, u32}, true);
    declare("flush", nothing, {}, true);
  }

  Value *emitIntrinsic(const Expr &expr, ArrayRef<Value *> args) {
    if (expr.token.text == "clamp01") {
      Value *value = args[0];
      auto *zero = ConstantFP::get(builder.getFloatTy(), 0.0);
      auto *one = ConstantFP::get(builder.getFloatTy(), 1.0);
      Value *upper =
          builder.CreateSelect(builder.CreateFCmpOGT(value, one), one, value);
      return builder.CreateSelect(builder.CreateFCmpOLT(value, zero), zero,
                                  upper);
    }
    Value *index = args[0];
    Value *limit = args[1];
    if (expr.token.text == "next") {
      Value *next = builder.CreateAdd(index, builder.getInt32(1));
      return builder.CreateSelect(builder.CreateICmpEQ(next, limit),
                                  builder.getInt32(0), next);
    }
    Value *last = builder.CreateSub(limit, builder.getInt32(1));
    Value *prev = builder.CreateSub(index, builder.getInt32(1));
    return builder.CreateSelect(
        builder.CreateICmpEQ(index, builder.getInt32(0)), last, prev);
  }

  Value *call(const Expr &expr) {
    auto name = expr.token.text;
    if (local(name))
      error(expr.token,
            "local variable '" + std::string(name) + "' is not callable");
    llvm::Function *callee = module->getFunction(name);
    std::vector<llvm::Type *> params;
    if (callee) {
      auto types = callee->getFunctionType()->params();
      params.assign(types.begin(), types.end());
    } else if (name == "clamp01") {
      params = {builder.getFloatTy()};
    } else if (name == "prev" || name == "next") {
      params = {builder.getInt32Ty(), builder.getInt32Ty()};
    } else {
      error(expr.token, "unknown function '" + std::string(name) + "'");
    }
    if (expr.operands.size() != params.size())
      error(expr.token,
            "expected " + std::to_string(params.size()) + " arguments");
    std::vector<Value *> args;
    for (size_t i = 0; i < params.size(); ++i) {
      const auto &arg = expr.operands[i];
      args.push_back(require(emit(arg), params[i], arg.token));
    }
    if (!callee)
      return emitIntrinsic(expr, args);
    auto *result = builder.CreateCall(callee, args);
    if (callee->hasRetAttribute(Attribute::ZExt))
      result->addRetAttr(Attribute::ZExt);
    return result;
  }

  Value *logical(const Expr &expr) {
    bool isAnd = expr.token.kind == Kind::And;
    const auto &rhs = expr.operands[1];
    auto *left =
        require(emit(expr.operands[0]), builder.getInt1Ty(), expr.token);
    auto *leftBlock = builder.GetInsertBlock();
    auto *rightBlock = block("logic.rhs");
    auto *end = block("logic.end");
    builder.CreateCondBr(left, isAnd ? rightBlock : end,
                         isAnd ? end : rightBlock);

    builder.SetInsertPoint(rightBlock);
    auto *right = require(emit(rhs), builder.getInt1Ty(), expr.token);
    rightBlock = builder.GetInsertBlock();
    builder.CreateBr(end);

    builder.SetInsertPoint(end);
    auto *phi = builder.CreatePHI(builder.getInt1Ty(), 2);
    phi->addIncoming(builder.getInt1(!isAnd), leftBlock);
    phi->addIncoming(right, rightBlock);
    return phi;
  }

  Value *binary(const Expr &expr) {
    Token op = expr.token;
    if (op.kind == Kind::And || op.kind == Kind::Or)
      return logical(expr);
    Value *left = emit(expr.operands[0]);
    Value *right = require(emit(expr.operands[1]), left->getType(), op);
    auto *type = left->getType();
    bool fp = type->isFloatTy();
    if (type->isVoidTy() || (type->isIntegerTy(1) && op.kind != Kind::Equal &&
                             op.kind != Kind::NotEqual))
      error(op, std::string("operator cannot be applied to ") + typeName(type));

    switch (op.kind) {
    case Kind::Plus:
      return fp ? builder.CreateFAdd(left, right)
                : builder.CreateAdd(left, right);
    case Kind::Minus:
      return fp ? builder.CreateFSub(left, right)
                : builder.CreateSub(left, right);
    case Kind::Star:
      return fp ? builder.CreateFMul(left, right)
                : builder.CreateMul(left, right);
    case Kind::Less:
      return fp ? builder.CreateFCmpOLT(left, right)
                : builder.CreateICmpULT(left, right);
    case Kind::LessEqual:
      return fp ? builder.CreateFCmpOLE(left, right)
                : builder.CreateICmpULE(left, right);
    case Kind::Greater:
      return fp ? builder.CreateFCmpOGT(left, right)
                : builder.CreateICmpUGT(left, right);
    case Kind::GreaterEqual:
      return fp ? builder.CreateFCmpOGE(left, right)
                : builder.CreateICmpUGE(left, right);
    case Kind::Equal:
      return fp ? builder.CreateFCmpOEQ(left, right)
                : builder.CreateICmpEQ(left, right);
    case Kind::NotEqual:
      return fp ? builder.CreateFCmpUNE(left, right)
                : builder.CreateICmpNE(left, right);
    case Kind::ShiftLeft:
    case Kind::BitOr:
      require(left, builder.getInt32Ty(), op);
      return op.kind == Kind::ShiftLeft ? builder.CreateShl(left, right)
                                        : builder.CreateOr(left, right);
    default:
      llvm_unreachable("not a binary operator");
    }
  }

  Value *emit(const Expr &expr) {
    switch (expr.form) {
    case Expr::Literal:
      return literal(expr);
    case Expr::Place: {
      Binding binding = place(expr);
      return binding.storage
                 ? builder.CreateLoad(binding.storage, binding.value)
                 : binding.value;
    }
    case Expr::Call:
      return call(expr);
    case Expr::Cast: {
      Value *value = require(emit(expr.operands.front()), builder.getFloatTy(),
                             expr.token);
      return builder.CreateFPToUI(value, builder.getInt32Ty());
    }
    case Expr::Unary: {
      Value *value = emit(expr.operands.front());
      return expr.token.kind == Kind::Not
                 ? builder.CreateNot(
                       require(value, builder.getInt1Ty(), expr.token))
                 : negate(value, expr.token);
    }
    case Expr::Binary:
      return binary(expr);
    }
    llvm_unreachable("unknown expression");
  }

  void statements(const Block &body) {
    for (const Stmt &stmt : body) {
      if (terminated())
        error(stmt.token, "unreachable statement");
      std::visit([&](const auto &node) { statement(node, stmt.token); },
                 stmt.node);
    }
  }

  void scoped(const Block &body) {
    scopes.emplace_back();
    statements(body);
    scopes.pop_back();
  }

  void statement(const Let &stmt, Token) {
    variable(stmt.name,
             require(emit(stmt.value), irType(stmt.type), stmt.value.token));
  }

  void statement(const Assign &stmt, Token) {
    Binding dest = place(stmt.place);
    if (!dest.writable)
      error(stmt.place.token, "assignment to a read-only value");
    Value *value = require(emit(stmt.value), dest.storage, stmt.value.token);
    builder.CreateStore(value, dest.value);
  }

  void statement(const Expr &expr, Token) { emit(expr); }

  void statement(const If &stmt, Token) {
    Value *cond =
        require(emit(stmt.cond), builder.getInt1Ty(), stmt.cond.token);
    auto *yes = block("if.then");
    auto *end = block("if.end");
    auto *no = stmt.no.empty() ? end : block("if.else");
    builder.CreateCondBr(cond, yes, no);
    builder.SetInsertPoint(yes);
    scoped(stmt.yes);
    bool yesReturns = terminated();
    if (!yesReturns)
      builder.CreateBr(end);

    bool noReturns = false;
    if (no != end) {
      builder.SetInsertPoint(no);
      scoped(stmt.no);
      noReturns = terminated();
      if (!noReturns)
        builder.CreateBr(end);
    }

    builder.SetInsertPoint(end);
    if (yesReturns && noReturns)
      builder.CreateUnreachable();
  }

  void statement(const While &stmt, Token) {
    auto *test = block("while.test");
    auto *body = block("while.body");
    auto *end = block("while.end");
    builder.CreateBr(test);
    builder.SetInsertPoint(test);
    Value *cond =
        require(emit(stmt.cond), builder.getInt1Ty(), stmt.cond.token);
    builder.CreateCondBr(cond, body, end);
    builder.SetInsertPoint(body);
    scoped(stmt.body);
    if (!terminated())
      builder.CreateBr(test);
    builder.SetInsertPoint(end);
  }

  template <class EmitBody>
  void loop(Token name, Value *lower, Value *upper, EmitBody body) {
    auto *before = builder.GetInsertBlock();
    auto *test = block("for.test");
    auto *work = block("for.body");
    auto *end = block("for.end");
    builder.CreateBr(test);
    builder.SetInsertPoint(test);
    auto *index = builder.CreatePHI(builder.getInt32Ty(), 2, name.text);
    index->addIncoming(lower, before);
    builder.CreateCondBr(builder.CreateICmpULT(index, upper), work, end);
    builder.SetInsertPoint(work);
    scopes.emplace_back();
    bind(name, {index});
    body();
    scopes.pop_back();
    if (!terminated()) {
      auto *incremented = builder.CreateAdd(index, builder.getInt32(1));
      index->addIncoming(incremented, builder.GetInsertBlock());
      builder.CreateBr(test);
    }
    builder.SetInsertPoint(end);
  }

  void statement(const Range &stmt, Token) {
    auto *u32 = builder.getInt32Ty();
    auto *lower = require(emit(stmt.lower), u32, stmt.lower.token);
    auto *upper = require(emit(stmt.upper), u32, stmt.upper.token);
    loop(stmt.index, lower, upper, [&] { statements(stmt.body); });
  }

  void statement(const Cells &stmt, Token) {
    if (stmt.row.text == stmt.col.text)
      error(stmt.col, "duplicate coordinate name");
    Binding field = lookup(stmt.field);
    auto *rows = dyn_cast_or_null<ArrayType>(field.storage);
    auto *cols = rows ? dyn_cast<ArrayType>(rows->getElementType()) : nullptr;
    if (!cols)
      error(stmt.field, "cells expects a two-dimensional field");
    auto *zero = builder.getInt32(0);
    loop(stmt.row, zero, builder.getInt32(rows->getNumElements()), [&] {
      loop(stmt.col, zero, builder.getInt32(cols->getNumElements()), [&] {
        // Both coordinates belong to the same source scope.
        bind(stmt.row, *local(stmt.row.text));
        statements(stmt.body);
      });
    });
  }

  void statement(const Return &stmt, Token at) {
    auto *expected = currentFunction->getReturnType();
    if (!stmt.value) {
      if (!expected->isVoidTy())
        error(at, std::string("expected return value of type ") +
                      typeName(expected));
      builder.CreateRetVoid();
    } else {
      if (expected->isVoidTy())
        error(at, "void function cannot return a value");
      builder.CreateRet(
          require(emit(*stmt.value), expected, stmt.value->token));
    }
  }

  void declare(const rd::Function &fn) {
    checkGlobalName(fn.name);
    bool entry = fn.name.text == "app";
    if (entry && (!fn.params.empty() || fn.result != Type::Void))
      error(fn.name, "entry point must have signature fn app()");
    std::vector<llvm::Type *> params;
    for (const Parameter &param : fn.params)
      params.push_back(irType(param.type));
    declare(fn.name.text, irType(fn.result), params, entry);
  }

  void function(const rd::Function &fn) {
    currentFunction = module->getFunction(fn.name.text);
    builder.SetInsertPoint(block("entry"));
    scopes.emplace_back();
    for (size_t i = 0; i < fn.params.size(); ++i) {
      auto *arg = currentFunction->getArg(i);
      arg->setName(fn.params[i].name.text);
      variable(fn.params[i].name, arg);
    }
    statements(fn.body);
    if (!terminated()) {
      if (fn.result != Type::Void)
        error(fn.name, "function can reach its end without returning a value");
      builder.CreateRetVoid();
    }
    scopes.pop_back();
  }

public:
  explicit Codegen(LLVMContext &context)
      : ctx(context), module(std::make_unique<Module>("rd", context)),
        builder(ctx) {}

  std::unique_ptr<Module> compile(const Program &program) {
    declareSim();
    for (const Global &decl : program.globals)
      global(decl);
    for (const auto &fn : program.functions)
      declare(fn);
    for (const auto &fn : program.functions)
      function(fn);
    if (!module->getFunction("app"))
      throw std::runtime_error("expected an entry point fn app()");
    return std::move(module);
  }
};

} // namespace

std::unique_ptr<Module> compile(const Program &program, LLVMContext &context) {
  return Codegen(context).compile(program);
}

} // namespace rd
