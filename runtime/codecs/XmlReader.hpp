// X3D-XML reader. USE preserves identity and ignores other fields on the element.
// Child placement follows containerField, then slot name, then the first node field.

#ifndef X3D_XML_READER_HPP
#define X3D_XML_READER_HPP

#include "ResourceBudget.hpp"
#include "DynamicField.hpp"
#include "FieldAliases.hpp"
#include "FieldValueIO.hpp"
#include "HeaderDiagnostics.hpp"
#include "OpenNodeScope.hpp"
#include "ProtoNameMaps.hpp"
#include "x3d/nodes/Script.hpp"
#include "x3d/nodes/ShaderPart.hpp"
#include "x3d/nodes/ShaderProgram.hpp"
#include "x3d/nodes/X3DProgrammableShaderObject.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include "X3DRuntime.hpp"
#include "XmlLite.hpp"
#include "parse/NodeBuilder.hpp"

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include "CoreTypes.hpp"

namespace x3d::codec {

using x3d::nodes::X3DNodeFactory;

/// Parses X3D-XML into the runtime document model.
class XmlReader {
public:
  /// Parse a full X3D document string. Throws std::runtime_error on malformed
  /// XML. Unknown node/element names are skipped gracefully.
  runtime::X3DDocument readDocument(const std::string &xmlText) {
    readerWarnings_.clear();
    protoWarnings_.clear();
    authoredNames_.clear();
    auto root = xml::parse(xmlText);
    runtime::X3DDocument doc;
    // An unversioned document reads as 3.0. Set here, not
    // via the X3DDocument member default (that is the 4.0 authoring default).
    doc.version = "3.0";
    doc.versionDeclared = false;
    checkHeaderOrder_ = false;
    documentVersion_ = doc.version;
    if (!root) {
      doc.fileHeaderError = "An X3D XML file requires an X3D root element";
      return doc;
    }

    // Accept either <X3D> root or a bare <Scene> root.
    const xml::Element *x3d = root.get();
    if (x3d->name == "X3D") {
      if (const std::string *p = x3d->attr("profile"))
        doc.setProfileToken(*p);
      if (const std::string *v = x3d->attr("version")) {
        doc.version = *v;
        doc.versionDeclared = true;
      } else {
        doc.fileHeaderError = "The X3D XML root requires a version attribute";
      }
      documentVersion_ = doc.version;
      checkHeaderOrder_ = doc.version.starts_with("4.");
      bool seenHead = false;
      bool seenScene = false;
      for (const auto &child : x3d->children) {
        if (child->name == "head") {
          if (checkHeaderOrder_ && (seenHead || seenScene))
            readerWarnings_.push_back(headerDiagnostic(
                "XML head must appear at most once, before Scene", true));
          seenHead = true;
          readHead(*child, doc.head);
        } else if (child->name == "Scene") {
          seenScene = true;
          readScene(*child, doc.scene);
        } else if (checkHeaderOrder_ && headStatement(child->name)) {
          readerWarnings_.push_back(headerDiagnostic(
              "XML " + child->name + " belongs in head", false));
        }
      }
    } else {
      doc.fileHeaderError = "An X3D XML file requires an X3D root element";
      if (x3d->name == "Scene") readScene(*x3d, doc.scene);
    }
    authoredNames_.checkScope(doc.scene.imports, doc.scene.exports, readerWarnings_);
    doc.scene.resolveRoutes();
    doc.readerWarnings.insert(doc.readerWarnings.end(), readerWarnings_.begin(),
                              readerWarnings_.end());
    doc.protoWarnings = std::move(protoWarnings_);
    return doc;
  }

private:
  // Reader-recovery diagnostics accumulated during the current readDocument()
  // call, moved into X3DDocument.readerWarnings on return.
  std::vector<runtime::ReaderWarning> readerWarnings_;
  std::vector<runtime::ProtoWarning> protoWarnings_;
  build::AuthoredNames authoredNames_;
  bool capturingProtoFieldValue_ = false;
  bool checkHeaderOrder_ = false;
  std::string documentVersion_;

  enum class HeadStatement { Component, Unit, Meta };

  static std::optional<HeadStatement> headStatement(std::string_view name) {
    if (name == "component") return HeadStatement::Component;
    if (name == "unit") return HeadStatement::Unit;
    if (name == "meta") return HeadStatement::Meta;
    return std::nullopt;
  }

