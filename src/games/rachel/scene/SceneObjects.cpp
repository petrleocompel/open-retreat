#include "games/rachel/scene/SceneObjects.h"

#include <algorithm>

#include "games/rachel/scene/Scene.h"
#include "gfx/TextureCache.h"
#include "gfx/text/TextLayout.h"

namespace choco::games::rachel {

namespace {
// The alpha a mask pixel needs for a hit (I: the original's threshold is not known; buttons are opaque where clicked).
constexpr int kHitAlpha = 16;
}  // namespace

int textFlagsFromTal(const std::string& tal) {
  namespace t = gfx::text;
  int flags = 0;
  if (!tal.empty()) flags += tal[0] == 'c' ? t::kHAlignCenter : tal[0] == 'r' ? t::kHAlignRight : t::kHAlignLeft;
  if (tal.size() > 1) flags += tal[1] == 'c' ? t::kVAlignCenter : tal[1] == 'b' ? t::kVAlignBottom : t::kVAlignTop;
  return flags;
}

SceneObject::SceneObject(const ObjectDoc& doc, SceneObject* parent) : doc_(&doc), parent_(parent) {}
SceneObject::~SceneObject() = default;

void SceneObject::invalidateText() { layout.reset(); }

const std::string& SceneObject::stateId() const {
  static const std::string none;
  return state ? state->id : none;
}

void SceneObject::replaceStates(std::vector<StateDoc> states) {
  ownedStates_ = std::move(states);
  state = nullptr;
  animators.clear();
}

const StateDoc* SceneObject::findState(std::string_view id) const {
  const std::vector<StateDoc>& list = ownedStates_.empty() ? doc_->states : ownedStates_;
  for (const StateDoc& s : list)
    if (s.id == id) return &s;
  return nullptr;
}

bool SceneObject::effectivelyVisible() const {
  for (const SceneObject* o = this; o; o = o->parent_)
    if (!o->visible || o->alpha <= 0) return false;
  return true;
}

float SceneObject::effectiveAlpha() const {
  float a = 1;
  for (const SceneObject* o = this; o; o = o->parent_) a *= o->alpha;
  return a;
}

gfx::PointF SceneObject::scenePos() const {
  gfx::PointF p = pos;
  for (const SceneObject* o = parent_; o; o = o->parent_) p = {p.x + o->pos.x, p.y + o->pos.y};
  return p;
}

// ---- drawing and hit testing per kind (Scene members) ----

std::shared_ptr<gfx::Texture> Scene::pageTexture(int page) const {
  if (page < 0 || static_cast<std::size_t>(page) >= atlas_.pages().size() || !textures_) return nullptr;
  if (pages_.size() < atlas_.pages().size()) {
    pages_.resize(atlas_.pages().size());
    pageTried_.resize(atlas_.pages().size(), false);
  }
  const auto i = static_cast<std::size_t>(page);
  if (!pageTried_[i]) {
    pageTried_[i] = true;
    pages_[i] = textures_->load(atlas_.pages()[i].file);
  }
  return pages_[i];
}

std::shared_ptr<gfx::Texture> Scene::looseTexture(const std::string& name) const {
  if (!textures_ || name.empty()) return nullptr;
  auto it = loose_.find(name);
  if (it == loose_.end()) it = loose_.emplace(name, textures_->load(name)).first;
  return it->second;
}

const std::string& Scene::logoImage(const SceneObject& obj) const {
  const LogoDoc& l = obj.logo;
  const std::string& name = obj.logoState == 2 ? l.down : obj.logoState == 1 ? l.over : l.normal;
  return name.empty() ? l.normal : name;
}

bool Scene::drawFrame(gfx::Renderer& r, std::string_view frame, gfx::PointF pos, float alpha, bool hflip) const {
  const AtlasImage* img = frame.empty() ? nullptr : atlas_.image(frame);
  if (!img || img->w <= 0 || img->h <= 0 || alpha <= 0) return false;
  const std::shared_ptr<gfx::Texture> tex = pageTexture(img->page);
  if (!tex) return false;
  const auto w = static_cast<float>(img->w), h = static_cast<float>(img->h);
  const auto px = static_cast<float>(img->px), py = static_cast<float>(img->py);
  // Flipping swaps the texels inside the destination, so the pivot pixel lands on the other side unless the
  // rectangle is shifted to meet it.
  const float left = hflip ? pos.x - (w - px) : pos.x - px;
  const gfx::RectF src{static_cast<float>(img->x), static_cast<float>(img->y), w, h};
  const gfx::RectF dst{left, pos.y - py, w, h};
  r.drawTexture(*tex, src, dst, {1, 1, 1, alpha}, gfx::Blend::Normal, 0, {hflip ? w - px : px, py}, hflip, false);
  return true;
}

void Scene::drawImage(gfx::Renderer& r, const SceneObject& obj, gfx::PointF pos, float alpha) const {
  const AtlasImage* img = obj.frame.empty() ? nullptr : atlas_.image(obj.frame);
  if (!img || img->w <= 0 || img->h <= 0) return;
  const std::shared_ptr<gfx::Texture> tex = pageTexture(img->page);
  if (!tex) return;
  float from = 0, to = 1;
  if (obj.hasWindowRect) {
    from = std::clamp(obj.windowRect.x, 0.0f, 1.0f);
    to = std::clamp(obj.windowRect.y, from, 1.0f);
    if (to <= from) return;
  }
  const float sx = obj.scale.x, sy = obj.scale.y;
  const float w = static_cast<float>(img->w), h = static_cast<float>(img->h);
  const float px = static_cast<float>(img->px), py = static_cast<float>(img->py);
  const gfx::RectF src{static_cast<float>(img->x) + from * w, static_cast<float>(img->y), (to - from) * w, h};
  // wm / hflip mirrors inside the destination and keeps the pivot on `pos`, matching drawFrame.
  const float left = obj.hflip ? pos.x - (w - px) * sx + from * w * sx : pos.x - px * sx + from * w * sx;
  const gfx::RectF dst{left, pos.y - py * sy, src.w * sx, src.h * sy};
  const gfx::PointF pivot{obj.hflip ? (w - px - from * w) * sx : (px - from * w) * sx, py * sy};
  r.drawTexture(*tex, src, dst, {1, 1, 1, alpha}, gfx::Blend::Normal, obj.rotation, pivot, obj.hflip, false);
}

void Scene::drawText(gfx::Renderer& r, const SceneObject& obj, gfx::PointF pos, float alpha) const {
  if (obj.text.empty() || !text_) return;
  const int w = static_cast<int>(obj.boxSize.x), h = static_cast<int>(obj.boxSize.y);
  if (w <= 0 || h <= 0) return;
  if (!obj.layout) {
    gfx::text::TextStyle style;
    style.fonts = &text_->fonts;
    style.font = text_->fonts.get(obj.font.empty() ? std::string("__DEFAULT") : obj.font);
    style.size = obj.fontSize;
    style.color = obj.textColor;
    style.flags = obj.textFlags;
    obj.layout = std::make_unique<gfx::text::TextLayout>(gfx::text::TextLayout::build(obj.text, style, w, h));
  }
  obj.layout->draw(r, text_->atlas, {pos.x - obj.boxPivot.x, pos.y - obj.boxPivot.y}, alpha);
}

void Scene::drawLogo(gfx::Renderer& r, const SceneObject& obj, gfx::PointF pos, float alpha) const {
  if (obj.logo.normal.empty()) return;
  const std::shared_ptr<gfx::Texture> tex = looseTexture("logo/" + logoImage(obj));
  if (!tex) return;
  const auto w = static_cast<float>(tex->width()), h = static_cast<float>(tex->height());
  r.drawTexture(*tex, {}, {pos.x - w / 2, pos.y - h / 2, w, h}, {1, 1, 1, alpha}, gfx::Blend::Normal);
}

bool Scene::hits(const SceneObject& obj, float x, float y) const {
  if (!obj.hitTest || !obj.effectivelyVisible()) return false;
  const gfx::PointF p = obj.scenePos();
  switch (obj.kind) {
    case ObjectKind::Text: {
      const float left = p.x - obj.boxPivot.x, top = p.y - obj.boxPivot.y;
      return x >= left && y >= top && x < left + obj.boxSize.x && y < top + obj.boxSize.y;
    }
    case ObjectKind::ButtonLogo: {
      if (obj.logo.normal.empty()) return false;
      const std::shared_ptr<gfx::Texture> tex = looseTexture("logo/" + logoImage(obj));
      if (!tex) return false;
      const float w = static_cast<float>(tex->width()), h = static_cast<float>(tex->height());
      const float lx = x - (p.x - w / 2), ly = y - (p.y - h / 2);
      if (lx < 0 || ly < 0 || lx >= w || ly >= h) return false;
      const gfx::AlphaMask* mask = textures_->alphaOf(*tex);
      return !mask || mask->alphaAt(static_cast<int>(lx), static_cast<int>(ly)) >= kHitAlpha;
    }
    case ObjectKind::Image: break;
  }
  const AtlasImage* img = obj.frame.empty() ? nullptr : atlas_.image(obj.frame);
  if (!img || obj.scale.x <= 0 || obj.scale.y <= 0) return false;
  const float lx = (x - p.x) / obj.scale.x + static_cast<float>(img->px);
  const float ly = (y - p.y) / obj.scale.y + static_cast<float>(img->py);
  if (lx < 0 || ly < 0 || lx >= static_cast<float>(img->w) || ly >= static_cast<float>(img->h)) return false;
  const std::shared_ptr<gfx::Texture> tex = pageTexture(img->page);
  const gfx::AlphaMask* mask = tex ? textures_->alphaOf(*tex) : nullptr;
  return !mask || mask->alphaAt(img->x + static_cast<int>(lx), img->y + static_cast<int>(ly)) >= kHitAlpha;
}

}  // namespace choco::games::rachel
