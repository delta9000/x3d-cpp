// BodyStatementOrder.hpp — reorder one PROTO body node's authored child
// statements for an encoding that cannot write them in authored order.
//
// ClassicVRML assigns each node field once and admits no declaration inside an
// MFNode list; X3D-JSON holds each "-field" key once per object. A body node
// whose statements repeat a field after another field, or split a field with a
// PROTO/EXTERNPROTO declaration, is written with each field's statements
// together. A declaration that moves earlier stays before every statement that
// followed it. When moving it would make it visible to a statement that names
// another prototype the same way, the declaration is written under a fresh
// name, and instances that resolve to it use that name (DeclarationAliases).
// Node identity is unaffected: writers place DEF at the first written use.
// namespace x3d::codec.
#ifndef X3D_CODECS_BODY_STATEMENT_ORDER_HPP
#define X3D_CODECS_BODY_STATEMENT_ORDER_HPP

#include "FieldRead.hpp"
#include "X3DProto.hpp"

#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace x3d::codec {

/// Declarations written under another name, keyed by declaration address.
using DeclarationAliases = std::unordered_map<const void *, std::string>;

inline std::string declarationName(const DeclarationAliases *aliases, const void *declaration,
                                   const std::string &name) {
  if (aliases && declaration)
    if (const auto found = aliases->find(declaration); found != aliases->end())
      return found->second;
  return name;
}

/// The name an instance is written with: its declaration's written name.
inline std::string instanceName(const DeclarationAliases *aliases,
                                const runtime::ProtoInstance &instance) {
  if (instance.declaration)
    return declarationName(aliases, instance.declaration.get(), instance.name);
  if (instance.externDeclaration)
    return declarationName(aliases, instance.externDeclaration.get(), instance.name);
  return instance.name;
}

namespace body_order {

using Statement = runtime::ProtoBodyStatement;
using Kind = Statement::Kind;

inline bool isDeclaration(const Statement &s) {
  return s.kind == Kind::Proto || s.kind == Kind::ExternProto;
}

/// Prototype names a statement names or declares, at any depth (descendants,
/// instance field values, interface defaults and nested declaration bodies).
class NameCollector {
public:
  std::unordered_set<std::string> names;

  void statement(const runtime::ProtoBody &body, const Statement &s) {
    switch (s.kind) {
    case Kind::Node: node(&body, s.node); break;
    case Kind::Instance:
      if (s.instanceIndex < body.nestedInstances.size())
        instance(&body, body.nestedInstances[s.instanceIndex]);
      break;
    case Kind::Proto: if (s.proto) declaration(*s.proto); break;
    case Kind::ExternProto: if (s.externProto) names.insert(s.externProto->name); break;
    }
  }

private:
  std::unordered_set<const void *> seen_;

  void instance(const runtime::ProtoBody *body, const runtime::ProtoInstance &i) {
    names.insert(i.name);
    for (const auto &value : i.fieldValues)
      for (const auto &n : value.nodeValue) node(body, n);
  }

  void declaration(const runtime::ProtoDeclaration &d) {
    if (!seen_.insert(&d).second) return;
    names.insert(d.name);
    for (const auto &field : d.interface)
      for (const auto &n : field.nodeDefault) node(&d.body, n);
    for (const auto &i : d.body.nestedInstances) instance(&d.body, i);
    for (const auto &n : d.body.nodes) node(&d.body, n);
    for (const auto &s : d.body.statements) statement(d.body, s);
  }

  void node(const runtime::ProtoBody *body, const std::shared_ptr<nodes::X3DNode> &n) {
    if (!n || !seen_.insert(n.get()).second) return;
    if (const auto *t = dynamic_cast<const runtime::ProtoInstanceTemplate *>(n.get()))
      instance(body, t->instance);
    if (body) {
      if (const auto found = body->nodeStatements.find(n); found != body->nodeStatements.end())
        for (const auto &s : found->second) statement(*body, s);
    }
    runtime::forEachChildNode(*n, [&](const core::FieldInfo &, const std::shared_ptr<nodes::X3DNode> &c) {
      node(body, c);
    });
  }
};

inline std::unordered_set<std::string> namesIn(const runtime::ProtoBody &body,
                                               const std::vector<Statement> &statements,
                                               std::size_t begin, std::size_t end) {
  NameCollector collect;
  for (std::size_t i = begin; i < end && i < statements.size(); ++i)
    if (!isDeclaration(statements[i])) collect.statement(body, statements[i]);
  return std::move(collect.names);
}

inline const void *declarationKey(const Statement &s) {
  return s.kind == Kind::Proto ? static_cast<const void *>(s.proto.get())
                               : static_cast<const void *>(s.externProto.get());
}

inline const std::string &declaredName(const Statement &s) {
  return s.kind == Kind::Proto ? s.proto->name : s.externProto->name;
}

} // namespace body_order