  void readHead(const xml::Element &head, runtime::Head &out) {
    std::optional<HeadStatement> last;
    for (const auto &c : head.children) {
      const auto statement = headStatement(c->name);
      if (!statement) {
        if (checkHeaderOrder_)
          readerWarnings_.push_back(headerDiagnostic("XML " + c->name + " is not allowed in head", false));
        continue;
      }
      if (checkHeaderOrder_) {
        if (last && *statement < *last)
          readerWarnings_.push_back(headerDiagnostic("XML " + c->name + " is out of order in head", true));
        if (!last || *last < *statement) last = statement;
      }
      if (*statement == HeadStatement::Component) {
        runtime::Component comp;
        comp.name = c->attrOr("name", "");
        comp.level = parseInt(c->attrOr("level", "1"));
        out.components.push_back(std::move(comp));
      } else if (*statement == HeadStatement::Unit) {
        runtime::Unit u;
        u.category = c->attrOr("category", "");
        u.name = c->attrOr("name", "");
        u.conversionFactor = parseUnitConversionFactor(
            c->attrOr("conversionFactor", ""));
        out.units.push_back(std::move(u));
      } else {
        runtime::Meta m;
        m.name = c->attrOr("name", "");
        m.content = c->attrOr("content", "");
        m.dir = c->attrOr("dir", "");
        m.httpEquiv = c->attrOr("http-equiv", "");
        m.lang = c->attrOr("lang", "");
        m.scheme = c->attrOr("scheme", "");
        out.meta.push_back(std::move(m));
      }
    }
  }

  void readScene(const xml::Element &scene, runtime::Scene &out) {
    for (const auto &c : scene.children) {
      if (readNestedStatement(*c, out, nullptr))
        continue;
      if (c->name == "ProtoDeclare") {
        readProtoDeclare(*c, out);
      } else if (c->name == "ExternProtoDeclare") {
        readExternProtoDeclare(*c, out);
      } else if (c->name == "ProtoInstance") {
        // A USE of a fieldValue template retains the same node identity as
        // that value; a fresh scene-root instance also gets a positioned
        // template node linked to its structural record.
        auto use = c->attr("USE");
        auto alias = use ? std::dynamic_pointer_cast<runtime::ProtoInstanceTemplate>(
                               out.resolve(*use)) : nullptr;
        if (alias)
          out.addRootNode(alias);
        else {
          readProtoInstance(*c, out, /*parent=*/nullptr, /*parentSlot=*/"");
          auto &inst = out.protoInstances.back();
          auto node = std::make_shared<runtime::ProtoInstanceTemplate>(inst);
          inst.placementTemplate = node;
          out.addRootNode(node);
        }
      } else {
        auto node = readNode(*c, out);
        if (node)
          out.addRootNode(node);
      }
    }
  }

