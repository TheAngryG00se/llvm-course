#ifndef RD_LANGUAGE_H
#define RD_LANGUAGE_H

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace llvm {
class LLVMContext;
class Module;
} // namespace llvm

namespace rd {

enum class Kind {
  End,
  Identifier,
  UInt,
  Float,
  True,
  False,
  Const,
  Field,
  Fn,
  Let,
  If,
  Else,
  While,
  For,
  In,
  Cells,
  Return,
  U32,
  F32,
  Bool,
  LParen,
  RParen,
  LBracket,
  RBracket,
  LBrace,
  RBrace,
  Comma,
  Colon,
  Semicolon,
  Arrow,
  Range,
  Assign,
  Plus,
  Minus,
  Star,
  ShiftLeft,
  Less,
  LessEqual,
  Greater,
  GreaterEqual,
  Equal,
  NotEqual,
  BitOr,
  And,
  Or,
  Not,
};

struct Token {
  Kind kind;
  std::string_view text;
  unsigned line;
  unsigned column;
};

enum class Type { Void, U32, F32, Bool };

struct Expr {
  enum Form { Literal, Place, Call, Cast, Unary, Binary };
  Form form;
  Token token;
  std::vector<Expr> operands;
};

struct Stmt;
using Block = std::vector<Stmt>;

struct Let {
  Token name;
  Type type;
  Expr value;
};
struct Assign {
  Expr place, value;
};
struct If {
  Expr cond;
  Block yes, no;
};
struct While {
  Expr cond;
  Block body;
};
struct Range {
  Token index;
  Expr lower, upper;
  Block body;
};
struct Cells {
  Token row, col, field;
  Block body;
};
struct Return {
  std::optional<Expr> value;
};

struct Stmt {
  Token token;
  std::variant<Let, Assign, Expr, If, While, Range, Cells, Return> node;
};

struct Global {
  Token name;
  Type type;
  bool field;
  std::vector<Token> dimensions;
  std::vector<Expr> initializer;
};

struct Parameter {
  Token name;
  Type type;
};

struct Function {
  Token name;
  std::vector<Parameter> params;
  Type result;
  Block body;
};

struct Program {
  std::vector<Global> globals;
  std::vector<Function> functions;
};

[[noreturn]] void error(Token at, const std::string &message);
Program parse(std::string_view source);
std::unique_ptr<llvm::Module> compile(const Program &program,
                                      llvm::LLVMContext &context);

} // namespace rd

#endif
