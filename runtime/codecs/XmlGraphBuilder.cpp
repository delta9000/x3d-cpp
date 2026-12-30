#include "UnitSerialization.hpp"
#include "HAnimMotionFieldPresence.hpp"
#include "XmlGraphBuilder.hpp"

#include "DynamicField.hpp"
#include "FieldValueIO.hpp"
#include "InlineSource.hpp"
#include "ProtoNameMaps.hpp"
#include "UrlLists.hpp"
#include "VersionHeader.hpp"
#include "X3DProtoFieldOrder.hpp"
#include "X3DProto.hpp"
#include "X3DScene.hpp"
#include "XmlLite.hpp"
#include "parse/NodeBuilder.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"

#include <algorithm>
#include <string>
#include <utility>

namespace x3d::codec {
using namespace x3d::core;
using x3d::nodes::X3DNodeFactory;

namespace {
// Scene and ProtoBody imports have identical XML representation.
void appendImport(xml::Element &parent, const runtime::Import &imp) {
  auto *element = parent.addChild("IMPORT");
  element->setAttr("inlineDEF", imp.inlineDEF);
  element->setAttr("importedDEF", imp.importedDEF);
  if (!imp.as.empty())
    element->setAttr("AS", imp.as);
  if (!imp.description.empty())
    element->setAttr("description", imp.description);
}
} // namespace

void XmlGraphBuilder::writeSceneInto(xml::Element *scene,
                                     const runtime::Scene &s,
                                     const std::vector<runtime::Unit> *units) {
  scene_ = &s;
  opaque_ = &s.opaqueChildren;
  unitDefaults_ = authoredUnitDefaults(s.authoredScalarFields,
                                       units ? *units : s.sourceUnits);
  units_ = units ? units : &s.sourceUnits;
  authorFields_ =
      s.authorFields
          .get(); // enable <ProtoInstance> re-emit for expanded primaries below
  // Emit declarations before nodes: X3D requires declarations before use.
  for (const auto &e : s.externProtoDeclarations)
    if (e)
      scene->children.push_back(writeExternProtoDeclareElement(*e));
  for (const auto &d : s.protoDeclarations)
    if (d)
      scene->children.push_back(writeProtoDeclareElement(*d));
  for (const auto &n : s.rootNodes) {
    auto child = writeNodeElement(n, "");
    if (child)
      scene->children.push_back(std::move(child));
  }
  // Emit programmatic root instances without an authored graph slot.
  for (const auto &inst : s.protoInstances)
    if (!inst.expanded && !inst.hasPlacementTemplate() && inst.parent.expired())
      scene->children.push_back(writeProtoInstanceElement(inst, ""));
  // A ROUTE may name an imported node, so it comes after the IMPORT.
  for (const auto &imp : s.imports)
    appendImport(*scene, imp);
  for (const auto &r : s.routes) {
    xml::Element *e = scene->addChild("ROUTE");
    e->setAttr("fromNode", r.fromNode);
    e->setAttr("fromField", r.fromField);
    e->setAttr("toNode", r.toNode);
    e->setAttr("toField", r.toField);
  }
  for (const auto &exp : s.exports) {
    xml::Element *e = scene->addChild("EXPORT");
    e->setAttr("localDEF", exp.localDEF);
    if (!exp.as.empty())
      e->setAttr("AS", exp.as);
    if (!exp.description.empty())
      e->setAttr("description", exp.description);
  }
}

std::string XmlGraphBuilder::formatEmittedValue(X3DFieldType type,
                                                const std::any &value) const {
  if (policy_.options.significantDigits)
    return formatValue(type, value, policy_.options);
  return policy_.formatValue(type, value);
}

X3DNode *XmlGraphBuilder::defaultFor(const std::string &typeName) {
  auto it = defaults_.find(typeName);
  if (it != defaults_.end())
    return it->second.get();
  auto fresh = X3DNodeFactory::create(typeName);
  X3DNode *raw = fresh.get();
  defaults_[typeName] = std::move(fresh);
  return raw;
}

std::unique_ptr<xml::Element>
XmlGraphBuilder::writeNodeElement(const std::shared_ptr<X3DNode> &node,
                                  const std::string &containerOverride) {
  if (!node)
    return nullptr;

  // Inline round-trip: if this node is the synthetic Group of an expanded
  // <Inline>, re-emit the original <Inline url=.../> and do not descend into
  // the Group's child content (which the reader will re-fetch on load).
  if (scene_) {
    auto il = scene_->expandedInlines.find(node.get());
    if (il != scene_->expandedInlines.end())
      return writeNodeElement(il->second, containerOverride);
  }
  const WriteNodeGuard guard(writeState_, *node, seen_);

  // Re-emit a captured instance, retaining DEF/USE identity even after its
  // template node has been materialized into a concrete primary.
  const runtime::ProtoInstance *source = nullptr;
  if (scene_) {
    auto it = scene_->expandedSources.find(node.get());
    if (it != scene_->expandedSources.end())
      source = &it->second;
  }
  const auto live = !source && instances_ ? instances_(*node) : nullptr;
  if (live)
    source = live.get();
  auto wrapper =
      std::dynamic_pointer_cast<runtime::ProtoInstanceTemplate>(node);
  const auto *placed = scene_ && !source && wrapper
                           ? scene_->instanceAtPlacement(node.get())
                           : nullptr;
  if (!source)
    source = placed;
  if (!source && wrapper)
    source = &wrapper->instance;
  if (source) {
    const std::string def = placed ? placed->DEF : node->getDEF();
    if (seen_.count(node.get())) {
      auto el = std::make_unique<xml::Element>();
      el->name = "ProtoInstance";
      el->setAttr("USE", def);
      if (!containerOverride.empty())
        el->setAttr("containerField", containerOverride);
      return el;
    }
    if (!def.empty())
      seen_.insert(node.get());
    auto inst = *source;
    inst.DEF = def;
    return writeProtoInstanceElement(inst, containerOverride);
  }

  // An opaque unknown node re-emits exactly what the reader kept: authored
  // attributes in order, its own containerField, character data and children.
  if (auto unknown = std::dynamic_pointer_cast<runtime::UnknownNode>(node)) {
    auto el = std::make_unique<xml::Element>();
    el->name = unknown->typeName;
    const std::string def = node->getDEF();
    if (seen_.count(node.get())) {
      el->setAttr("USE", def);
      if (!containerOverride.empty())
        el->setAttr("containerField", containerOverride);
      return el;
    }
    if (!def.empty()) {
      el->setAttr("DEF", def);
      seen_.insert(node.get());
    }
    for (const auto &a : unknown->attributes)
      el->setAttr(a.first, a.second);
    // The slot it sits in on an unknown parent, else its own authored one.
    if (!containerOverride.empty() && containerOverride != unknown->defaultContainerField())
      el->setAttr("containerField", containerOverride);
    else if (!unknown->containerField.empty())
      el->setAttr("containerField", unknown->containerField);
    el->text = unknown->text;
    writeAuthorFields(*el, *node);
    if (bodyIsc_)
      attachIsBlocks(*el, node, *bodyIsc_);
    for (const auto &c : unknown->children)
      if (auto child = writeNodeElement(c.node, c.containerField))
        el->children.push_back(std::move(child));
    return el;
  }

  const std::string typeName = node->nodeTypeName();
  auto el = std::make_unique<xml::Element>();
  el->name = typeName;

  // DEF/USE handling by node identity.
  const std::string def = node->getDEF();
  if (seen_.count(node.get())) {
    // Already written: emit a USE reference (no fields, no children).
    el->setAttr("USE", def);
    if (!containerOverride.empty())
      el->setAttr("containerField", containerOverride);
    return el;
  }
  if (!def.empty()) {
    el->setAttr("DEF", def);
    seen_.insert(node.get());
  }

  X3DNode *defaults = defaultFor(typeName);

  // Emit value attributes; recurse node fields into children.
  const FieldTable &table = node->fields();
  for (const FieldInfo &f : table) {
    // outputOnly fields are runtime state (isBound, isActive): never authored.
    if (!f.isReadable() || f.access == AccessType::OutputOnly)
      continue;
    if (f.x3dName == "DEF" || f.x3dName == "USE")
      continue; // handled above
    if (f.x3dName == "IS")
      continue; // prototype plumbing, not a serializable attribute
    // Script and shader source is written as a CDATA body (below).
    if (f.x3dName == "sourceCode" && inlineSource(*node))
      continue;

    if (f.isNode()) {
      if (!bodyOrder_ && !policy_.authoredChildOrder)
        writeNodeField(*el, node, f);
      continue;
    }

    // Value (attribute) field.
    std::string text;
    std::string defText;
    std::any value;
    if (f.isEnum()) {
      if (!f.getEnumString)
        continue;
      text = enumTokensForDocVersion(f.getEnumString(*node), policy_.version);
      if (defaults && f.getEnumString)
        defText =
            enumTokensForDocVersion(f.getEnumString(*defaults), policy_.version);
    } else {
      value = f.get(*node);
      text = policy_.formatValue(f.type, value);
      if (defaults) {
        // Find the matching field on the defaults instance (same name).
        for (const FieldInfo &df : defaults->fields()) {
          if (df.x3dName == f.x3dName && df.isReadable()) {
            defText = policy_.formatValue(df.type, df.get(*defaults));
            break;
          }
        }
      }
    }
    // Omit fields equal to their default to keep output clean.
    if (const auto explicitField = runtime::hanim::explicitMotionField(*node, f.x3dName);
        explicitField ? !*explicitField : defaults && text == defText &&
            !defaultVariesByVersion(*node, f.x3dName) &&
            !(unitDefaults_ && unitDefaults_->contains(node, f.x3dName)))
      continue;
    if (auto authored = authoringValue(scene_, units_, *node, f)) {
      value = std::move(*authored);
      text = policy_.formatValue(f.type, value);
    }
    if (usesUrls(policy_.options) && !f.isEnum() && isUrlListField(f.x3dName)) {
      value = mappedUrls(policy_.options, f.type, std::move(value),
                         [&] { return urlUse(node->nodeTypeName(), f.x3dName); });
      text = policy_.formatValue(f.type, value);
    }
    if (policy_.options.significantDigits && !f.isEnum())
      text = formatValue(f.type, value, policy_.options);
    if (f.type == X3DFieldType::MFEnum) // an MFString on the wire
      text = fmtMFString(tokenize(text));
    // An empty SF/MFString that is also the default-empty is already skipped;
    // emit non-default empties (rare) too.
    el->setAttr(f.x3dName, text);
  }

  // Node-child fields, in authored order (round-trip fidelity) so a node
  // shared across fields keeps its authored DEF placement; declaration order
  // when nothing was recorded for this node.
  if (bodyOrder_) {
    for (const auto &entry :
         runtime::orderedNodeStatements(*bodyOrder_, node)) {
      switch (entry.kind) {
      case runtime::ProtoBodyStatement::Kind::Node:
        if (auto child = writeNodeElement(entry.node, entry.field))
          el->children.push_back(std::move(child));
        break;
      case runtime::ProtoBodyStatement::Kind::Instance:
        el->children.push_back(writeProtoInstanceElement(
            bodyOrder_->nestedInstances[entry.instanceIndex], entry.field));
        break;
      case runtime::ProtoBodyStatement::Kind::Proto:
        el->children.push_back(writeProtoDeclareElement(*entry.proto));
        break;
      case runtime::ProtoBodyStatement::Kind::ExternProto:
        el->children.push_back(
            writeExternProtoDeclareElement(*entry.externProto));
        break;
      }
    }
  } else if (policy_.authoredChildOrder) {
    for (const FieldInfo *cf :
         x3d::codec::build::orderedChildFields(*node, scene_))
      writeNodeField(*el, node, *cf);
  }

  // Unknown-type children this node has no field for, kept by the reader.
  if (opaque_) {
    auto oc = opaque_->find(node.get());
    if (oc != opaque_->end())
      for (const auto &c : oc->second)
        if (auto child = writeNodeElement(c, ""))
          el->children.push_back(std::move(child));
  }

  // Scene-level nested ProtoInstances: any un-expanded ProtoInstance whose
  // parent is this node (scene.protoInstances, !expanded, parent==node) must
  // be re-emitted as a child of this element in its parentField slot.
  // These instances are not in the node graph (expansion failed) and not
  // scene-root (parent is live), so without this injection they are lost.
  // Scene-root instances (parent.expired()) are handled in writeSceneInto.
  if (scene_) {
    for (const auto &inst : scene_->protoInstances) {
      if (inst.expanded || inst.hasPlacementTemplate())
        continue;
      auto p = inst.parent.lock();
      if (!p || p.get() != node.get())
        continue;
      const std::string slot =
          inst.parentField.empty() ? inst.containerField : inst.parentField;
      el->children.push_back(writeProtoInstanceElement(inst, slot));
    }
  }

  if (!containerOverride.empty()) {
    // Stamp the parent's slot so the reader can route this child back to the
    // correct field by matching containerField against the parent's node-field
    // names — fully reflection-driven, no per-node default-container table.
    el->setAttr("containerField", containerOverride);
  }
  // inside a ProtoBody re-emit, attach this node's <IS> block (if any)
  // as its last child. Threading via bodyIsc_ through the recursion means a
  // node nested arbitrarily deep in a body node gets its IS re-emitted, not
  // just the top body node.
  if (bodyIsc_)
    attachIsBlocks(*el, node, *bodyIsc_);
  // Author fields use declarations (ISO/IEC 19775-1, 29.4.1 and Clause 31).
  writeAuthorFields(*el, *node);
  return el;
}

void XmlGraphBuilder::writeAuthorFields(xml::Element &el, const X3DNode &node) {
  const std::vector<FieldInfo> declared =
      authorFields_ ? authorFields_->authorFields(node) : std::vector<FieldInfo>{};
  for (const FieldInfo &f : declared) {
    xml::Element *fe = el.addChild("field");
    fe->setAttr("name", f.x3dName);
    fe->setAttr("type", fieldTypeName(f.type));
    fe->setAttr("accessType", accessTypeName(f.access));
    // Re-emit a value only for fields that hold a persistent default and can
    // be read back (initializeOnly/inputOutput); input/outputOnly carry none.
    if (f.isReadable() && (f.access == AccessType::InitializeOnly ||
                           f.access == AccessType::InputOutput)) {
      std::any v = f.get(node);
      if (f.type == X3DFieldType::SFNode || f.type == X3DFieldType::MFNode) {
        // Node-typed default: the node(s) as child elements (USE once seen).
        MFNode nodes;
        if (auto *n = std::any_cast<SFNode>(&v); n && *n)
          nodes.push_back(*n);
        if (auto *m = std::any_cast<MFNode>(&v))
          nodes = *m;
        for (const auto &n : nodes)
          if (n)
            if (auto child = writeNodeElement(n, ""))
              fe->children.push_back(std::move(child));
      } else if (v.has_value()) {
        fe->setAttr("value", formatEmittedValue(f.type, mappedUrls(policy_.options, f.type, v, [&] {
                      return urlUse("", f.x3dName);
                    })));
      }
    }
  }
  if (const std::string *source = inlineSource(node); source && !source->empty())
    el.text = *source;
}

void XmlGraphBuilder::writeNodeField(xml::Element &parent,
                                     const std::shared_ptr<X3DNode> &owner,
                                     const FieldInfo &f) {
  const std::string slot = f.containerField; // the parent field name
  std::any v = f.get(*owner);
  if (f.type == X3DFieldType::SFNode) {
    auto child = std::any_cast<std::shared_ptr<X3DNode>>(v);
    if (!child)
      return;
    auto el = writeNodeElement(child, slot);
    if (el)
      parent.children.push_back(std::move(el));
  } else { // MFNode
    auto vec = std::any_cast<std::vector<std::shared_ptr<X3DNode>>>(v);
    for (const auto &child : vec) {
      if (!child)
        continue;
      auto el = writeNodeElement(child, slot);
      if (el)
        parent.children.push_back(std::move(el));
    }
  }
}

std::unique_ptr<xml::Element> XmlGraphBuilder::writeProtoInstanceElement(
    const runtime::ProtoInstance &src, const std::string &containerOverride) {
  auto el = std::make_unique<xml::Element>();
  el->name = "ProtoInstance";
  el->setAttr("name", src.name);
  if (!src.DEF.empty())
    el->setAttr("DEF", src.DEF);
  if (!containerOverride.empty())
    el->setAttr("containerField", containerOverride);
  else if (!src.containerField.empty() && src.containerField != "children")
    el->setAttr("containerField", src.containerField);

  for (const runtime::ProtoFieldValue &fv : src.fieldValues) {
    xml::Element *fe = el->addChild("fieldValue");
    fe->setAttr("name", fv.name);
    if (!fv.nodeValue.empty()) {
      for (const auto &child : fv.nodeValue) {
        auto ce = writeNodeElement(child, "");
        if (ce)
          fe->children.push_back(std::move(ce));
      }
    } else if (fv.value.has_value()) {
      if (const runtime::ProtoField *pf = src.interfaceField(fv.name))
        fe->setAttr("value", formatEmittedValue(pf->type, mappedUrls(
            policy_.options, pf->type, typedFieldValue(pf->type, fv.value),
            [&] { return urlUse(src, fv.name); })));
      else if (const auto *text = std::any_cast<std::string>(&fv.value))
        fe->setAttr("value", *text); // undeclared: the authored text as read
    }
  }
  if (!src.isConnections.empty()) {
    xml::Element *is = el->addChild("IS");
    for (const auto &c : src.isConnections) {
      xml::Element *connect = is->addChild("connect");
      connect->setAttr("nodeField", c.nodeField);
      connect->setAttr("protoField", c.protoField);
    }
  }
  return el;
}

std::unique_ptr<xml::Element>
XmlGraphBuilder::writeProtoFieldElement(const runtime::ProtoField &f,
                                        const runtime::ProtoDeclaration *owner) {
  auto fe = std::make_unique<xml::Element>();
  fe->name = "field";
  fe->setAttr("name", f.name);
  fe->setAttr("type", fieldTypeName(f.type));
  fe->setAttr("accessType", accessTypeName(f.access));
  if (!f.appinfo.empty())
    fe->setAttr("appinfo", f.appinfo);
  if (!f.documentation.empty())
    fe->setAttr("documentation", f.documentation);
  if (!f.nodeDefault.empty()) {
    for (const auto &n : f.nodeDefault) {
      auto ce = writeNodeElement(n, "");
      if (ce)
        fe->children.push_back(std::move(ce));
    }
  } else if (f.value.has_value() && (f.access == AccessType::InitializeOnly ||
                                     f.access == AccessType::InputOutput)) {
    fe->setAttr("value", formatEmittedValue(f.type, mappedUrls(policy_.options, f.type, f.value, [&] {
                  return owner ? urlUse(*owner, f.name) : urlUse("", f.name);
                })));
  }
  return fe;
}

std::unique_ptr<xml::Element>
XmlGraphBuilder::writeProtoDeclareElement(const runtime::ProtoDeclaration &d) {
  auto el = std::make_unique<xml::Element>();
  el->name = "ProtoDeclare";
  el->setAttr("name", d.name);
  if (!d.appinfo.empty())
    el->setAttr("appinfo", d.appinfo);
  if (!d.documentation.empty())
    el->setAttr("documentation", d.documentation);
  auto iface = std::make_unique<xml::Element>();
  iface->name = "ProtoInterface";
  // Interface defaults and body nodes share the declaration's DEF scope.
  XmlGraphBuilder bodyWriter(policy_);
  bodyWriter.authorFields_ = d.authorFields.get();
  bodyWriter.opaque_ = &d.opaqueChildren;
  // Raw readers do not snapshot sourceUnits; inherit the document's need to
  // retain authored defaults as well as honoring declaration-local units.
  bodyWriter.unitDefaults_ = unitDefaults_ ? &d.authoredScalarFields
      : authoredUnitDefaults(d.authoredScalarFields, d.sourceUnits);
  bodyWriter.bodyIsc_ = &d.body.isConnections;
  bodyWriter.bodyOrder_ = &d.body;
  for (const auto &f : d.interface)
    iface->children.push_back(bodyWriter.writeProtoFieldElement(f, &d));
  if (!iface->children.empty())
    el->children.push_back(std::move(iface));

  auto body = std::make_unique<xml::Element>();
  body->name = "ProtoBody";
  // Re-emit template nodes using the same local DEF scope as interface
  // defaults. hand the body's IS list to the body writer so writeNodeElement
  // attaches <IS> blocks at every depth during the recursive descent (the top
  // body node and any node nested inside it). No separate top-level attach.
  for (const auto &entry : d.body.orderedStatements()) {
    switch (entry.kind) {
    case runtime::ProtoBodyStatement::Kind::Node: {
      auto ne = bodyWriter.writeNodeElement(entry.node, "");
      if (!ne)
        break;
      body->children.push_back(std::move(ne));
      break;
    }
    case runtime::ProtoBodyStatement::Kind::Instance: {
      auto ie = bodyWriter.writeProtoInstanceElement(
          d.body.nestedInstances[entry.instanceIndex], std::string());
      if (ie)
        body->children.push_back(std::move(ie));
      break;
    }
    case runtime::ProtoBodyStatement::Kind::Proto:
      if (entry.proto)
        body->children.push_back(
            bodyWriter.writeProtoDeclareElement(*entry.proto));
      break;
    case runtime::ProtoBodyStatement::Kind::ExternProto:
      if (entry.externProto)
        body->children.push_back(
            bodyWriter.writeExternProtoDeclareElement(*entry.externProto));
      break;
    }
  }
  for (const auto &imp : d.body.imports)
    appendImport(*body, imp);
  for (const auto &r : d.body.routes) {
    xml::Element *re = body->addChild("ROUTE");
    re->setAttr("fromNode", r.fromNode);
    re->setAttr("fromField", r.fromField);
    re->setAttr("toNode", r.toNode);
    re->setAttr("toField", r.toField);
  }
  el->children.push_back(std::move(body));
  return el;
}

std::unique_ptr<xml::Element> XmlGraphBuilder::writeExternProtoDeclareElement(
    const runtime::ExternProtoDeclaration &d) {
  auto el = std::make_unique<xml::Element>();
  el->name = "ExternProtoDeclare";
  el->setAttr("name", d.name);
  if (!d.appinfo.empty())
    el->setAttr("appinfo", d.appinfo);
  if (!d.documentation.empty())
    el->setAttr("documentation", d.documentation);
  if (!d.url.empty())
    el->setAttr("url", fmtMFString(mappedUrls(policy_.options, d.url)));
  for (const auto &f : d.interface)
    el->children.push_back(writeProtoFieldElement(f));
  return el;
}

void XmlGraphBuilder::attachIsBlocks(
    xml::Element &nodeEl, const std::shared_ptr<X3DNode> &node,
    const std::vector<runtime::IsConnection> &isc) {
  xml::Element *is = nullptr;
  for (const auto &c : isc) {
    if (c.node.get() != node.get())
      continue;
    if (!is)
      is = nodeEl.addChild("IS");
    xml::Element *conn = is->addChild("connect");
    conn->setAttr("nodeField", c.nodeField);
    conn->setAttr("protoField", c.protoField);
  }
}

void XmlGraphBuilder::orderAttributes(xml::Element &element) const {
  if (!policy_.sortAttributes)
    return;
  std::stable_sort(
      element.attributes.begin(), element.attributes.end(),
      [](const auto &a, const auto &b) { return a.first < b.first; });
  for (const auto &child : element.children)
    orderAttributes(*child);
}

} // namespace x3d::codec