  /// Build a node (and its subtree) from an element, using `scene` for the DEF
  /// symbol table so USE shares identity.
  std::shared_ptr<X3DNode> readNode(const xml::Element &el,
                                    runtime::Scene &scene,
                                    runtime::ProtoBody *currentProtoBody = nullptr) {
    if (checkHeaderOrder_ && (headStatement(el.name) || el.name == "head")) {
      const auto detail = el.name == "head" ? "XML head must be a child of X3D before Scene"
                                           : "XML " + el.name + " belongs in head";
      readerWarnings_.push_back(headerDiagnostic(detail, !el.hasAttr("USE")));
    }
    // USE: resolve to the existing shared node; ignore this element's fields.
    if (const std::string *use = el.attr("USE")) {
      return scene.resolve(*use);
    }

    auto node = X3DNodeFactory::create(el.name);
    if (!node)
      return readUnknownNode(el, scene, currentProtoBody);
    parse_meter::chargeNode();

    const FieldTable &table = node->fields();

    // Set value attributes.
    for (const auto &a : el.attributes) {
      const std::string &key = a.first;
      const std::string &val = a.second;
      if (key == "containerField")
        continue; // structural, consumed by the parent
      if (key == "USE")
        continue; // handled above
      std::string fieldName(canonicalInputFieldName(el.name, key));
      const FieldInfo *f = findField(table, fieldName);
      if (!f) {
        // Namespaced attributes (xmlns:*, xsd:*) are XML, not fields.
        if (key.find(':') == std::string::npos)
          readerWarnings_.push_back({runtime::ReaderWarning::Kind::UnknownField,
                                     "unknown field '" + key + "' on " + el.name +
                                         " discarded"});
        continue;
      }
      if (build::applyField(*node, f->x3dName, val))
        scene.authoredScalarFields.record(node, f->x3dName);
    }

    // Register DEF before recursing so a USE inside the subtree can resolve to
    // this node (and so addRootNode's auto-registration is consistent).
    const std::string def = node->getDEF();
    authoredNames_.recordDef(def, el.sourceOffset, readerWarnings_);
    if (!def.empty())
      scene.define(def, node);
    // Keep a DEF'd node open while its subtree is read, so a USE of it inside
    // the subtree is not attached (the node would contain itself).
    OpenNodeScope open(def.empty() ? nullptr : node.get());

    // inside a ProtoBody, record any <IS><connect/></IS> block carried by
    // this node element (at any depth) as an IsConnection bound to the just-built
    // node. Threading collection through readNode (rather than only scanning the
    // top body node in readProtoBody) makes IS re-bind correctly for a node
    // nested arbitrarily deep inside a body node.
    if (currentProtoBody)
      collectIsConnections(el, node, *currentProtoBody);

    // a <Script> carries author <field> declarations and an
    // inline <![CDATA[...]]> source body. Author <field>s are not factory nodes,
    // so they bypass the node-child loop below; capture them into the per-node
    // DynamicFieldStore (so author-field ROUTEs and SAI get/set resolve via
    // effectiveFields) and the CDATA body into Script.sourceCode. An inline
    // ecmascript:/javascript:/vrmlscript: scheme in `url` (read above as an
    // attribute) is left intact so ScriptSystem's url decode still applies.
    if (auto *script = dynamic_cast<x3d::nodes::Script *>(node.get()))
      captureScriptAuthorFields(el, node, *script, scene, currentProtoBody);

    // ComposedShader: an X3DProgrammableShaderObject (ComposedShader,
    // ProgramShader, …) carries author <field> uniform declarations just like
    // Script — capture them into the DynamicFieldStore. Its GLSL lives in child
    // ShaderPart nodes, whose inline <![CDATA[...]]> body (collected into
    // Element.text by XmlLite) is the source. Previously the XML reader captured
    // these only for Script, so ComposedShader reached the runtime sourceless.
    else if (dynamic_cast<x3d::nodes::X3DProgrammableShaderObject *>(node.get()))
      captureAuthorFieldDecls(el, node, scene, currentProtoBody);
    if (auto *part = dynamic_cast<x3d::nodes::ShaderPart *>(node.get())) {
      if (!el.text.empty())
        part->setSourceCode(el.text);
    } else if (auto *program = dynamic_cast<x3d::nodes::ShaderProgram *>(node.get())) {
      // ProgramShader's ShaderProgram children carry the same CDATA body.
      if (!el.text.empty())
        program->setSourceCode(el.text);
    }

    // Recurse children into node fields by containerField.
    build::ChildBatch children(*node);
    for (const auto &childEl : el.children) {
      // Author <field> declarations on a Script are captured above (into the
      // DynamicFieldStore), not routed as node children.
      if (childEl->name == "field")
        continue;
      // <IS> is read by collectIsConnections above, not a child node.
      if (childEl->name == "IS")
        continue;
      if (readNestedStatement(*childEl, scene, currentProtoBody))
        continue;
      // PROTO statements nested inside a node: capture into the scene data
      // model rather than the parent's node fields. A <ProtoInstance> records
      // its placement (this node + the slot it would occupy) so a later
      // expansion pass can splice the expanded primary node back in.
      if (childEl->name == "ProtoInstance" &&
          !(childEl->attr("USE") &&
            scene.resolve(*childEl->attr("USE")))) {
        const std::string slot =
            childEl->attrOr("containerField", "children");
        if (capturingProtoFieldValue_) {
          auto child = readInstanceTemplate(*childEl, scene);
          build::attachChild(*node, slot, child, &scene, &readerWarnings_);
          continue;
        }
        readProtoInstance(*childEl, scene, node, slot, currentProtoBody);
        if (currentProtoBody)
          currentProtoBody->recordChildInstance(
              node, slot, currentProtoBody->nestedInstances.size() - 1);
        else {
          auto &inst = scene.protoInstances.back();
          auto child = std::make_shared<runtime::ProtoInstanceTemplate>(inst);
          inst.placementTemplate = child;
          if (!inst.DEF.empty()) scene.define(inst.DEF, child);
          build::attachChild(*node, slot, child, &scene, &readerWarnings_);
        }
        continue;
      }
      if (childEl->name == "ProtoDeclare") {
        auto decl = readProtoDeclare(*childEl, scene);
        if (currentProtoBody)
          currentProtoBody->recordChildProto(node, decl);
        continue;
      }
      if (childEl->name == "ExternProtoDeclare") {
        auto decl = readExternProtoDeclare(*childEl, scene);
        if (currentProtoBody)
          currentProtoBody->recordChildExternProto(node, decl);
        continue;
      }
      // ProtoInstance/Script/etc. that are not factory-known are skipped.
      auto child = readNode(*childEl, scene, currentProtoBody);
      if (!child)
        continue;
      // The element's explicit containerField wins; absent it, fall back to the
      // CHILD node's own default containerField (e.g. Contour2D ->
      // trimmingContour, Appearance -> appearance) so a no-containerField child
      // routes to its correct slot rather than the parent's first node field.
      std::string slot =
          childEl->attrOr("containerField", child->defaultContainerField());
      // Metadata nodes default to "value", which names a slot only on a
      // MetadataSet; under any other parent the default is "metadata"
      // (containerFieldChoicesMetadata in the X3D schema).
      if (!childEl->attr("containerField") && slot == "value" &&
          !hasNodeSlot(table, slot))
        slot = "metadata";
      // An opaque unknown node goes into the named slot or `children` when
      // the parent has one. Otherwise it is parked in scene.opaqueChildren:
      // attachChild would fall back to the parent's first node field and
      // could displace a real child.
      if (dynamic_cast<const runtime::UnknownNode *>(child.get()) &&
          !hasNodeSlot(table, slot)) {
        scene.opaqueChildren[node.get()].push_back(child);
        continue;
      }
      if (!build::attachChild(*node, slot, child, &scene, &readerWarnings_)) {
        noteEnclosingUse(readerWarnings_, *child);
        continue;
      }
      if (currentProtoBody)
        currentProtoBody->recordChildNode(node, slot, child);
    }
    children.flush();

    return node;
  }

