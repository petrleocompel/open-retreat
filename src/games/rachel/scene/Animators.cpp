#include "games/rachel/scene/Animators.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "games/rachel/scene/SceneDoc.h"
#include "games/rachel/scene/SceneObjects.h"

namespace choco::games::rachel {

namespace {

// Keys of `arity` numbers each, one segment of `delay` ms between neighbours (U: whether `delay` is per segment or the whole
// run for three or more keys; the M2 scenes only use two). A single key holds for `delay` ms.
class KeyedAnimator : public Animator {
 public:
  enum class Target { Alpha, RelativePos, Position, Scale, Rotation };

  KeyedAnimator(std::string type, double startMs, const Attrs& a, Target target, int arity)
      : Animator(std::move(type), startMs), target_(target), arity_(arity) {
    delay_ = std::max(0.0, a.number("delay", 0));
    loop_ = a.number("loop", 0) != 0;
    const std::vector<double> v = parseNumbers(a.get("key"));
    for (std::size_t i = 0; i + static_cast<std::size_t>(arity) <= v.size(); i += static_cast<std::size_t>(arity))
      keys_.push_back({v[i], arity == 2 ? v[i + 1] : 0.0});
    if (keys_.empty()) keys_.push_back({target == Target::Alpha || target == Target::Scale ? 1.0 : 0.0, 1.0});
  }

  bool apply(SceneObject& obj, double nowMs) override {
    if (!based_) {
      base_ = obj.pos;
      based_ = true;
    }
    const std::size_t segments = keys_.size() > 1 ? keys_.size() - 1 : 1;
    const double total = delay_ * static_cast<double>(segments);
    double t = elapsed(nowMs);
    bool finished = false;
    if (total <= 0) {
      t = 0;
      finished = !loop_;
    } else if (loop_) {
      t = std::fmod(std::max(0.0, t), total);
    } else if (t >= total) {
      t = total;
      finished = true;
    }
    Key k = keys_.back();
    if (keys_.size() > 1 && !finished && total > 0) {
      const std::size_t seg = std::min(segments - 1, static_cast<std::size_t>(std::max(0.0, t) / delay_));
      const double u = std::clamp((t - static_cast<double>(seg) * delay_) / delay_, 0.0, 1.0);
      k = {keys_[seg].a + (keys_[seg + 1].a - keys_[seg].a) * u, keys_[seg].b + (keys_[seg + 1].b - keys_[seg].b) * u};
    } else if (keys_.size() == 1) {
      k = keys_.front();
    }
    const auto fa = static_cast<float>(k.a), fb = static_cast<float>(k.b);
    switch (target_) {
      case Target::Alpha: obj.alpha = fa; break;
      case Target::RelativePos: obj.pos = {base_.x + fa, base_.y + fb}; break;
      case Target::Position: obj.pos = {fa, fb}; break;
      case Target::Scale: obj.scale = {fa, arity_ == 2 ? fb : fa}; break;
      case Target::Rotation: obj.rotation = fa; break;
    }
    return finished;
  }

 private:
  struct Key {
    double a, b;
  };
  Target target_;
  int arity_;
  double delay_ = 0;
  bool loop_ = false;
  std::vector<Key> keys_;
  gfx::PointF base_;
  bool based_ = false;
};

class FrameAnimator : public Animator {
 public:
  FrameAnimator(std::string type, double startMs, const Attrs& a) : Animator(std::move(type), startMs) {
    delay_ = std::max(0.0, a.number("delay", 0));
    loop_ = a.number("loop", 0) != 0;
    frames_ = frameNames(a.get("sf"), a.get("keys"), static_cast<int>(a.number("cf", 0)),
                         static_cast<int>(a.number("rcf", 0)));
  }

  bool apply(SceneObject& obj, double nowMs) override {
    if (frames_.empty()) return true;
    const auto n = static_cast<double>(frames_.size());
    const double t = std::max(0.0, elapsed(nowMs));
    std::size_t index = 0;
    bool finished = false;
    if (delay_ > 0) {
      const double step = std::floor(t / delay_);
      if (loop_) {
        index = static_cast<std::size_t>(std::fmod(step, n));
      } else {
        finished = step >= n;
        index = static_cast<std::size_t>(std::min(step, n - 1));
      }
    } else {
      index = frames_.size() - 1;
      finished = !loop_;
    }
    obj.frame = frames_[index];
    return finished;
  }

 private:
  double delay_ = 0;
  bool loop_ = false;
  std::vector<std::string> frames_;
};

// A class the engine does not animate yet: it ends after `delay` (never when it loops), so a state chain waiting on it moves.
class TimedAnimator : public Animator {
 public:
  TimedAnimator(std::string type, double startMs, const Attrs& a) : Animator(std::move(type), startMs) {
    delay_ = std::max(0.0, a.number("delay", 0));
    loop_ = a.number("loop", 0) != 0;
  }
  bool apply(SceneObject&, double nowMs) override { return !loop_ && elapsed(nowMs) >= delay_; }

 private:
  double delay_ = 0;
  bool loop_ = false;
};

}  // namespace

std::vector<std::string> frameNames(const std::string& sf, const std::string& keys, int cf, int rcf) {
  std::size_t digits = sf.size();
  while (digits > 0 && std::isdigit(static_cast<unsigned char>(sf[digits - 1]))) --digits;
  const std::string prefix = sf.substr(0, digits);
  const std::string number = sf.substr(digits);
  std::vector<int> indices;
  if (!keys.empty()) {
    for (double v : parseNumbers(keys)) indices.push_back(static_cast<int>(v));
  } else if (cf > 0) {
    for (int i = 0; i < cf; ++i) indices.push_back(i);
  } else if (rcf > 0) {
    for (int i = 0; i < rcf; ++i) indices.push_back(-i);
  }
  std::vector<std::string> out;
  if (indices.empty() || number.empty()) {
    if (!sf.empty()) out.push_back(sf);
    return out;
  }
  const int first = std::atoi(number.c_str());
  for (int k : indices) {
    char buf[32];
    std::snprintf(buf, sizeof buf, "%0*d", static_cast<int>(number.size()), first + k);
    out.push_back(prefix + buf);
  }
  return out;
}

std::unique_ptr<Animator> Animator::make(const AnimatorDoc& doc, double startMs, bool& supported) {
  using T = KeyedAnimator::Target;
  supported = true;
  const std::string& t = doc.type;
  if (t == "TAlphaAnimator") return std::make_unique<KeyedAnimator>(t, startMs, doc.attrs, T::Alpha, 1);
  if (t == "TRelativePosAnimator") return std::make_unique<KeyedAnimator>(t, startMs, doc.attrs, T::RelativePos, 2);
  if (t == "TPositionAnimator") return std::make_unique<KeyedAnimator>(t, startMs, doc.attrs, T::Position, 2);
  if (t == "TScaleAnimator") return std::make_unique<KeyedAnimator>(t, startMs, doc.attrs, T::Scale, 2);
  if (t == "TRotateAnimator") return std::make_unique<KeyedAnimator>(t, startMs, doc.attrs, T::Rotation, 1);
  if (t == "TFrameAnimator") return std::make_unique<FrameAnimator>(t, startMs, doc.attrs);
  supported = false;
  return std::make_unique<TimedAnimator>(t, startMs, doc.attrs);
}

}  // namespace choco::games::rachel
