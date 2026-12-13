#pragma once

// The runtime objects of a scene (port/GAP-M2.md section 7): the M2 kinds TImageObject, TTextObject and TButtonLogo, and a
// TImageObject stand-in for every other class. Positions are relative to the parent's position; alpha and visibility
// multiply down the tree; an image is drawn with its pivot (the atlas px, py) on the object's position.

#include <memory>
#include <string>
#include <vector>

#include "games/rachel/scene/Animators.h"
#include "games/rachel/scene/SceneDoc.h"
#include "gfx/Types.h"

namespace choco::gfx::text {
class TextLayout;
}

namespace choco::games::rachel {

enum class ObjectKind { Image, Text, ButtonLogo };

// One <logo> of logo/logo.xml: the three loose images (logo/<name>), the link and the image centre.
struct LogoDoc {
  std::string normal, over, down, url;
  gfx::PointF position;
};

// tal="cc" -> gfx::text flags: the first letter is horizontal (l, c, r), the second vertical (t, c, b).
int textFlagsFromTal(const std::string& tal);

class SceneObject {
 public:
  SceneObject(const ObjectDoc& doc, SceneObject* parent);
  ~SceneObject();
  SceneObject(const SceneObject&) = delete;
  SceneObject& operator=(const SceneObject&) = delete;

  const ObjectDoc& doc() const { return *doc_; }
  const std::string& id() const { return doc_->id; }
  const std::string& type() const { return doc_->type; }
  SceneObject* parent() const { return parent_; }
  std::vector<std::unique_ptr<SceneObject>>& children() { return children_; }
  const std::vector<std::unique_ptr<SceneObject>>& children() const { return children_; }
  ObjectKind kind = ObjectKind::Image;
  // The class drawn as a TImageObject because the engine has no class for it.
  bool standIn = false;

  // ---- the look: object attributes, then whatever states, sets and animators write ----
  gfx::PointF pos;           // p, relative to the parent's position (TRelativePosAnimator moves it from where it started)
  gfx::PointF scale{1, 1};   // s
  float rotation = 0;        // r, degrees
  std::string frame;         // f: the atlas image
  bool visible = true;       // v
  float alpha = 1;           // a
  bool hitTest = false;      // ht
  bool hflip = false;        // wm on walk states: mirror the atlas frame horizontally
  int t = 0;                 // t: 1 on a button's pressed state; <watch t/> reads it
  // wr="from,to": only that horizontal fraction of the image is drawn (the loader bar). U: the attribute's exact meaning.
  bool hasWindowRect = false;
  gfx::PointF windowRect{0, 1};

  // ---- TTextObject ----
  std::string text;          // resolved through the string table when the txt is a key
  gfx::PointF boxSize{256, 32}, boxPivot;  // sz, pv
  int textFlags = 0;
  std::string font;          // fn
  float fontSize = 16;       // fs
  gfx::ColorF textColor{1, 1, 1, 1};  // fc
  void invalidateText();
  // The cached layout (built by the drawing code).
  mutable std::unique_ptr<gfx::text::TextLayout> layout;

  // ---- TButtonLogo ----
  LogoDoc logo;
  int logoState = 0;  // 0 normal, 1 over, 2 down

  // ---- the state machine ----
  const StateDoc* state = nullptr;
  std::vector<std::unique_ptr<Animator>> animators;
  const std::string& stateId() const;
  // Runtime state list (R12 TBody archetype packs). When non-empty, setState looks here instead of doc().states.
  void replaceStates(std::vector<StateDoc> states);
  const StateDoc* findState(std::string_view id) const;
  bool hasOwnedStates() const { return !ownedStates_.empty(); }

  // Visible and drawn with some opacity, itself and every ancestor.
  bool effectivelyVisible() const;
  float effectiveAlpha() const;
  // The position on the scene: the parent's position plus pos.
  gfx::PointF scenePos() const;

 private:
  const ObjectDoc* doc_;
  SceneObject* parent_;
  std::vector<std::unique_ptr<SceneObject>> children_;
  std::vector<StateDoc> ownedStates_;
};

}  // namespace choco::games::rachel
