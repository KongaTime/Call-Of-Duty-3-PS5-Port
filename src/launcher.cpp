#include "launcher.h"

#include <algorithm>
#include <array>
#include <cfloat>
#include <cstdio>
#include <fstream>
#include <string_view>
#include <utility>

#include <imgui.h>
#include <rex/input/prospero/prospero_input_driver.h>
#include <rex/logging.h>
#include <rex/ui/immediate_drawer.h>

#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#include <stb_image.h>

namespace cod3 {
namespace {

constexpr std::array kResolutions = {Resolution::kOriginal, Resolution::k1440p, Resolution::k4K};
constexpr std::array kResolutionKeys = {"original", "1440p", "2160p"};
constexpr std::array kResolutionLabels = {"Original", "1440p", "4K"};
constexpr std::array kDrawScales = {1u, 3u, 4u};
constexpr auto kInk = IM_COL32(247, 237, 216, 255);
constexpr auto kMuted = IM_COL32(205, 192, 171, 255);
constexpr auto kGold = IM_COL32(225, 187, 118, 255);

bool WriteSettings(const std::filesystem::path& path, LauncherSettings settings) {
  std::filesystem::path pending = path;
  pending += ".tmp";
  std::ofstream file(pending, std::ios::trunc);
  file << "resolution=" << kResolutionKeys[static_cast<unsigned>(settings.resolution)] << '\n'
       << "frame_rate=" << (settings.fps30 ? 30 : 60) << '\n';
  file.close();
  if (!file) return false;
  std::error_code error;
  std::filesystem::rename(pending, path, error);
  return !error;
}

}  // namespace

unsigned LauncherSettings::draw_scale() const {
  return kDrawScales[static_cast<unsigned>(resolution)];
}

const char* LauncherSettings::resolution_label() const {
  return kResolutionLabels[static_cast<unsigned>(resolution)];
}

LauncherSettings LoadLauncherSettings(const std::filesystem::path& path) {
  LauncherSettings settings;
  std::ifstream file(path);
  std::string line;
  while (std::getline(file, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (line == "frame_rate=30") settings.fps30 = true;
    if (line == "frame_rate=60") settings.fps30 = false;
    for (unsigned i = 0; i < kResolutions.size(); ++i) {
      if (line.starts_with("resolution=") && std::string_view(line).substr(11) == kResolutionKeys[i]) {
        settings.resolution = kResolutions[i];
      }
    }
  }
  return settings;
}

Launcher::Launcher(rex::ui::ImGuiDrawer* drawer, rex::ui::ImmediateDrawer* immediate,
                   std::filesystem::path settings_file, LauncherSettings settings,
                   ImFont* font, Play play, std::function<void()> exit)
    : ImGuiDialog(drawer), settings_file_(std::move(settings_file)), settings_(settings),
      font_(font), play_(std::move(play)), exit_(std::move(exit)) {
  int width = 0, height = 0;
  const std::unique_ptr<stbi_uc, decltype(&stbi_image_free)> pixels(
      stbi_load("/app0/launcher.png", &width, &height, nullptr, STBI_rgb_alpha), stbi_image_free);
  if (pixels) {
    art_ = immediate->CreateTexture(width, height, rex::ui::ImmediateTextureFilter::kLinear,
                                    false, pixels.get());
  }
  if (!art_) REXLOG_WARN("CoD3 launcher artwork could not be loaded");
}

Launcher::~Launcher() = default;

void Launcher::SaveSettings(LauncherSettings previous) {
  status_.clear();
  if (!WriteSettings(settings_file_, settings_)) {
    settings_ = previous;
    status_ = "Could not save your settings.";
  }
}

void Launcher::HandlePad() {
  using namespace rex::input;
  X_INPUT_STATE state{};
  if (prospero::PollPadState(0, &state) != 0) {
    pad_ready_ = false;
    return;
  }
  const uint16_t buttons = state.gamepad.buttons;
  const uint16_t pressed = pad_ready_ ? buttons & ~held_ : 0;
  held_ = buttons;
  pad_ready_ = true;
  if (busy_) return;

  if (pressed & X_INPUT_GAMEPAD_DPAD_UP) row_ = (row_ + 2) % 3;
  if (pressed & X_INPUT_GAMEPAD_DPAD_DOWN) row_ = (row_ + 1) % 3;
  const bool confirm = pressed & X_INPUT_GAMEPAD_A;
  if (page_ == Page::kMain) {
    if (!confirm) return;
    if (row_ == 2) {
      busy_ = true;
      exit_();
    } else if (row_ == 1) {
      page_ = Page::kSettings;
      row_ = 0;
      status_.clear();
    } else {
      status_ = play_(settings_);
      if (status_.empty()) {
        status_ = "Loading from the ISO...";
        busy_ = true;
      }
    }
    return;
  }

  if ((pressed & X_INPUT_GAMEPAD_B) || (row_ == 2 && confirm)) {
    page_ = Page::kMain;
    row_ = 1;
    status_.clear();
    return;
  }
  const bool left = pressed & X_INPUT_GAMEPAD_DPAD_LEFT;
  const bool right = pressed & X_INPUT_GAMEPAD_DPAD_RIGHT;
  if (row_ == 2 || (!left && !right && !confirm)) return;
  const LauncherSettings previous = settings_;
  if (row_ == 0) {
    const unsigned i = static_cast<unsigned>(settings_.resolution);
    settings_.resolution = kResolutions[(i + (left ? 2 : 1)) % kResolutions.size()];
  } else {
    settings_.fps30 = !settings_.fps30;
  }
  SaveSettings(previous);
}

void Launcher::OnDraw(ImGuiIO& io) {
  HandlePad();
  constexpr float kWidth = 1672, kHeight = 941;
  const float scale = std::min(io.DisplaySize.x / kWidth, io.DisplaySize.y / kHeight);
  const ImVec2 origin{(io.DisplaySize.x - kWidth * scale) / 2,
                      (io.DisplaySize.y - kHeight * scale) / 2};
  const auto point = [&](float x, float y) {
    return ImVec2(origin.x + x * scale, origin.y + y * scale);
  };
  auto* draw = ImGui::GetBackgroundDrawList();
  ImFont* font = font_ ? font_ : ImGui::GetFont();
  const auto label = [&](float x, float y, float size, ImU32 color, const char* text) {
    draw->AddText(font, size * scale, point(x, y), color, text);
  };
  draw->AddRectFilled({0, 0}, io.DisplaySize, IM_COL32(13, 12, 10, 255));
  if (art_) {
    draw->AddImage(reinterpret_cast<ImTextureID>(art_.get()), origin, point(kWidth, kHeight));
  } else {
    label(65, 148, 54, kInk, "CALL OF DUTY 3 RECOMP");
  }

  // The artwork has no baked controls; this draws them as the menu mock-up
  // shows them, measured from it: a bronze bar framed in glowing gold that
  // fades out to the right, and plain beige text for the other rows.
  const bool settings = page_ == Page::kSettings;
  const auto gradient = [&](float x0, float y0, float x1, float y1, ImU32 top_left,
                            ImU32 top_right, ImU32 bottom_right, ImU32 bottom_left) {
    draw->AddRectFilledMultiColor(point(x0, y0), point(x1, y1), top_left, top_right,
                                  bottom_right, bottom_left);
  };
  // A horizontal run from x0 to x1 whose alpha goes a0 -> a1 at x_mid and to 0 at x1.
  const auto fading_band = [&](float x0, float x_mid, float x1, float y0, float y1, int r, int g,
                               int b, int a0, int a1) {
    gradient(x0, y0, x_mid, y1, IM_COL32(r, g, b, a0), IM_COL32(r, g, b, a1),
             IM_COL32(r, g, b, a1), IM_COL32(r, g, b, a0));
    gradient(x_mid, y0, x1, y1, IM_COL32(r, g, b, a1), IM_COL32(r, g, b, 0),
             IM_COL32(r, g, b, 0), IM_COL32(r, g, b, a1));
  };
  const auto draw_selected_bar = [&](float top, float bottom) {
    constexpr float kLeft = 68, kMid = 300, kEnd = 485;
    // Bronze fill, holding through the middle and gone by the end.
    fading_band(kLeft, kMid, kEnd, top, bottom, 134, 104, 64, 195, 155);
    // Outer glow above, below and left of the frame.
    for (int i = 0; i != 6; ++i) {
      const int alpha = 46 - i * 7;
      fading_band(kLeft - 1, kMid, kEnd + 20, top - 1 - i, top - i, 180, 140, 80, alpha,
                  alpha * 2 / 3);
      fading_band(kLeft - 1, kMid, kEnd + 20, bottom + i, bottom + 1 + i, 180, 140, 80, alpha,
                  alpha * 2 / 3);
      draw->AddRectFilled(point(kLeft - 1 - i, top - i), point(kLeft - i, bottom + i),
                          IM_COL32(180, 140, 80, alpha));
    }
    // Inner glow just inside the frame.
    for (int i = 0; i != 8; ++i) {
      const int alpha = 70 - i * 9;
      fading_band(kLeft + 1, kMid, kEnd, top + 1 + i, top + 2 + i, 170, 130, 75, alpha,
                  alpha / 2);
      fading_band(kLeft + 1, kMid, kEnd, bottom - 2 - i, bottom - 1 - i, 170, 130, 75, alpha,
                  alpha / 2);
      draw->AddRectFilled(point(kLeft + 1 + i, top + 1), point(kLeft + 2 + i, bottom - 1),
                          IM_COL32(170, 130, 75, alpha));
    }
    // The frame: a soft gold band with a bright core, open on the right.
    fading_band(kLeft - 1, kMid, kEnd + 30, top - 1, top + 2, 196, 164, 116, 235, 170);
    fading_band(kLeft - 1, kMid, kEnd + 30, bottom - 2, bottom + 1, 196, 164, 116, 235, 170);
    fading_band(kLeft, kMid, kEnd + 30, top, top + 1, 250, 238, 208, 255, 175);
    fading_band(kLeft, kMid, kEnd + 30, bottom - 1, bottom, 250, 238, 208, 255, 175);
    draw->AddRectFilled(point(kLeft - 1, top - 1), point(kLeft + 2, bottom + 1),
                        IM_COL32(196, 164, 116, 240));
    draw->AddRectFilled(point(kLeft, top), point(kLeft + 1, bottom), IM_COL32(255, 250, 220, 255));
  };
  const auto text = [&](float x, float y, float size, ImU32 color, const char* string) {
    draw->AddText(font, size * scale, point(x + 1, y + 1.5f), IM_COL32(0, 0, 0, 140), string);
    draw->AddText(font, size * scale, point(x, y), color, string);
  };

  const std::array<const char*, 3> rows = settings
      ? std::array<const char*, 3>{"Internal resolution", "Frame rate", "Back"}
      : std::array<const char*, 3>{"PLAY", "SETTINGS", "EXIT"};
  constexpr float kRowTop = 376, kRowHeight = 59, kRowPitch = 67;
  const float text_size = settings ? 28 : 36;
  for (unsigned i = 0; i != rows.size(); ++i) {
    const float top = kRowTop + kRowPitch * i;
    const bool selected = row_ == i;
    if (selected) {
      draw_selected_bar(top, top + kRowHeight);
      const float middle = top + kRowHeight / 2;
      draw->AddTriangleFilled(point(93, middle - 9.5f), point(110, middle), point(93, middle + 9.5f),
                              IM_COL32(248, 233, 207, 255));
    }
    // Roboto's capitals sit about 0.22 em below the line top and are 0.71 em tall.
    const float y = top + kRowHeight / 2 - text_size * (0.216f + 0.355f);
    text(135, y, text_size, selected ? IM_COL32(246, 239, 221, 255) : IM_COL32(222, 210, 196, 255),
         rows[i]);
  }
  if (settings) {
    for (unsigned i = 0; i != 2; ++i) {
      const float top = kRowTop + kRowPitch * i;
      text(392, top + kRowHeight / 2 - text_size * 0.571f, text_size, kGold,
           i == 0 ? settings_.resolution_label() : (settings_.fps30 ? "30 FPS" : "60 FPS"));
    }
    const auto factor = settings_.draw_scale();
    std::array<char, 80> detail{};
    std::snprintf(detail.data(), detail.size(), "%u x %u internal  |  %ux guest scale",
                  1040 * factor, 624 * factor, factor);
    text(76, 578, 19, kMuted, detail.data());
  }
  text(76, settings ? 602 : 584, 16, kMuted, settings ? "D-PAD  CHANGE    CROSS  SELECT    CIRCLE  BACK"
                                    : "D-PAD  NAVIGATE    CROSS  SELECT");
  if (!status_.empty()) {
    draw->AddRectFilled(point(49, 640), point(566, 690), IM_COL32(21, 18, 14, 235), 4 * scale);
    draw->AddText(font, 17 * scale, point(64, 649), kInk, status_.c_str(), nullptr, 482 * scale);
  }
}

}  // namespace cod3
