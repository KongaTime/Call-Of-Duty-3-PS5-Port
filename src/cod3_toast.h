// Call of Duty 3 achievement popup: an olive field-dispatch panel in the
// launcher's gold frame, the achievement icon on a bronze medal hung from a
// ribbon, the name typed out, and a red AWARDED stamp that lands with the
// cue's snare and thump (cod3_sound.cpp). Replaces the SDK toast.
#pragma once

#include <chrono>
#include <deque>
#include <mutex>
#include <optional>

#include <rex/system/achievement_manager.h>
#include <rex/ui/overlay/achievement_icon_cache.h>
#include <rex/ui/overlay/achievement_notification.h>

struct ImFont;
struct ImGuiIO;

namespace rex {
class Runtime;
}
namespace rex::ui {
class ImmediateDrawer;
}

namespace cod3 {

class AchievementPopup final : public rex::ui::AchievementNotificationDialog {
 public:
  AchievementPopup(rex::ui::ImGuiDrawer* drawer, rex::ui::ImmediateDrawer* textures,
                   rex::Runtime* runtime, ImFont* font);

  // Any thread.
  void Push(const rex::system::AchievementEvent& event) override;

 protected:
  void OnDraw(ImGuiIO& io) override;

 private:
  struct Pending {
    rex::system::AchievementEvent event;
    std::optional<std::chrono::steady_clock::time_point> shown;
  };

  std::mutex mutex_;
  std::deque<Pending> queue_;
  rex::ui::AchievementIconCache icons_;
  ImFont* font_;
};

}  // namespace cod3
