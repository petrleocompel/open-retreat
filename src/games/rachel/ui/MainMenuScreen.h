#pragma once

// CanlMainMenuScreen (docs/re/rachel-menu.md sections 2 and 4): scenes/main_menu_screen/main_menu_screen.sxm with the
// logos of logo/logo.xml, the texture loader that ends the scene's `loading` state, and the username text.

#include <vector>

#include "games/rachel/ui/SceneScreen.h"

namespace choco::games::rachel {

class MainMenuScreen : public SceneScreen {
 public:
  static constexpr const char* kScene = "scenes/main_menu_screen/main_menu_screen.sxm";
  explicit MainMenuScreen(script::ScriptContext& ctx) : SceneScreen(ctx, "CanlMainMenuScreen") {}

  // FUN_00476410: the scene and up to 10 logos.
  bool build();
  // The username text shows the current user when there is one (I: nothing in the EXE's OnCheckPlayer Lua names a
  // returning user, so the screen must).
  void activate(double nowMs) override;

  // OnTexturesLoadingStart (0x4c3460): asks for the `common` section of scenes/load.xml. The engine loads textures when it
  // first draws them, so the request completes on the controller's next update.
  void requestLoading() { loadRequested_ = true; }
  bool takeLoadingRequest() {
    const bool r = loadRequested_;
    loadRequested_ = false;
    return r;
  }
  // The loader's progress (0x4c3520) at 100 % and its done callback (0x4c3610): `loading1` to `stoped`.
  void finishLoading();
  // MMPlayerChoices (0x4c2fa0): the `username` TTextObject shows the current user's name.
  void showPlayer();

  static std::vector<LogoDoc> readLogos(const std::string& xmlText);

 private:
  bool loadRequested_ = false;
};

}  // namespace choco::games::rachel
