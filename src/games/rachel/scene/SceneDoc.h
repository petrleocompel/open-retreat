#pragma once

// The `.sxm` scene and `.rxm` atlas files of Rachel's Retreat as plain data (docs/design/rachel.md section 3,
// port/GAP-M2.md section 7). Nothing here draws or runs scripts: Scene builds the runtime from these.

#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "gfx/Types.h"

namespace choco::games::rachel {

// Attributes of an element, as written (names and values verbatim).
class Attrs {
 public:
  void set(std::string key, std::string value) { map_[std::move(key)] = std::move(value); }
  bool has(std::string_view key) const { return map_.find(std::string(key)) != map_.end(); }
  // The value, or `def` when the attribute is absent.
  const std::string& get(std::string_view key, const std::string& def = empty()) const;
  double number(std::string_view key, double def) const;
  // "x,y" with optional spaces; `def` when absent or unreadable.
  gfx::PointF point(std::string_view key, gfx::PointF def) const;
  const std::map<std::string, std::string>& all() const { return map_; }

 private:
  static const std::string& empty();
  std::map<std::string, std::string> map_;
};

// "1.0, 0.5" -> {1, 0.5}: the numbers of a list separated by commas or whitespace (some shipped keys mix both; unreadable
// items are skipped).
std::vector<double> parseNumbers(std::string_view text);

// <set type object .../>: the target object, the search scope and every other attribute (st, f, v, a, p, ...).
struct SetDoc {
  int type = -1;  // -1: no type attribute
  std::string object;
  Attrs attrs;  // without type and object
};

// <animator type ... />
struct AnimatorDoc {
  std::string type;
  Attrs attrs;  // without type
};

// <st id ...>: the attributes a state applies on entry (v a ht f p t ...), its chain (sn, sc) and its actions.
struct StateDoc {
  std::string id;
  Attrs attrs;  // without id
  std::vector<AnimatorDoc> animators;
  std::vector<SetDoc> inSets, outSets;
  std::string inScript, outScript, inWindowScript, outWindowScript;
};

// <on_mouse_in|out|down|up>: an optional <watch t/> gate, scene-local script, main-state window script and sets.
struct MouseHandlerDoc {
  bool present = false;
  int watchT = -1;  // the state attribute t the object must have for the handler to run; -1: no gate
  std::string script, windowScript;
  std::vector<SetDoc> sets;
};

struct ObjectDoc {
  std::string type, id;  // type "" when the element has none (a TImageObject)
  Attrs attrs;           // without type and id
  std::vector<StateDoc> states;
  MouseHandlerDoc mouseIn, mouseOut, mouseDown, mouseUp;
  std::vector<ObjectDoc> children;
  const StateDoc* state(std::string_view id) const;
};

struct SceneDoc {
  std::string id;
  std::vector<std::string> resources;  // the .rxm paths, in file order
  std::vector<ObjectDoc> objects;
  // <states_table><states id="housewife">…</states></states_table>: archetype packs for TBody (R12).
  std::map<std::string, std::vector<StateDoc>> stateTables;
  // False (with `error` set) when the text is not well-formed XML or its root is not <scene>.
  static bool parse(std::string_view text, SceneDoc& out, std::string& error);
};

}  // namespace choco::games::rachel
