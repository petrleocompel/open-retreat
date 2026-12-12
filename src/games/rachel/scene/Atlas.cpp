#include "games/rachel/scene/Atlas.h"

#include <cstring>

#include "assets/Xml.h"
#include "games/rachel/scene/SceneDoc.h"

namespace choco::games::rachel {

namespace {

Attrs attrsOf(const pugi::xml_node& n) {
  Attrs a;
  for (pugi::xml_attribute at = n.first_attribute(); at; at = at.next_attribute()) a.set(at.name(), at.value());
  return a;
}

// The attributes of the tag that starts at `open` (just after the tag name): name="value" pairs up to the closing '>'.
Attrs scanAttrs(std::string_view text, std::size_t open) {
  Attrs a;
  std::size_t i = open;
  while (i < text.size() && text[i] != '>') {
    while (i < text.size() && (text[i] == ' ' || text[i] == '\t' || text[i] == '\r' || text[i] == '\n' || text[i] == '/'))
      ++i;
    const std::size_t nameStart = i;
    while (i < text.size() && text[i] != '=' && text[i] != '>' && text[i] != ' ' && text[i] != '/') ++i;
    if (i >= text.size() || text[i] != '=') {
      if (i < text.size() && text[i] != '>') ++i;
      continue;
    }
    const std::string name(text.substr(nameStart, i - nameStart));
    ++i;
    if (i >= text.size() || (text[i] != '"' && text[i] != '\'')) continue;
    const char quote = text[i++];
    const std::size_t valueEnd = text.find(quote, i);
    if (valueEnd == std::string_view::npos) break;
    a.set(name, std::string(text.substr(i, valueEnd - i)));
    i = valueEnd + 1;
  }
  return a;
}

}  // namespace

void Atlas::addTexture(const Attrs& a) {
  AtlasPage p;
  p.id = a.get("id");
  p.file = a.get("file");
  p.w = static_cast<int>(a.number("w", 0));
  p.h = static_cast<int>(a.number("h", 0));
  pages_.push_back(std::move(p));
}

void Atlas::addImage(const Attrs& a) {
  AtlasImage img;
  img.id = a.get("id");
  const std::string& texture = a.get("texture");
  for (std::size_t i = pages_.size(); i-- > 0;)
    if (pages_[i].id == texture) {
      img.page = static_cast<int>(i);
      break;
    }
  img.x = static_cast<int>(a.number("x", 0));
  img.y = static_cast<int>(a.number("y", 0));
  img.w = static_cast<int>(a.number("w", 0));
  img.h = static_cast<int>(a.number("h", 0));
  img.px = static_cast<int>(a.number("px", 0));
  img.py = static_cast<int>(a.number("py", 0));
  images_[img.id] = std::move(img);
}

bool Atlas::parse(std::string_view text, std::string& error) {
  pages_.clear();
  images_.clear();
  scanned_ = false;
  assets::Xml xml;
  if (xml.parse(text) && std::strcmp(xml.root().name(), "resources") == 0) {
    for (pugi::xml_node t = xml.root().child("textures").child("texture"); t; t = t.next_sibling("texture"))
      addTexture(attrsOf(t));
    for (pugi::xml_node i = xml.root().child("images").child("image"); i; i = i.next_sibling("image")) addImage(attrsOf(i));
    return true;
  }
  if (text.find("<resources") == std::string_view::npos) {
    error = xml.ok() ? std::string("root element is not <resources>") : xml.error();
    return false;
  }
  // The malformed files: every <texture> first (images name their page by id), then every <image>.
  scanned_ = true;
  for (const char* tag : {"<texture ", "<image "}) {
    const std::size_t len = std::strlen(tag);
    for (std::size_t at = text.find(tag); at != std::string_view::npos; at = text.find(tag, at + len)) {
      const Attrs a = scanAttrs(text, at + len);
      if (tag[1] == 't') addTexture(a);
      else addImage(a);
    }
  }
  return true;
}

void Atlas::merge(const Atlas& other) {
  const int base = static_cast<int>(pages_.size());
  pages_.insert(pages_.end(), other.pages_.begin(), other.pages_.end());
  for (const auto& [id, img] : other.images_) {
    AtlasImage copy = img;
    if (copy.page >= 0) copy.page += base;
    images_[id] = std::move(copy);
  }
}

const AtlasImage* Atlas::image(std::string_view id) const {
  auto it = images_.find(id);
  return it == images_.end() ? nullptr : &it->second;
}

}  // namespace choco::games::rachel