  /// ROUTE, IMPORT and EXPORT may appear among a node's children wherever a
  /// field may (§4.4.8.2, §9.2.5, §9.2.6). They belong to the enclosing scene
  /// or PROTO body, not the node. EXPORT is not allowed in a PROTO body.
  bool readNestedStatement(const xml::Element &el, runtime::Scene &scene,
                           runtime::ProtoBody *body) {
    if (el.name == "ROUTE") {
      auto &routes = body ? body->routes : scene.routes;
      routes.emplace_back(el.attrOr("fromNode", ""), el.attrOr("fromField", ""),
                          el.attrOr("toNode", ""), el.attrOr("toField", ""));
      authoredNames_.recordRoute(routes.back(), el.sourceOffset);
      return true;
    }
    if (el.name == "IMPORT") {
      auto &imports = body ? body->imports : scene.imports;
      authoredNames_.captureImport(
          {el.attrOr("inlineDEF", ""), el.attrOr("importedDEF", ""), el.attrOr("AS", "")},
          el.sourceOffset, imports, readerWarnings_);
      return true;
    }
    if (el.name == "EXPORT") {
      runtime::Export exp;
      exp.localDEF = el.attrOr("localDEF", "");
      exp.as = el.attrOr("AS", "");
      scene.exports.push_back(std::move(exp));
      return true;
    }
    return false;
  }

  static bool hasNodeSlot(const FieldTable &table, const std::string &slot) {
    for (const FieldInfo &f : table)
      if (f.isNode() && f.isWritable() &&
          (f.containerField == slot || f.x3dName == slot))
        return true;
    return false;
  }

