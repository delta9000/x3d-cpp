#include "GlslPreprocessor.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <set>
#include <unordered_map>
#include <utility>

namespace x3d::runtime::extract::glsl {

namespace {

bool isDigit(char c) { return c >= '0' && c <= '9'; }
bool isIdentifierStart(char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}
bool isIdentifierPart(char c) { return isIdentifierStart(c) || isDigit(c); }
bool isSpace(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\v' || c == '\f'; }

// Longest first, so that a prefix never wins.
constexpr std::array<std::string_view, 24> kOperators{
    "<<=", ">>=", "##", "==", "!=", "<=", ">=", "&&", "||", "^^", "++", "--",
    "+=",  "-=",  "*=", "/=", "%=", "&=", "|=", "^=", "<<", ">>", "->", "::"};

void addToken(Tokens &out, Token token) {
  if (out.size() >= kMaxTokens) throw GlslError("the shader is too long");
  out.push_back(std::move(token));
}

// Join continued lines and turn each comment into a space.
std::string withoutComments(std::string_view text) {
  std::string out;
  out.reserve(text.size());
  for (std::size_t i = 0; i < text.size();) {
    const char c = text[i];
    const char next = i + 1 < text.size() ? text[i + 1] : '\0';
    if (c == '\\' && next == '\n') {
      i += 2;
    } else if (c == '\\' && next == '\r' && i + 2 < text.size() && text[i + 2] == '\n') {
      i += 3;
    } else if (c == '/' && next == '/') {
      while (i < text.size() && text[i] != '\n') ++i;
    } else if (c == '/' && next == '*') {
      const auto end = text.find("*/", i + 2);
      if (end == std::string_view::npos) throw GlslError("unterminated comment");
      out += ' ';
      i = end + 2;
    } else {
      // Annex I sources can carry a byte order mark or a lone return.
      out += c == '\r' && next != '\n' ? '\n' : c;
      ++i;
    }
  }
  return out;
}

void tokenizeLine(std::string_view text, Tokens &out) {
  for (std::size_t i = 0; i < text.size();) {
    const char c = text[i];
    if (isSpace(c) || c == '\n') {
      ++i;
      continue;
    }
    std::size_t end = i + 1;
    if (isIdentifierStart(c)) {
      while (end < text.size() && isIdentifierPart(text[end])) ++end;
      addToken(out, {Token::Kind::Identifier, std::string(text.substr(i, end - i))});
    } else if (isDigit(c) || (c == '.' && end < text.size() && isDigit(text[end]))) {
      const bool hex = c == '0' && end < text.size() && (text[end] == 'x' || text[end] == 'X');
      while (end < text.size() &&
             (isIdentifierPart(text[end]) || text[end] == '.' ||
              (!hex && (text[end] == '+' || text[end] == '-') &&
               (text[end - 1] == 'e' || text[end - 1] == 'E'))))
        ++end;
      addToken(out, {Token::Kind::Number, std::string(text.substr(i, end - i))});
    } else {
      for (const auto op : kOperators)
        if (text.substr(i, op.size()) == op) {
          end = i + op.size();
          break;
        }
      const auto value = static_cast<unsigned char>(c);
      if (value < 0x20 || value > 0x7e) {
        if (value == 0xef && text.substr(i, 3) == "\xef\xbb\xbf") {
          i += 3;
          continue;
        }
        throw GlslError("the shader holds a character outside GLSL");
      }
      addToken(out, {Token::Kind::Punctuator, std::string(text.substr(i, end - i))});
    }
    i = end;
  }
}

std::optional<std::int64_t> integerLiteral(std::string_view text) {
  while (!text.empty() && (text.back() == 'u' || text.back() == 'U')) text.remove_suffix(1);
  int base = 10;
  if (text.size() > 2 && text[0] == '0' && (text[1] == 'x' || text[1] == 'X')) {
    base = 16;
    text.remove_prefix(2);
  } else if (text.size() > 1 && text[0] == '0') {
    base = 8;
  }
  std::uint64_t value = 0;
  const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value, base);
  if (error != std::errc{} || end != text.data() + text.size() || value > 0xffffffffu)
    return std::nullopt;
  return static_cast<std::int64_t>(value);
}

struct Evaluator {
  std::span<const Token> tokens;
  const std::function<std::optional<std::int64_t>(const std::string &)> &constant;
  std::size_t at = 0;
  int depth = 0;
  bool failed = false;

  // Operands keep 32 bits, so no operation overflows 64.
  std::int64_t narrow(std::int64_t v) { return static_cast<std::int32_t>(static_cast<std::uint32_t>(v)); }
  std::int64_t fail() {
    failed = true;
    return 0;
  }
  bool accept(std::string_view s) {
    if (at >= tokens.size() || !tokens[at].is(s)) return false;
    ++at;
    return true;
  }

