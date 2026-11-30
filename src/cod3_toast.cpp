// Call of Duty 3 achievement popup (see cod3_toast.h).
#include "cod3_toast.h"

#include "cod3_sound.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <string>

#include <imgui.h>
#include <rex/ui/immediate_drawer.h>

#include <rex/cvar.h>

REXCVAR_DEFINE_BOOL(cod3_preview_achievement, false, "CoD3",
                    "Show the achievement popup once at startup, to see and hear it");

namespace cod3 {
namespace {

constexpr float kOpenSeconds = 0.35f;  // the dispatch drops in from the top
constexpr float kShowSeconds = 5.6f;
constexpr float kCloseSeconds = 0.35f;
constexpr float kTotalSeconds = kOpenSeconds + kShowSeconds + kCloseSeconds;
constexpr float kTypeSeconds = 0.45f;  // the name types out after the panel lands
constexpr float kStampLand = 0.12f;    // the stamp's fall, ending on the cue's thump


float Clamp01(float x) { return std::clamp(x, 0.0f, 1.0f); }
float Smooth(float x) {
  x = Clamp01(x);
  return x * x * (3 - 2 * x);
}
// Eases out with a small settle past the end, like something set down hard.
float Settle(float x) {
  x = Clamp01(x);
  const float s = 1.6f;
  x -= 1;
  return x * x * ((s + 1) * x + s) + 1;
}

ImU32 Rgba(int r, int g, int b, float a) {
  return IM_COL32(r, g, b, int(Clamp01(a) * 255));
}

// Text with extra space between letters; returns its width.
float Tracked(ImDrawList* draw, ImFont* font, float size, ImVec2 pos, ImU32 color,
              const char* text, float tracking, bool measure_only = false) {
  float x = pos.x;
  char letter[2] = {0, 0};
  for (const char* p = text; *p; ++p) {
    letter[0] = *p;
    const float w = font->CalcTextSizeA(size, FLT_MAX, 0, letter).x;
    if (!measure_only) draw->AddText(font, size, ImVec2(x, pos.y), color, letter);
    x += w + tracking;
  }
  return x - pos.x - (*text ? tracking : 0);
}

// Rotates and scales the vertices added since `first` around `center`.
void Transform(ImDrawList* draw, int first, ImVec2 center, float angle, float scale) {
  const float c = std::cos(angle) * scale, s = std::sin(angle) * scale;
  for (int i = first; i < draw->VtxBuffer.Size; ++i) {
    ImVec2& p = draw->VtxBuffer[i].pos;
    const float x = p.x - center.x, y = p.y - center.y;
    p = ImVec2(center.x + x * c - y * s, center.y + x * s + y * c);
  }
}

}  // namespace

AchievementPopup::AchievementPopup(rex::ui::ImGuiDrawer* drawer,
                                   rex::ui::ImmediateDrawer* textures, rex::Runtime* runtime,
                                   ImFont* font)
    : AchievementNotificationDialog(drawer), icons_(textures, runtime), font_(font) {
  PrepareAchievementSound();
}

void AchievementPopup::Push(const rex::system::AchievementEvent& event) {
  std::lock_guard lock(mutex_);
  queue_.push_back({event, std::nullopt});
}

void AchievementPopup::OnDraw(ImGuiIO& io) {
  const auto now = std::chrono::steady_clock::now();
  Pending current;
  float age = 0;
  {
    std::lock_guard lock(mutex_);
    while (!queue_.empty()) {
      auto& front = queue_.front();
      if (!front.shown) {
        front.shown = now;
        PlayAchievementSound();
      }
      age = std::chrono::duration<float>(now - *front.shown).count();
      if (age < kTotalSeconds) break;
      queue_.pop_front();
    }
    if (queue_.empty()) return;
    current = queue_.front();
  }
  ImFont* font = font_ ? font_ : ImGui::GetFont();

  // Drop in from above the screen, settle, and lift away at the end.
  float drop = Settle(age / kOpenSeconds);
  if (age > kOpenSeconds + kShowSeconds) {
    drop = 1 - Smooth((age - kOpenSeconds - kShowSeconds) / kCloseSeconds);
  }
  const float fade = 1 - Smooth((age - kOpenSeconds - kShowSeconds) / kCloseSeconds);

  const float u = io.DisplaySize.y / 1080.0f;  // designed in 1080p units
  const float w = 720 * u, h = 116 * u;
  const float cx = io.DisplaySize.x * 0.5f;
  const float rest = 42 * u;
  const float x0 = cx - w * 0.5f, x1 = cx + w * 0.5f;
  const float y0 = -h - 20 * u + (rest + h + 20 * u) * drop, y1 = y0 + h;
  auto* draw = ImGui::GetForegroundDrawList();

  // Shadow, then the olive panel: darker at the bottom, faint canvas weave.
  draw->AddRectFilled(ImVec2(x0 + 6 * u, y0 + 8 * u), ImVec2(x1 + 6 * u, y1 + 8 * u),
                      Rgba(0, 0, 0, 0.45f * fade), 4 * u);
  draw->AddRectFilledMultiColor(ImVec2(x0, y0), ImVec2(x1, y1), Rgba(58, 56, 36, 0.95f * fade),
                                Rgba(52, 50, 32, 0.95f * fade), Rgba(30, 29, 19, 0.96f * fade),
                                Rgba(34, 33, 21, 0.96f * fade));
  for (float y = y0 + 3 * u; y < y1; y += 4 * u) {
    draw->AddLine(ImVec2(x0 + 2 * u, y), ImVec2(x1 - 2 * u, y), Rgba(255, 245, 200, 0.025f * fade), u);
  }
  // The launcher's gold frame: a bright core inside a softer band.
  draw->AddRect(ImVec2(x0, y0), ImVec2(x1, y1), Rgba(150, 118, 64, 0.9f * fade), 3 * u, 0, 4 * u);
  draw->AddRect(ImVec2(x0 + 1.5f * u, y0 + 1.5f * u), ImVec2(x1 - 1.5f * u, y1 - 1.5f * u),
                Rgba(225, 187, 118, fade), 3 * u, 0, 1.5f * u);
  draw->AddRect(ImVec2(x0 + 7 * u, y0 + 7 * u), ImVec2(x1 - 7 * u, y1 - 7 * u),
                Rgba(225, 187, 118, 0.22f * fade), 2 * u, 0, u);

  // The medal: a ribbon from the panel's top edge, then a bronze disc
  // holding the icon.
  const float mx = x0 + 66 * u, my = y0 + 66 * u, r = 34 * u;
  {
    const float rw = 34 * u, rt = y0 + 4 * u, rb = my - r + 6 * u;
    struct Stripe {
      float from, to;
      int r, g, b;
    };
    const Stripe stripes[] = {{0.00f, 0.14f, 150, 28, 32},  {0.14f, 0.22f, 236, 228, 210},
                              {0.22f, 0.78f, 34, 52, 104}, {0.78f, 0.86f, 236, 228, 210},
                              {0.86f, 1.00f, 150, 28, 32}};
    for (const Stripe& s : stripes) {
      draw->AddRectFilled(ImVec2(mx - rw * 0.5f + rw * s.from, rt),
                          ImVec2(mx - rw * 0.5f + rw * s.to, rb), Rgba(s.r, s.g, s.b, fade));
    }
    draw->AddRect(ImVec2(mx - rw * 0.5f, rt), ImVec2(mx + rw * 0.5f, rb), Rgba(0, 0, 0, 0.35f * fade),
                  0, 0, u);
  }
  draw->AddCircleFilled(ImVec2(mx + 2 * u, my + 3 * u), r + 7 * u, Rgba(0, 0, 0, 0.4f * fade), 48);
  for (int i = 0; i < 7; ++i) {  // bronze rim, lit from the top left
    const float k = float(i) / 6;
    draw->AddCircleFilled(ImVec2(mx - 1.5f * u * (1 - k), my - 1.5f * u * (1 - k)), r + 7 * u - k * 6 * u,
                          Rgba(int(118 + 90 * k), int(78 + 62 * k), int(36 + 34 * k), fade), 48);
  }
  draw->AddCircleFilled(ImVec2(mx, my), r, Rgba(40, 30, 18, fade), 48);
  if (auto* icon = icons_.GetIcon(current.event.achievement)) {
    draw->AddImageRounded(reinterpret_cast<ImTextureID>(icon), ImVec2(mx - r + 3 * u, my - r + 3 * u),
                          ImVec2(mx + r - 3 * u, my + r - 3 * u), ImVec2(0, 0), ImVec2(1, 1),
                          Rgba(255, 255, 255, fade), r);
  }
  draw->AddCircle(ImVec2(mx, my), r, Rgba(240, 206, 140, 0.8f * fade), 48, 1.5f * u);

  // Text: the heading, the name typed out, and the score in gold.
  const float tx = x0 + 126 * u;
  Tracked(draw, font, 17 * u, ImVec2(tx, y0 + 20 * u), Rgba(205, 192, 140, fade),
          "ACHIEVEMENT UNLOCKED", 3.5f * u);
  draw->AddLine(ImVec2(tx, y0 + 44 * u), ImVec2(tx + 250 * u, y0 + 44 * u),
                Rgba(225, 187, 118, 0.45f * fade), u);

  const std::string score = std::to_string(current.event.achievement.gamerscore) + "G";
  const float score_size = 26 * u;
  const float score_w = font->CalcTextSizeA(score_size, FLT_MAX, 0, score.c_str()).x;
  draw->AddText(font, score_size, ImVec2(x1 - 26 * u - score_w + u, y1 - 42 * u + 1.5f * u),
                Rgba(0, 0, 0, 0.6f * fade), score.c_str());
  draw->AddText(font, score_size, ImVec2(x1 - 26 * u - score_w, y1 - 42 * u), Rgba(225, 187, 118, fade),
                score.c_str());

  const std::string& name = current.event.achievement.label;
  float name_size = 31 * u;
  const float room = x1 - 26 * u - score_w - 24 * u - tx;
  const float name_w = font->CalcTextSizeA(name_size, FLT_MAX, 0, name.c_str()).x;
  if (name_w > room) name_size *= std::max(0.6f, room / name_w);
  const float typed = Clamp01((age - kOpenSeconds) / kTypeSeconds);
  const size_t shown = size_t(std::ceil(typed * float(name.size())));
  const std::string visible = name.substr(0, shown);
  const float ny = y0 + 54 * u + (31 * u - name_size) * 0.5f;
  draw->AddText(font, name_size, ImVec2(tx + 1.5f * u, ny + 2 * u), Rgba(0, 0, 0, 0.55f * fade),
                visible.c_str());
  draw->AddText(font, name_size, ImVec2(tx, ny), Rgba(246, 239, 221, fade), visible.c_str());
  if (typed < 1 && std::fmod(age, 0.12f) < 0.08f) {  // the typewriter's carriage mark
    const float cw = font->CalcTextSizeA(name_size, FLT_MAX, 0, visible.c_str()).x;
    draw->AddRectFilled(ImVec2(tx + cw + 2 * u, ny + 4 * u), ImVec2(tx + cw + 5 * u, ny + name_size),
                        Rgba(246, 239, 221, 0.8f * fade));
  }

  // The AWARDED stamp: falls from large onto the panel, landing on the cue's
  // thump, tilted, in worn red ink.
  const float stamp_t = (age - (kStampSeconds - kStampLand)) / kStampLand;
  if (stamp_t > 0) {
    const float land = Clamp01(stamp_t);
    const float scale = 1 + 0.9f * (1 - land) * (1 - land);
    const float ink = (0.35f + 0.55f * land) * fade;
    const ImVec2 center(x1 - 118 * u, y0 + 32 * u);
    const int first = draw->VtxBuffer.Size;
    const float sw = 150 * u, sh = 38 * u;
    const ImVec2 a(center.x - sw * 0.5f, center.y - sh * 0.5f), b(center.x + sw * 0.5f, center.y + sh * 0.5f);
    draw->AddRect(a, b, Rgba(186, 36, 30, ink), 3 * u, 0, 3.5f * u);
    draw->AddRect(ImVec2(a.x + 5 * u, a.y + 5 * u), ImVec2(b.x - 5 * u, b.y - 5 * u),
                  Rgba(186, 36, 30, ink * 0.85f), 2 * u, 0, 1.5f * u);
    const float text_size = 22 * u;
    const float text_w = Tracked(draw, font, text_size, ImVec2(0, 0), 0, "AWARDED", 4 * u, true);
    Tracked(draw, font, text_size, ImVec2(center.x - text_w * 0.5f, center.y - text_size * 0.52f),
            Rgba(196, 40, 32, ink), "AWARDED", 4 * u);
    // Worn ink: a few gaps where the stamp did not take.
    for (int k = 0; k < 7; ++k) {
      const float gx = a.x + sw * (0.08f + 0.13f * k) + 3 * u * std::sin(k * 2.3f);
      const float gy = a.y + sh * (0.2f + 0.6f * (0.5f + 0.5f * std::sin(k * 1.7f)));
      draw->AddCircleFilled(ImVec2(gx, gy), (1.2f + 1.1f * ((k * 7) % 3)) * u, Rgba(46, 44, 28, 0.55f * ink), 8);
    }
    Transform(draw, first, center, -0.12f, scale);
  }
}

}  // namespace cod3