  /// Keep an element of unknown type as an opaque UnknownNode: raw attributes,
  /// character data and child nodes, so the XML writers re-emit it unchanged.
  /// Child node elements are read normally, so DEFs inside stay resolvable.
  std::shared_ptr<X3DNode> readUnknownNode(const xml::Element &el,
                                           runtime::Scene &scene,
                                           runtime::ProtoBody *currentProtoBody) {
    auto node = std::make_shared<runtime::UnknownNode>(el.name);
    readerWarnings_.push_back(
        {runtime::ReaderWarning::Kind::UnknownNode,
         "unknown node element <" + el.name +
             "> kept as opaque content (not interpreted; the XML, ClassicVRML and "
             "JSON writers re-emit its attributes and children)", true});
    for (const auto &a : el.attributes) {
      if (a.first == "DEF")
        node->setDEF(a.second);
      else if (a.first == "containerField")
        node->containerField = a.second;
      else
        node->attributes.push_back(a);
    }
    node->text = el.text;
    authoredNames_.recordDef(node->getDEF(), el.sourceOffset, readerWarnings_);
    if (!node->getDEF().empty())
      scene.define(node->getDEF(), node);
    // IS on an unknown node forwards the interface value as opaque content.
    if (currentProtoBody)
      collectIsConnections(el, node, *currentProtoBody);
    // Author <field> declarations live in the author-field store, as on Script.
    captureAuthorFieldDecls(el, node, scene, currentProtoBody);
    OpenNodeScope open(node->getDEF().empty() ? nullptr : node.get());
    for (const auto &childEl : el.children) {
      if (readNestedStatement(*childEl, scene, currentProtoBody))
        continue;
      // Statements that need a typed parent cannot hang off an opaque node.
      if ((childEl->name == "IS" && currentProtoBody) || childEl->name == "field")
        continue; // collected above
      // A declaration is read into the scene; it is written at scene scope.
      if (childEl->name == "ProtoDeclare" && !currentProtoBody) {
        readProtoDeclare(*childEl, scene);
        continue;
      }
      if (childEl->name == "ExternProtoDeclare" && !currentProtoBody) {
        readExternProtoDeclare(*childEl, scene);
        continue;
      }
      // An instance is placed as a child wrapper and expands in place.
      if (childEl->name == "ProtoInstance" && !currentProtoBody &&
          !capturingProtoFieldValue_ &&
          !(childEl->attr("USE") && scene.resolve(*childEl->attr("USE")))) {
        const std::string slot = childEl->attrOr("containerField", "");
        readProtoInstance(*childEl, scene, node, slot, nullptr);
        auto &inst = scene.protoInstances.back();
        auto child = std::make_shared<runtime::ProtoInstanceTemplate>(inst);
        inst.placementTemplate = child;
        if (!inst.DEF.empty()) scene.define(inst.DEF, child);
        node->children.push_back({slot, child});
        continue;
      }
      if (childEl->name == "IS" ||
          childEl->name == "ProtoInstance" || childEl->name == "ProtoDeclare" ||
          childEl->name == "ExternProtoDeclare") {
        readerWarnings_.push_back(
            {runtime::ReaderWarning::Kind::UnknownNode,
             "<" + childEl->name + "> inside unknown node element <" + el.name +
                 "> discarded"});
        continue;
      }
      auto child = readNode(*childEl, scene, currentProtoBody);
      if (!child)
        continue;
      if (isOpenNode(child.get())) {
        noteEnclosingUse(readerWarnings_, *child);
        continue;
      }
      node->children.push_back({childEl->attrOr("containerField", ""), child});
    }
    return node;
  }
  // Script author-field capture.

  /// Capture a <Script> element's author <field name accessType type value>
  /// children into the per-node DynamicFieldStore, and its <![CDATA[...]]> body
  /// (already collected into Element.text by XmlLite) into Script.sourceCode.
  /// Each author decl flows through the neutral AuthorFieldDecl seam: the boxed
  /// default goes into initialValue for initializeOnly/inputOutput (empty for
  /// input/outputOnly, which carry no persistent value), mirroring the store's
  /// own seeding contract. The CDATA body is set as sourceCode only when present
  /// (an empty body leaves the slot untouched so a url-only Script is unchanged).
  /// Capture an element's author <field name accessType type value> children
  /// into the per-node DynamicFieldStore. Shared by every
  /// X3DProgrammableShaderObject (Script, ComposedShader, ProgramShader, …) so
  /// their author-declared uniforms/inputs resolve via effectiveFields.
  void captureAuthorFieldDecls(const xml::Element &el,
                               const std::shared_ptr<X3DNode> &node,
                               runtime::Scene &scene,
                               runtime::ProtoBody *currentProtoBody) {
    std::vector<runtime::AuthorFieldDecl> decls;
    build::ScriptFieldNames names(*node, documentVersion_);
    for (const auto &c : el.children) {
      if (c->name != "field")
        continue;
      runtime::AuthorFieldDecl d;
      d.x3dName = c->attrOr("name", "");
      d.access = accessTypeFromName(c->attrOr("accessType", "inputOutput"));
      if (!names.accept(d.x3dName, d.access, build::InterfaceIdentifierSyntax::XmlNameToken, readerWarnings_) ||
          d.x3dName.empty())
        continue;
      d.type = fieldTypeFromName(c->attrOr("type", "SFString"));
      // Box the default only for fields that hold a persistent value.
      if ((d.access == AccessType::InitializeOnly ||
           d.access == AccessType::InputOutput)) {
        if (d.type == X3DFieldType::SFNode || d.type == X3DFieldType::MFNode) {
          // Node-typed default: the child element(s), USE references included.
          MFNode nodes;
          for (const auto &nc : c->children)
            if (auto n = readNode(*nc, scene, currentProtoBody))
              nodes.push_back(std::move(n));
          if (d.type == X3DFieldType::MFNode)
            d.initialValue = std::move(nodes);
          else
            d.initialValue = SFNode(nodes.empty() ? nullptr : nodes.front());
        } else if (const std::string *v = c->attr("value")) {
          d.initialValue = parseValue(d.type, *v);
        }
      }
      decls.push_back(std::move(d));
    }
    if (!decls.empty())
      scene.authorFields->addAuthorFields(node, decls);
  }