  std::int64_t unary() {
    if (failed || depth >= kMaxNesting || at >= tokens.size()) return fail();
    ++depth;
    std::int64_t value = 0;
    if (accept("-")) value = narrow(-unary());
    else if (accept("+")) value = unary();
    else if (accept("!")) value = !unary();
    else if (accept("~")) value = ~unary();
    else if (accept("(")) {
      value = binary(0);
      if (!accept(")")) fail();
    } else if (tokens[at].kind == Token::Kind::Number) {
      const auto literal = integerLiteral(tokens[at++].text);
      value = literal ? narrow(*literal) : fail();
    } else if (tokens[at].identifier()) {
      // int(3), and the names the caller knows.
      const std::string &name = tokens[at++].text;
      if ((name == "int" || name == "uint") && accept("(")) {
        value = binary(0);
        if (!accept(")")) fail();
      } else {
        const auto known = constant(name);
        value = known ? narrow(*known) : fail();
      }
    } else {
      fail();
    }
    --depth;
    return value;
  }

  static int precedence(std::string_view op) {
    static constexpr std::array<std::pair<std::string_view, int>, 19> kLevels{{
        {"||", 1}, {"^^", 2}, {"&&", 3}, {"|", 4},  {"^", 5},  {"&", 6},  {"==", 7},
        {"!=", 7}, {"<", 8},  {">", 8},  {"<=", 8}, {">=", 8}, {"<<", 9}, {">>", 9},
        {"+", 10}, {"-", 10}, {"*", 11}, {"/", 11}, {"%", 11}}};
    for (const auto &[text, level] : kLevels)
      if (text == op) return level;
    return 0;
  }

  std::int64_t apply(std::string_view op, std::int64_t a, std::int64_t b) {
    if (op == "||") return a || b;
    if (op == "^^") return !a != !b;
    if (op == "&&") return a && b;
    if (op == "|") return a | b;
    if (op == "^") return a ^ b;
    if (op == "&") return a & b;
    if (op == "==") return a == b;
    if (op == "!=") return a != b;
    if (op == "<") return a < b;
    if (op == ">") return a > b;
    if (op == "<=") return a <= b;
    if (op == ">=") return a >= b;
    if (op == "<<") return narrow(a << (b & 31));
    if (op == ">>") return a >> (b & 31);
    if (op == "+") return narrow(a + b);
    if (op == "-") return narrow(a - b);
    if (op == "*") return narrow(a * b);
    if (b == 0) return fail();
    return narrow(op == "/" ? a / b : a % b);
  }

  std::int64_t binary(int minimum) {
    std::int64_t value = unary();
    while (!failed && at < tokens.size()) {
      const std::string &op = tokens[at].text;
      const int level = precedence(op);
      if (level == 0 || level <= minimum) break;
      ++at;
      const std::int64_t right = binary(level);
      if (!failed) value = apply(op, value, right);
    }
    return value;
  }
};

struct Macro {
  Tokens body;
  std::vector<std::string> parameters;
  bool function = false;
};

class Preprocessor {
public:
  void run(std::string_view text) {
    const std::string clean = withoutComments(text);
    const std::string_view all = clean;
    for (std::size_t i = 0; i <= all.size();) {
      const auto end = std::min(all.find('\n', i), all.size());
      std::string_view line = all.substr(i, end - i);
      i = end + 1;
      std::string_view trimmed = line;
      while (!trimmed.empty() && (isSpace(trimmed.front()) || trimmed.starts_with("\xef\xbb\xbf")))
        trimmed.remove_prefix(isSpace(trimmed.front()) ? 1 : 3);
      if (trimmed.starts_with('#')) {
        flush();
        directive(trimmed.substr(1));
      } else if (active()) {
        tokenizeLine(line, pending_);
      }
    }
    flush();
    if (!conditions_.empty()) throw GlslError("#if without #endif");
  }

  Preprocessed take() { return {std::move(out_), version_}; }

private:
  struct Condition {
    bool parent; // the enclosing text is read
    bool taken;  // an earlier branch was
    bool active;
    bool last;   // past #else
  };
  bool active() const { return conditions_.empty() || conditions_.back().active; }

  void flush() {
    if (pending_.empty()) return;
    expand(std::exchange(pending_, {}), out_, 0);
  }

  // An expansion stack: each entry is a token to read, or the end of the
  // macro whose body was pushed, which makes its name expandable again.
  struct Item {
    Token token;
    bool end = false;
  };

  void push(std::vector<Item> &stack, std::span<const Token> tokens) {
    if (stack.size() + tokens.size() > kMaxTokens) throw GlslError("the shader is too long");
    for (auto it = tokens.rbegin(); it != tokens.rend(); ++it) stack.push_back({*it});
  }

