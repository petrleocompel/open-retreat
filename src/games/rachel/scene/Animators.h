#pragma once

// The animators of a scene state (port/GAP-M2.md section 7). Each one starts when its state is entered and writes one
// property of its object on every update until it has run its course; a state's `sc` names the animator class whose
// completion moves the object to the state `sn`.

#include <memory>
#include <string>
#include <vector>

namespace choco::games::rachel {

struct AnimatorDoc;
class SceneObject;

class Animator {
 public:
  Animator(std::string type, double startMs) : type_(std::move(type)), start_(startMs) {}
  virtual ~Animator() = default;
  const std::string& type() const { return type_; }
  // Writes the animated property for time `nowMs`; true once the animator has run its course (a looping one never has).
  virtual bool apply(SceneObject& obj, double nowMs) = 0;

  // The animator for `doc`. Types the engine does not animate yet get a timing-only stand-in (it changes nothing and ends
  // after `delay`, so state chains still advance) and `supported` is set false.
  static std::unique_ptr<Animator> make(const AnimatorDoc& doc, double startMs, bool& supported);

 protected:
  double elapsed(double nowMs) const { return nowMs - start_; }

 private:
  std::string type_;
  double start_;
};

// TFrameAnimator's frame names: `sf` split into a prefix and its trailing number, then frame k is the prefix and
// (number + k) zero-padded to the digits `sf` has ("candle_01", k 26 -> "candle_27"). `keys` lists the k to show, else
// `cf` gives 0..cf-1, else `rcf` gives 0..-(rcf-1) (stand-up reverse of a sit); with none, the single frame `sf`.
std::vector<std::string> frameNames(const std::string& sf, const std::string& keys, int cf, int rcf = 0);

}  // namespace choco::games::rachel