  void captureScriptAuthorFields(const xml::Element &el,
                                 const std::shared_ptr<X3DNode> &node,
                                 x3d::nodes::Script &script, runtime::Scene &scene,
                                 runtime::ProtoBody *currentProtoBody) {
    captureAuthorFieldDecls(el, node, scene, currentProtoBody);

    // CDATA body -> sourceCode, stored verbatim. The XML writer emits
    // sourceCode inside <![CDATA[...]]> with the surrounding indentation outside
    // the brackets (XmlWriter::render), the JSON codec is a faithful
    // split/join, and the ClassicVRML decode keeps leading/trailing whitespace
    // (genuine author bytes). Trimming here made the XML reader the lone lossy,
    // asymmetric site, corrupting round-trips (Script.sourceCode mismatch in the
    // cli-gate). ScriptSystem tolerates leading/trailing whitespace: scriptSource
    // passes sourceCode to the backend as-is and leading/trailing whitespace is
    // benign to ECMAScript, while inline-url scheme stripping happens on the url
    // path (decodeInlineSource), not here. So store the bytes unmodified.
    if (!el.text.empty())
      script.setSourceCode(el.text);
  }

  // PROTO family capture (ProtoDeclare / ExternProtoDeclare / ProtoInstance).
  // These weave into the same node-reading recursion as ordinary elements:
  // body nodes and node-typed defaults/values go through readNode() so there
  // is no parallel node parser. All capture is lenient — a malformed or partial
  // PROTO element captures what it can and skips the rest, never throwing.

  /// <ProtoDeclare name>: interface (<ProtoInterface>) + body (<ProtoBody>).
  std::shared_ptr<runtime::ProtoDeclaration>
  readProtoDeclare(const xml::Element &el, runtime::Scene &scene) {
    struct CaptureScope {
      bool &flag;
      bool previous;
      explicit CaptureScope(bool &f) : flag(f), previous(f) { flag = false; }
      ~CaptureScope() { flag = previous; }
    } capture(capturingProtoFieldValue_);
    auto decl = std::make_shared<runtime::ProtoDeclaration>();
    decl->name = el.attrOr("name", "");
    authoredNames_.recordPrototype(decl->name, "ProtoDeclare", protoWarnings_);
    const build::AuthoredNames::LocalScope localNames(authoredNames_);
    decl->appinfo = el.attrOr("appinfo", "");
    decl->documentation = el.attrOr("documentation", "");
    // Interface defaults and body nodes share this declaration's DEF scope.
    // Only prototype declarations, never outer DEFs, are visible inside it.
    runtime::Scene local;
    local.protoDeclarations = scene.protoDeclarations;
    local.externProtoDeclarations = scene.externProtoDeclarations;
    for (const auto &c : el.children) {
      if (c->name == "ProtoInterface")
        readProtoInterface(*c, local, decl->interface, &decl->body);
      else if (c->name == "ProtoBody")
        readProtoBody(*c, local, decl->body);
    }
    build::checkPrototypeFieldNames(decl->interface, decl->name, "ProtoDeclare",
                                    build::InterfaceIdentifierSyntax::XmlNameToken, readerWarnings_);
    authoredNames_.checkScope(decl->body.imports, {}, readerWarnings_);
    build::rejectProtoExports(local.exports, readerWarnings_);
    decl->authorFields = std::move(local.authorFields);
    decl->authoredScalarFields = std::move(local.authoredScalarFields);
    decl->opaqueChildren = std::move(local.opaqueChildren);
    scene.declareProto(decl);
    return decl;
  }