  void expand(const Tokens &in, Tokens &out, int depth) {
    if (depth > kMaxNesting) throw GlslError("macro arguments nest too deeply");
    std::vector<Item> stack;
    push(stack, in);
    const auto retire = [&] {
      while (!stack.empty() && stack.back().end) {
        hidden_.erase(hidden_.find(stack.back().token.text));
        stack.pop_back();
      }
    };
    while (!stack.empty()) {
      if (stack.back().end) {
        retire();
        continue;
      }
      Token token = std::move(stack.back().token);
      stack.pop_back();
      const auto found = token.identifier() ? macros_.find(token.text) : macros_.end();
      if (++work_ > 16 * kMaxTokens) throw GlslError("the shader's macros expand too far");
      if (found == macros_.end() || hidden_.contains(token.text)) {
        addToken(out, std::move(token));
        continue;
      }
      const Macro macro = found->second;
      Tokens body;
      if (macro.function) {
        // The name alone stays when no arguments follow, also past the end of
        // the macro that produced it.
        std::size_t next = stack.size();
        while (next > 0 && stack[next - 1].end) --next;
        if (next == 0 || !stack[next - 1].token.is("(")) {
          addToken(out, std::move(token));
          continue;
        }
        retire();
        body = substitute(macro, arguments(stack, token.text), depth);
      } else {
        body = macro.body;
      }
      hidden_.insert(token.text);
      stack.push_back({std::move(token), true});
      push(stack, body);
    }
  }

  std::vector<Tokens> arguments(std::vector<Item> &stack, const std::string &name) {
    std::vector<Tokens> out(1);
    int level = 0;
    while (!stack.empty()) {
      Item item = std::move(stack.back());
      stack.pop_back();
      if (item.end) {
        hidden_.erase(hidden_.find(item.token.text));
        continue;
      }
      if (item.token.is("(") && level++ == 0) continue;
      if (item.token.is(")") && --level == 0) return out;
      if (item.token.is(",") && level == 1) {
        if (out.size() >= kMaxTokens / 1024) break;
        out.emplace_back();
        continue;
      }
      out.back().push_back(std::move(item.token));
    }
    throw GlslError("macro " + name + " has unfinished arguments");
  }

  Tokens substitute(const Macro &macro, const std::vector<Tokens> &arguments, int depth) {
    const bool none = macro.parameters.empty() && arguments.size() == 1 && arguments[0].empty();
    if (!none && arguments.size() != macro.parameters.size())
      throw GlslError("wrong number of macro arguments");
    std::vector<std::optional<Tokens>> expanded(arguments.size());
    Tokens out;
    const auto parameter = [&](const Token &t) -> std::size_t {
      const auto it = t.identifier() ? std::ranges::find(macro.parameters, t.text) : macro.parameters.end();
      return static_cast<std::size_t>(it - macro.parameters.begin());
    };
    for (std::size_t i = 0; i < macro.body.size(); ++i) {
      const Token &t = macro.body[i];
      const bool pasted = (i > 0 && macro.body[i - 1].is("##")) ||
                          (i + 1 < macro.body.size() && macro.body[i + 1].is("##"));
      if (t.is("##")) continue;
      const std::size_t p = parameter(t);
      Tokens part;
      if (p == macro.parameters.size()) part.push_back(t);
      else if (pasted) part = arguments[p];
      else {
        if (!expanded[p]) expand(arguments[p], expanded[p].emplace(), depth + 1);
        part = *expanded[p];
      }
      std::size_t first = 0;
      if (i > 0 && macro.body[i - 1].is("##") && !out.empty() && !part.empty()) {
        out.back().text += part.front().text;
        first = 1;
      }
      for (; first < part.size(); ++first) addToken(out, std::move(part[first]));
    }
    return out;
  }

  bool condition(const Tokens &tokens) {
    // `defined` reads its name before macros expand.
    Tokens resolved;
    for (std::size_t i = 0; i < tokens.size(); ++i) {
      if (!tokens[i].is("defined")) {
        resolved.push_back(tokens[i]);
        continue;
      }
      const bool paren = i + 1 < tokens.size() && tokens[i + 1].is("(");
      const std::size_t name = i + 1 + paren;
      if (name >= tokens.size() || !tokens[name].identifier() ||
          (paren && (name + 1 >= tokens.size() || !tokens[name + 1].is(")"))))
        throw GlslError("malformed defined()");
      resolved.push_back({Token::Kind::Number, macros_.contains(tokens[name].text) ? "1" : "0"});
      i = name + paren;
    }
    Tokens expanded;
    expand(resolved, expanded, 0);
    const auto value = evaluateInteger(
        expanded, [](const std::string &) { return std::optional<std::int64_t>{0}; });
    if (!value) throw GlslError("malformed #if expression");
    return *value != 0;
  }

