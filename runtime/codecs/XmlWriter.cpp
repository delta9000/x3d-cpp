#include "XmlWriter.hpp"

#include "FieldValueIO.hpp"
#include "VersionHeader.hpp"
#include "X3DRuntime.hpp"
#include "XmlGraphBuilder.hpp"
#include "XmlLite.hpp"

#include <algorithm>
#include <stdexcept>

namespace x3d::codec {

std::string XmlWriter::writeDocument(const runtime::X3DDocument &doc) {
  XmlGraphBuilder graph({.formatValue = formatValue,
                         .authoredChildOrder = true,
                         .sortAttributes = false,
                         .options = options_,
                         .version = doc.version});
  auto root = std::make_unique<xml::Element>();
  root->name = "X3D";
  root->setAttr("profile", doc.profileToken());
  root->setAttr("version", headerVersion(doc.version));

  // <head>
  if (!doc.head.empty()) {
    xml::Element *head = root->addChild("head");
    for (const auto &c : doc.head.components) {
      xml::Element *e = head->addChild("component");
      e->setAttr("name", c.name);
      e->setAttr("level", std::to_string(c.level));
    }
    for (const auto &u : doc.head.units) {
      xml::Element *e = head->addChild("unit");
      e->setAttr("category", u.category);
      e->setAttr("name", u.name);
      e->setAttr("conversionFactor", fmtDouble(u.conversionFactor));
    }
    for (const auto &m : doc.head.meta) {
      xml::Element *e = head->addChild("meta");
      e->setAttr("name", m.name);
      e->setAttr("content", m.content);
      if (!m.dir.empty())
        e->setAttr("dir", m.dir);
      if (!m.httpEquiv.empty())
        e->setAttr("http-equiv", m.httpEquiv);
      if (!m.lang.empty())
        e->setAttr("lang", m.lang);
      if (!m.scheme.empty())
        e->setAttr("scheme", m.scheme);
    }
  }

  // <Scene>
  xml::Element *scene = root->addChild("Scene");
  graph.writeSceneInto(scene, doc.scene, &doc.head.units);

  std::string out = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n";
  graph.orderAttributes(*root);
  render(*root, out, 0);
  return out;
}

std::string XmlWriter::writeScene(const runtime::Scene &scene) {
  XmlGraphBuilder graph({.formatValue = formatValue,
                         .authoredChildOrder = true,
                         .sortAttributes = false,
                         .options = options_});
  auto el = std::make_unique<xml::Element>();
  el->name = "Scene";
  graph.writeSceneInto(el.get(), scene);
  std::string out;
  graph.orderAttributes(*el);
  render(*el, out, 0);
  return out;
}

std::string
XmlWriter::writeNode(const std::shared_ptr<X3DNode> &node,
                     const runtime::DynamicFieldStore *authorFields,
                     LiveInstances instances) {
  XmlGraphBuilder graph({.formatValue = formatValue,
                         .authoredChildOrder = true,
                         .sortAttributes = false,
                         .options = options_},
                        authorFields, std::move(instances));
  auto el = graph.writeNodeElement(node, "");
  std::string out;
  if (el) {
    graph.orderAttributes(*el);
    render(*el, out, 0);
  }
  return out;
}

void XmlWriter::indent(std::string &out, int depth) {
  out.append(2 * depth, ' ');
}

void XmlWriter::render(const xml::Element &el, std::string &out, int depth) {
  indent(out, depth);
  // An unknown node keeps its authored element and attribute names; one that
  // is not an XML Name cannot be written without changing the document.
  if (!xml::isName(el.name))
    throw std::runtime_error("XML writer: invalid element name '" + el.name + "'");
  out += '<';
  out += el.name;
  for (const auto &[name, value] : el.attributes) {
    if (!xml::isName(name))
      throw std::runtime_error("XML writer: invalid attribute name '" + name + "'");
    out += ' ';
    out += name;
    out += "=\"";
    // Printable ASCII without XML metacharacters can be copied as a block.
    // Other values use the shared UTF-8 and attribute escaping rules.
    const bool needsEscape = std::any_of(value.begin(), value.end(), [](unsigned char c) {
      return c < ' ' || c >= 0x7f || c == '&' || c == '<' || c == '>' ||
             c == '"' || c == '\'';
    });
    if (needsEscape)
      out += xml::escape(value);
    else
      out += value;
    out += '"';
  }
  if (el.children.empty() && el.text.empty()) {
    out += "/>\n";
    return;
  }
  out += ">\n";
  for (const auto &c : el.children)
    render(*c, out, depth + 1);
  // Character content (e.g. a Script's inline source) is emitted as a CDATA
  // section so special characters need no escaping and the reader recovers it
  // verbatim from Element.text. Empty text is skipped above.
  if (!el.text.empty()) {
    indent(out, depth + 1);
    out += "<![CDATA[";
    out += xml::cdataEscape(el.text);
    out += "]]>\n";
  }
  indent(out, depth);
  out += "</";
  out += el.name;
  out += ">\n";
}

} // namespace x3d::codec