/// Where a moved declaration goes relative to the field's statements.
enum class DeclarationPlacement {
  InsideField, ///< JSON: declarations sit in a "-field" array.
  BeforeField, ///< ClassicVRML: declarations sit between field assignments.
};

/// Reorder `statements` (one body node's children, from orderedNodeStatements)
/// so each field's node and instance statements are contiguous and, for
/// BeforeField, no declaration splits them. Aliases for renamed declarations
/// are added to `aliases`.
inline std::vector<runtime::ProtoBodyStatement>
groupStatementsByField(const runtime::ProtoBody &body,
                       const std::vector<runtime::ProtoBodyStatement> &statements,
                       DeclarationPlacement placement, DeclarationAliases &aliases) {
  using body_order::NameCollector;
  using body_order::Statement;
  using body_order::declarationKey;
  using body_order::declaredName;
  using body_order::isDeclaration;
  using body_order::namesIn;
  std::vector<Statement> out;
  out.reserve(statements.size());
  std::unordered_set<std::string> taken; // filled on first rename
  bool haveTaken = false;
  for (const Statement &s : statements) {
    if (isDeclaration(s) || s.field.empty()) {
      out.push_back(s);
      continue;
    }
    std::size_t last = out.size();
    for (std::size_t i = out.size(); i-- > 0;)
      if (!isDeclaration(out[i]) && out[i].field == s.field) { last = i; break; }
    if (last == out.size()) {
      out.push_back(s);
      continue;
    }
    const std::size_t p = last + 1;
    bool otherField = false, declarations = false;
    for (std::size_t i = p; i < out.size(); ++i)
      (isDeclaration(out[i]) ? declarations : otherField) = true;
    if (!otherField && (!declarations || placement == DeclarationPlacement::InsideField)) {
      out.push_back(s);
      continue;
    }
    std::size_t dest = p;
    if (placement == DeclarationPlacement::BeforeField)
      while (dest > 0 && !isDeclaration(out[dest - 1]) && out[dest - 1].field == s.field) --dest;
    // Each declaration in [p, end) moves to `dest`, jumping the statements in
    // [dest, its position). Rename it when one of them names it.
    std::vector<Statement> moved, rest;
    for (std::size_t i = p; i < out.size(); ++i) {
      if (!isDeclaration(out[i])) {
        rest.push_back(out[i]);
        continue;
      }
      const auto jumped = namesIn(body, out, dest, i);
      const auto &name = declaredName(out[i]);
      if (jumped.contains(name) && !aliases.contains(declarationKey(out[i]))) {
        if (!haveTaken) {
          NameCollector all;
          for (const auto &d : statements) all.statement(body, d);
          taken = std::move(all.names);
          for (const auto &[key, alias] : aliases) taken.insert(alias);
          haveTaken = true;
        }
        std::string fresh;
        for (int n = 2; fresh.empty() || taken.contains(fresh); ++n)
          fresh = name + "_" + std::to_string(n);
        taken.insert(fresh);
        aliases[declarationKey(out[i])] = fresh;
      }
      moved.push_back(out[i]);
    }
    std::vector<Statement> next(out.begin(), out.begin() + static_cast<std::ptrdiff_t>(dest));
    next.insert(next.end(), moved.begin(), moved.end());
    next.insert(next.end(), out.begin() + static_cast<std::ptrdiff_t>(dest),
                out.begin() + static_cast<std::ptrdiff_t>(p));
    next.push_back(s);
    next.insert(next.end(), rest.begin(), rest.end());
    out = std::move(next);
  }
  return out;
}

} // namespace x3d::codec

#endif // X3D_CODECS_BODY_STATEMENT_ORDER_HPP