  void directive(std::string_view line) {
    Tokens tokens;
    // The text of an #error or #pragma need not be GLSL tokens.
    std::string_view word = line;
    while (!word.empty() && isSpace(word.front())) word.remove_prefix(1);
    std::size_t length = 0;
    while (length < word.size() && isIdentifierPart(word[length])) ++length;
    const std::string_view name = word.substr(0, length);
    const std::string_view rest = word.substr(length);
    if (name.empty() || name == "pragma" || name == "line" || name == "extension") return;

    if (name == "if" || name == "ifdef" || name == "ifndef") {
      if (conditions_.size() >= static_cast<std::size_t>(kMaxNesting))
        throw GlslError("#if nested too deeply");
      const bool parent = active();
      bool value = false;
      if (parent) {
        tokenizeLine(rest, tokens);
        if (name == "if") value = condition(tokens);
        else {
          if (tokens.empty()) throw GlslError("#ifdef without a name");
          value = macros_.contains(tokens[0].text) == (name == "ifdef");
        }
      }
      conditions_.push_back({parent, value, value, false});
      return;
    }
    if (name == "elif" || name == "else" || name == "endif") {
      if (conditions_.empty()) throw GlslError("#" + std::string(name) + " without #if");
      Condition &c = conditions_.back();
      if (name == "endif") {
        conditions_.pop_back();
        return;
      }
      if (c.last) throw GlslError("#" + std::string(name) + " after #else");
      c.last = name == "else";
      c.active = false;
      if (c.parent && !c.taken) {
        if (!c.last) tokenizeLine(rest, tokens);
        c.taken = c.active = c.last || condition(tokens);
      }
      return;
    }
    if (!active()) return;
    if (name == "error") throw GlslError("#error" + std::string(rest.substr(0, 200)));
    tokenizeLine(rest, tokens);
    if (name == "version") {
      const auto value = tokens.empty() ? std::nullopt : integerLiteral(tokens[0].text);
      if (!value || *value > 1000) throw GlslError("malformed #version");
      version_ = static_cast<int>(*value);
      const bool es = version_ == 100 || (tokens.size() > 1 && tokens[1].is("es"));
      if (!es) macros_.erase("GL_ES");
      macros_["__VERSION__"].body = {tokens[0]};
      return;
    }
    if (tokens.empty() || !tokens[0].identifier())
      throw GlslError("malformed #" + std::string(name));
    if (name == "undef") {
      macros_.erase(tokens[0].text);
      return;
    }
    if (name != "define") throw GlslError("unknown directive #" + std::string(name));
    if (macros_.size() > kMaxTokens / 16) throw GlslError("the shader defines too many macros");
    Macro macro;
    std::size_t at = 1;
    // A parameter list opens right after the name.
    const auto after = rest.find(tokens[0].text) + tokens[0].text.size();
    if (after < rest.size() && rest[after] == '(') {
      macro.function = true;
      for (at = 2; at < tokens.size() && !tokens[at].is(")"); ++at) {
        if (tokens[at].is(",")) continue;
        if (!tokens[at].identifier() || macro.parameters.size() >= 256)
          throw GlslError("malformed #define " + tokens[0].text);
        macro.parameters.push_back(tokens[at].text);
      }
      if (at++ >= tokens.size()) throw GlslError("malformed #define " + tokens[0].text);
    }
    macro.body.assign(tokens.begin() + static_cast<std::ptrdiff_t>(at), tokens.end());
    macros_[tokens[0].text] = std::move(macro);
  }

  std::unordered_map<std::string, Macro> macros_;
  std::multiset<std::string> hidden_;
  std::vector<Condition> conditions_;
  Tokens pending_, out_;
  std::size_t work_ = 0;
  int version_ = 0;
};

} // namespace

Tokens tokenize(std::string_view text) {
  Tokens out;
  tokenizeLine(withoutComments(text), out);
  return out;
}

std::string spell(std::span<const Token> tokens) {
  std::string out;
  for (const Token &t : tokens) {
    out += t.text;
    out += t.is(";") || t.is("{") || t.is("}") ? '\n' : ' ';
  }
  return out;
}

std::optional<std::int64_t>
evaluateInteger(std::span<const Token> tokens,
                const std::function<std::optional<std::int64_t>(const std::string &)> &constant) {
  Evaluator e{tokens, constant};
  const std::int64_t value = e.binary(0);
  if (e.failed || e.at != tokens.size()) return std::nullopt;
  return value;
}

Preprocessed preprocess(std::string_view source, std::string_view prelude) {
  if (source.size() > kMaxSourceBytes) throw GlslError("the shader is too long");
  Preprocessor p;
  p.run(prelude);
  p.run(source);
  return p.take();
}

} // namespace x3d::runtime::extract::glsl