  /// <ExternProtoDeclare name url>: interface <field>s + split MFString url.
  std::shared_ptr<runtime::ExternProtoDeclaration>
  readExternProtoDeclare(const xml::Element &el, runtime::Scene &scene) {
    auto decl = std::make_shared<runtime::ExternProtoDeclaration>();
    decl->name = el.attrOr("name", "");
    authoredNames_.recordPrototype(decl->name, "ExternProtoDeclare", protoWarnings_);
    decl->appinfo = el.attrOr("appinfo", "");
    decl->documentation = el.attrOr("documentation", "");
    if (const std::string *u = el.attr("url"))
      decl->url = parseMFString(*u);
    // Extern interface <field>s carry no defaults, but reading them through the
    // shared path is harmless (no value attr / node child => no default).
    readInterfaceFields(el, scene, decl->interface);
    build::checkPrototypeFieldNames(decl->interface, decl->name, "ExternProtoDeclare",
                                    build::InterfaceIdentifierSyntax::XmlNameToken, readerWarnings_);
    scene.declareExternProto(decl);
    return decl;
  }

  /// <ProtoInterface>: a sequence of <field name type accessType value/>.
  void readProtoInterface(const xml::Element &el, runtime::Scene &scene,
                          std::vector<runtime::ProtoField> &out,
                          runtime::ProtoBody *body = nullptr) {
    readInterfaceFields(el, scene, out, body);
  }

  /// Read every direct <field> child of `el` into `out` (shared by Proto and
  /// ExternProto). For scalar fields a `value` attribute is boxed via
  /// parseValue(type, value); for SF/MFNode fields any child node elements are
  /// read into nodeDefault.
  void readInterfaceFields(const xml::Element &el, runtime::Scene &scene,
                           std::vector<runtime::ProtoField> &out,
                           runtime::ProtoBody *body = nullptr) {
    for (const auto &c : el.children) {
      if (c->name != "field")
        continue;
      runtime::ProtoField f;
      f.name = c->attrOr("name", "");
      f.appinfo = c->attrOr("appinfo", "");
      f.documentation = c->attrOr("documentation", "");
      f.type = fieldTypeFromName(c->attrOr("type", "SFString"));
      f.access = accessTypeFromName(c->attrOr("accessType", "inputOutput"));
      if (f.type == X3DFieldType::SFNode || f.type == X3DFieldType::MFNode) {
        // Node-typed default: child element(s) are the default node(s).
        for (const auto &nc : c->children) {
          if (nc->name == "ProtoInstance") {
            if (const std::string *use = nc->attr("USE")) {
              if (auto n = scene.resolve(*use)) f.nodeDefault.push_back(n);
            } else {
              f.nodeDefault.push_back(readInstanceTemplate(*nc, scene));
            }
            continue;
          }
          if (auto n = readNode(*nc, scene, body))
            f.nodeDefault.push_back(n);
        }
      } else if (const std::string *v = c->attr("value")) {
        f.value = parseValue(f.type, *v);
      }
      out.push_back(std::move(f));
    }
  }

  /// <ProtoBody>: child nodes, local ROUTEs and IMPORTs, and each body node's
  /// <IS><connect/></IS> mappings stay in the declaration's own scope.
  void readProtoBody(const xml::Element &el, runtime::Scene &local,
                     runtime::ProtoBody &out) {
    for (const auto &c : el.children) {
      if (readNestedStatement(*c, local, &out))
        continue;
      if (c->name == "IS") {
        // A top-level <IS> in the body (no enclosing node) has nothing to bind
        // to; ignore leniently.
        continue;
      }
      if (c->name == "ProtoDeclare") {
        out.recordProto(readProtoDeclare(*c, local));
        continue;
      }
      if (c->name == "ExternProtoDeclare") {
        out.recordExternProto(readExternProtoDeclare(*c, local));
        continue;
      }
      // A body node may itself be a ProtoInstance; record it on the body (out)
      // with no parent so it is retained (Case B/C in the engine).
      if (c->name == "ProtoInstance" &&
          !(c->attr("USE") && local.resolve(*c->attr("USE")))) {
        readProtoInstance(*c, local, nullptr, "", &out);
        out.recordInstance(out.nestedInstances.size() - 1);
        continue;
      }
      auto node = readNode(*c, local, &out);
      if (!node)
        continue;
      out.nodes.push_back(node);
      out.recordNode(node);
      // IS collection is handled inside readNode (threaded via currentProtoBody)
      // so it applies at every depth, not just to this top body node.
    }
  }

