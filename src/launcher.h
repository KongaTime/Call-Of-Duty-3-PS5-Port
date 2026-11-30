#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>

#include <rex/ui/imgui_dialog.h>

namespace rex::ui {
class ImmediateDrawer;
class ImmediateTexture;
}

namespace cod3 {

enum class Resolution : uint8_t { kOriginal, k1440p, k4K };

struct LauncherSettings {
  Resolution resolution = Resolution::kOriginal;
  bool fps30 = false;

  unsigned draw_scale() const;
  const char* resolution_label() const;
};

LauncherSettings LoadLauncherSettings(const std::filesystem::path& file);

class Launcher final : public rex::ui::ImGuiDialog {
 public:
  using Play = std::function<std::string(LauncherSettings)>;

  Launcher(rex::ui::ImGuiDrawer* drawer, rex::ui::ImmediateDrawer* immediate,
           std::filesystem::path settings_file, LauncherSettings settings,
           ImFont* font, Play play, std::function<void()> exit);
  ~Launcher() override;

 private:
  enum class Page { kMain, kSettings };
  void OnDraw(ImGuiIO& io) override;
  void HandlePad();
  void SaveSettings(LauncherSettings previous);

  const std::filesystem::path settings_file_;
  LauncherSettings settings_;
  ImFont* const font_;
  const Play play_;
  const std::function<void()> exit_;
  std::unique_ptr<rex::ui::ImmediateTexture> art_;
  std::string status_;
  Page page_ = Page::kMain;
  bool busy_ = false;
  bool pad_ready_ = false;
  uint16_t held_ = 0;
  unsigned row_ = 0;
};

}  // namespace cod3
