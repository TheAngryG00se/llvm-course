#include "language.h"

#include <initializer_list>
#include <stdexcept>
#include <unordered_map>
#include <utility>

namespace rd {

void error(Token at, const std::string &message) {
  throw std::runtime_error(std::to_string(at.line) + ":" +
                           std::to_string(at.column) + ": " + message);
}

namespace {

bool digit(char c) { return c >= '0' && c <= '9'; }
bool letter(char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

class Lexer {
  std::string_view remaining;
  unsigned line = 1;
  unsigned column = 1;

  char peek() const { return remaining.empty() ? '\0' : remaining.front(); }

  char take() {
    char c = remaining.front();
    remaining.remove_prefix(1);
    if (c == '\n') {
      ++line;
      column = 1;
    } else {
      ++column;
    }
    return c;
  }

  bool take(char c) {
    if (peek() != c)
      return false;
    take();
    return true;
  }

public:
  explicit Lexer(std::string_view source) : remaining(source) {}

  Token next() {
    while (!remaining.empty()) {
      if (remaining.substr(0, 2) == "//") {
        while (!remaining.empty() && peek() != '\n')
          take();
      } else if (peek() == ' ' || peek() == '\t' || peek() == '\r' ||
                 peek() == '\n') {
        take();
      } else {
        break;
      }
    }

    Token start{Kind::End, remaining, line, column};
    auto token = [&](Kind kind) {
      return Token{kind,
                   start.text.substr(0, start.text.size() - remaining.size()),
                   start.line, start.column};
    };
    if (remaining.empty())
      return token(Kind::End);

    char c = take();
    if (letter(c)) {
      while (letter(peek()) || digit(peek()))
        take();
      static const std::unordered_map<std::string_view, Kind> keywords{
          {"const", Kind::Const},   {"field", Kind::Field},
          {"fn", Kind::Fn},         {"let", Kind::Let},
          {"if", Kind::If},         {"else", Kind::Else},
          {"while", Kind::While},   {"for", Kind::For},
          {"in", Kind::In},         {"cells", Kind::Cells},
          {"return", Kind::Return}, {"u32", Kind::U32},
          {"f32", Kind::F32},       {"bool", Kind::Bool},
          {"true", Kind::True},     {"false", Kind::False},
      };
      Token word = token(Kind::Identifier);
      auto keyword = keywords.find(word.text);
      if (keyword != keywords.end())
        word.kind = keyword->second;
      return word;
    }
    if (digit(c)) {
      if (c == '0' && (take('x') || take('X'))) {
        auto hex = [](char ch) {
          return digit(ch) || (ch >= 'a' && ch <= 'f') ||
                 (ch >= 'A' && ch <= 'F');
        };
        if (!hex(peek()))
          error(start, "expected hexadecimal digits");
        while (hex(peek()))
          take();
        return token(Kind::UInt);
      }
      while (digit(peek()))
        take();
      if (remaining.size() > 1 && peek() == '.' && digit(remaining[1])) {
        take();
        while (digit(peek()))
          take();
        return token(Kind::Float);
      }
      return token(Kind::UInt);
    }

    switch (c) {
    case '(':
      return token(Kind::LParen);
    case ')':
      return token(Kind::RParen);
    case '[':
      return token(Kind::LBracket);
    case ']':
      return token(Kind::RBracket);
    case '{':
      return token(Kind::LBrace);
    case '}':
      return token(Kind::RBrace);
    case ',':
      return token(Kind::Comma);
    case ':':
      return token(Kind::Colon);
    case ';':
      return token(Kind::Semicolon);
    case '+':
      return token(Kind::Plus);
    case '-':
      return token(take('>') ? Kind::Arrow : Kind::Minus);
    case '*':
      return token(Kind::Star);
    case '<':
      if (take('<'))
        return token(Kind::ShiftLeft);
      return token(take('=') ? Kind::LessEqual : Kind::Less);
    case '>':
      return token(take('=') ? Kind::GreaterEqual : Kind::Greater);
    case '=':
      return token(take('=') ? Kind::Equal : Kind::Assign);
    case '!':
      return token(take('=') ? Kind::NotEqual : Kind::Not);
    case '|':
      return token(take('|') ? Kind::Or : Kind::BitOr);
    case '&':
      if (take('&'))
        return token(Kind::And);
      break;
    case '.':
      if (take('.'))
        return token(Kind::Range);
      break;
    }
    error(start, "unexpected character");
  }
};

int precedence(Kind kind) {
  switch (kind) {
  case Kind::Or:
    return 1;
  case Kind::And:
    return 2;
  case Kind::BitOr:
    return 3;
  case Kind::Equal:
  case Kind::NotEqual:
    return 4;
  case Kind::Less:
  case Kind::LessEqual:
  case Kind::Greater:
  case Kind::GreaterEqual:
    return 5;
  case Kind::ShiftLeft:
    return 6;
  case Kind::Plus:
  case Kind::Minus:
    return 7;
  case Kind::Star:
    return 8;
  default:
    return 0;
  }
}

class Parser {
  Lexer lexer;
  Token current;

  Token take() {
    Token previous = current;
    current = lexer.next();
    return previous;
  }

  bool accept(Kind kind) {
    if (current.kind != kind)
      return false;
    take();
    return true;
  }

  Token expect(Kind kind, const char *description) {
    if (current.kind != kind)
      error(current, std::string("expected ") + description);
    return take();
  }

  template <class ParseItem> auto list(ParseItem parseItem) {
    std::vector<decltype(parseItem())> items;
    do {
      items.push_back(parseItem());
    } while (accept(Kind::Comma));
    return items;
  }

  Token name() { return expect(Kind::Identifier, "an identifier"); }

  Type type() {
    switch (current.kind) {
    case Kind::U32:
      take();
      return Type::U32;
    case Kind::F32:
      take();
      return Type::F32;
    case Kind::Bool:
      take();
      return Type::Bool;
    default:
      error(current, "expected a type (u32, f32 or bool)");
    }
  }

  Expr literal() {
    switch (current.kind) {
    case Kind::UInt:
    case Kind::Float:
    case Kind::True:
    case Kind::False:
      return {Expr::Literal, take(), {}};
    default:
      error(current, "expected a literal");
    }
  }

  Expr initializer() {
    if (current.kind == Kind::Minus) {
      Expr result{Expr::Unary, take(), {}};
      result.operands.push_back(literal());
      return result;
    }
    return literal();
  }

  Token dimension() {
    if (current.kind == Kind::UInt)
      return take();
    return expect(Kind::Identifier, "a dimension");
  }

  Global global(bool field) {
    Token id = name();
    expect(Kind::Colon, "':'");
    Global decl{id, type(), field, {}, {}};
    if (field || current.kind == Kind::LBracket) {
      expect(Kind::LBracket, "'['");
      decl.dimensions.push_back(dimension());
      if (field) {
        expect(Kind::Comma, "','");
        decl.dimensions.push_back(dimension());
      }
      expect(Kind::RBracket, "']'");
    }
    if (!field) {
      expect(Kind::Assign, "'='");
      if (decl.dimensions.empty()) {
        decl.initializer.push_back(initializer());
      } else {
        expect(Kind::LBracket, "'['");
        decl.initializer = list([&] { return initializer(); });
        expect(Kind::RBracket, "']'");
      }
    }
    expect(Kind::Semicolon, "';'");
    return decl;
  }

  Expr named(Token id) {
    if (accept(Kind::LParen)) {
      std::vector<Expr> args;
      if (current.kind != Kind::RParen)
        args = list([&] { return expr(); });
      expect(Kind::RParen, "')'");
      return {Expr::Call, id, std::move(args)};
    }
    std::vector<Expr> indices;
    if (accept(Kind::LBracket)) {
      indices.push_back(expr());
      if (accept(Kind::Comma))
        indices.push_back(expr());
      expect(Kind::RBracket, "']'");
    }
    return {Expr::Place, id, std::move(indices)};
  }

  Expr prefix() {
    if (current.kind == Kind::Not || current.kind == Kind::Minus) {
      Expr result{Expr::Unary, take(), {}};
      result.operands.push_back(prefix());
      return result;
    }
    if (current.kind == Kind::Identifier)
      return named(take());
    if (current.kind == Kind::U32) {
      Expr cast{Expr::Cast, take(), {}};
      expect(Kind::LParen, "'('");
      cast.operands.push_back(expr());
      expect(Kind::RParen, "')'");
      return cast;
    }
    if (accept(Kind::LParen)) {
      Expr value = expr();
      expect(Kind::RParen, "')'");
      return value;
    }
    return literal();
  }

  Expr expr(int minPrecedence = 1) {
    Expr left = prefix();
    while (int level = precedence(current.kind)) {
      if (level < minPrecedence)
        break;
      Expr binary{Expr::Binary, take(), {}};
      binary.operands.reserve(2);
      binary.operands.push_back(std::move(left));
      binary.operands.push_back(expr(level + 1));
      left = std::move(binary);
    }
    return left;
  }

  Block block() {
    expect(Kind::LBrace, "'{'");
    Block body;
    while (!accept(Kind::RBrace)) {
      if (current.kind == Kind::End)
        error(current, "expected '}'");
      body.push_back(stmt());
    }
    return body;
  }

  If branch() {
    If result{expr(), block(), {}};
    if (accept(Kind::Else)) {
      Token next = current;
      if (accept(Kind::If))
        result.no.push_back({next, branch()});
      else
        result.no = block();
    }
    return result;
  }

  Stmt stmt() {
    Token start = current;
    switch (current.kind) {
    case Kind::Let: {
      take();
      Token id = name();
      expect(Kind::Colon, "':'");
      Type declared = type();
      expect(Kind::Assign, "'='");
      Expr value = expr();
      expect(Kind::Semicolon, "';'");
      return {start, Let{id, declared, std::move(value)}};
    }
    case Kind::If:
      take();
      return {start, branch()};
    case Kind::While:
      take();
      return {start, While{expr(), block()}};
    case Kind::For: {
      take();
      if (accept(Kind::LParen)) {
        Token row = name();
        expect(Kind::Comma, "','");
        Token col = name();
        expect(Kind::RParen, "')'");
        expect(Kind::In, "'in'");
        expect(Kind::Cells, "'cells'");
        expect(Kind::LParen, "'('");
        Token field = name();
        expect(Kind::RParen, "')'");
        return {start, Cells{row, col, field, block()}};
      }
      Token index = name();
      expect(Kind::In, "'in'");
      Expr lower = expr();
      expect(Kind::Range, "'..'");
      return {start, Range{index, std::move(lower), expr(), block()}};
    }
    case Kind::Return: {
      take();
      std::optional<Expr> value;
      if (current.kind != Kind::Semicolon)
        value = expr();
      expect(Kind::Semicolon, "';'");
      return {start, Return{std::move(value)}};
    }
    case Kind::Identifier: {
      Expr target = named(take());
      if (target.form == Expr::Call) {
        expect(Kind::Semicolon, "';'");
        return {start, std::move(target)};
      }
      expect(Kind::Assign, "'='");
      Expr value = expr();
      expect(Kind::Semicolon, "';'");
      return {start, Assign{std::move(target), std::move(value)}};
    }
    default:
      error(current, "expected a statement");
    }
  }

  Function function() {
    Token id = name();
    expect(Kind::LParen, "'('");
    std::vector<Parameter> params;
    if (current.kind != Kind::RParen) {
      params = list([&] {
        Token param = name();
        expect(Kind::Colon, "':'");
        return Parameter{param, type()};
      });
    }
    expect(Kind::RParen, "')'");
    Type result = accept(Kind::Arrow) ? type() : Type::Void;
    return {id, std::move(params), result, block()};
  }

public:
  explicit Parser(std::string_view source)
      : lexer(source), current(lexer.next()) {}

  Program program() {
    Program result;
    while (current.kind != Kind::End) {
      if (accept(Kind::Const))
        result.globals.push_back(global(false));
      else if (accept(Kind::Field))
        result.globals.push_back(global(true));
      else if (accept(Kind::Fn))
        result.functions.push_back(function());
      else
        error(current, "expected 'const', 'field' or 'fn'");
    }
    return result;
  }
};

} // namespace

Program parse(std::string_view source) { return Parser(source).program(); }

} // namespace rd