  /// Record <IS><connect nodeField='X' protoField='Y'/></IS> children of a body
  /// node element as IsConnection{node, X, Y}.
  void collectIsConnections(const xml::Element &nodeEl,
                            const std::shared_ptr<X3DNode> &node,
                            runtime::ProtoBody &out) {
    for (const auto &c : nodeEl.children) {
      if (c->name != "IS")
        continue;
      for (const auto &conn : c->children) {
        if (conn->name != "connect")
          continue;
        runtime::IsConnection ic;
        ic.node = node;
        ic.nodeField = conn->attrOr("nodeField", "");
        ic.protoField = conn->attrOr("protoField", "");
        out.isConnections.push_back(std::move(ic));
      }
    }
  }

  /// <ProtoInstance name DEF USE containerField> with <fieldValue> children.
  /// `parent` is the node this element is nested under (null at Scene root);
  /// `parentSlot` is the containerField slot it would occupy on that parent.
  void readProtoInstance(const xml::Element &el, runtime::Scene &scene,
                         const std::shared_ptr<X3DNode> &parent,
                         const std::string &parentSlot,
                         runtime::ProtoBody *body = nullptr) {
    runtime::ProtoInstance inst;
    inst.name = el.attrOr("name", "");
    inst.DEF = el.attrOr("DEF", "");
    inst.USE = el.attrOr("USE", "");
    if (inst.USE.empty()) authoredNames_.recordDef(inst.DEF, el.sourceOffset, readerWarnings_);
    inst.containerField = el.attrOr("containerField", "children");
    if (parent)
      inst.parent = parent;
    inst.parentField = parentSlot.empty() ? inst.containerField : parentSlot;
    build::bindAuthoredProto(inst, scene, protoWarnings_);

    struct CaptureScope {
      bool &flag;
      bool previous;
      explicit CaptureScope(bool &f) : flag(f), previous(f) { flag = true; }
      ~CaptureScope() { flag = previous; }
    } capture(capturingProtoFieldValue_);
    for (const auto &c : el.children) {
      if (c->name == "IS") {
        for (const auto &conn : c->children) {
          if (conn->name != "connect")
            continue;
          runtime::ProtoInstanceIsConnection ic;
          ic.nodeField = conn->attrOr("nodeField", "");
          ic.protoField = conn->attrOr("protoField", "");
          inst.isConnections.push_back(std::move(ic));
        }
        continue;
      }
      if (c->name != "fieldValue")
        continue;
      runtime::ProtoFieldValue fv;
      fv.name = c->attrOr("name", "");
      // Node-typed override: child node element(s).
      bool hasNodeChild = false;
      const runtime::ProtoField *decl = inst.interfaceField(fv.name);
      bool nodeTyped = decl && (decl->type == X3DFieldType::SFNode ||
                                decl->type == X3DFieldType::MFNode);
      if (nodeTyped || (!c->attr("value") && !c->children.empty())) {
        for (const auto &nc : c->children) {
          std::shared_ptr<X3DNode> n;
          if (nc->name == "ProtoInstance" && !nc->attr("USE"))
            n = readInstanceTemplate(*nc, scene);
          else
            n = readNode(*nc, scene);
          if (n) {
            pushNodeValue(fv.nodeValue, std::move(n), readerWarnings_);
            hasNodeChild = true;
          }
        }
      }
      if (!hasNodeChild) {
        if (const std::string *v = c->attr("value")) {
          // <fieldValue> carries no declared type. If the declaration is known,
          // box the value with the interface field's type; otherwise store the
          // raw string (boxed as SFString) for round trips.
          if (decl) {
            noteValueSyntax(inst.name, fv.name, decl->type, *v);
            fv.value = parseValue(decl->type, *v);
          }
          else
            fv.value = std::any(*v);
        }
      }
      inst.fieldValues.push_back(std::move(fv));
    }
    if (body)
      body->nestedInstances.push_back(std::move(inst));
    else
      scene.protoInstances.push_back(std::move(inst));
  }

  std::shared_ptr<X3DNode> readInstanceTemplate(const xml::Element &el,
                                                 runtime::Scene &scene) {
    readProtoInstance(el, scene, nullptr, "");
    auto inst = std::move(scene.protoInstances.back());
    scene.protoInstances.pop_back();
    auto node = std::make_shared<runtime::ProtoInstanceTemplate>(std::move(inst));
    if (!node->getDEF().empty()) scene.define(node->getDEF(), node);
    return node;
  }

  static const FieldInfo *findField(const FieldTable &table,
                                    const std::string &name) {
    for (const FieldInfo &f : table) {
      if (f.x3dName == name)
        return &f;
    }
    return nullptr;
  }
};

} // namespace x3d::codec

#endif // X3D_XML_READER_HPP
