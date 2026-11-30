// cod3 - ReXGlue Recompiled Project
//
// Customize your app by overriding virtual hooks from rex::ReXApp.

#pragma once

#include <rex/rex_app.h>
#include <rex/cvar.h>
#include <rex/filesystem/file.h>
#include <rex/filesystem/vfs.h>
#include <rex/graphics/vulkan/graphics_system.h>
#include <rex/logging.h>
#include <rex/runtime.h>
#include <xxhash.h>
#include <array>
#include <filesystem>
#include <functional>
#include <optional>
#include <algorithm>
#include <span>

#if REX_PLATFORM_PS5
#include "launcher.h"
#include "cod3_toast.h"
#include <imgui.h>
#include <rex/ui/windowed_app_context.h>
#endif

#include <rex/kernel/xam/module.h>
#include <rex/system/kernel_state.h>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

extern "C" [[noreturn]] void catchReturnFromMain(int status);
#if REX_PLATFORM_PS5
extern "C" int sceSystemServiceLoadExec(const char* path, const char* const* argv);
extern "C" int sceKernelUsleep(uint32_t microseconds);
#endif

// What XamLoaderLaunchTitle asked for when the game ended, kept across the
// restart that starts the next mission: the 360 relaunches the title with
// launch data naming the level, and the PS5 title does the same by restarting.
struct Cod3Relaunch {
  std::string path;
  uint32_t flags = 0;
  bool data_present = false;
  std::vector<uint8_t> data;

  static constexpr char kMagic[4] = {'C', 'D', '3', 'R'};

  bool Save(const std::filesystem::path& file) const {
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    const auto put32 = [&](uint32_t value) { out.write(reinterpret_cast<const char*>(&value), 4); };
    out.write(kMagic, 4);
    put32(flags);
    put32(uint32_t(path.size()));
    out.write(path.data(), std::streamsize(path.size()));
    put32(data_present ? 1 : 0);
    put32(uint32_t(data.size()));
    out.write(reinterpret_cast<const char*>(data.data()), std::streamsize(data.size()));
    out.flush();
    return bool(out);
  }

  static std::optional<Cod3Relaunch> Take(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    if (!in) return std::nullopt;
    std::vector<char> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    in.close();
    std::error_code ec;
    std::filesystem::remove(file, ec);  // One relaunch only, even if the next start fails.
    std::size_t at = 0;
    const auto get = [&](void* out, std::size_t size) {
      if (bytes.size() - at < size) return false;
      std::memcpy(out, bytes.data() + at, size);
      at += size;
      return true;
    };
    char magic[4];
    Cod3Relaunch relaunch;
    uint32_t path_size = 0, present = 0, data_size = 0;
    if (!get(magic, 4) || std::memcmp(magic, kMagic, 4) || !get(&relaunch.flags, 4) ||
        !get(&path_size, 4) || path_size > 4096) {
      return std::nullopt;
    }
    relaunch.path.resize(path_size);
    if (!get(relaunch.path.data(), path_size) || !get(&present, 4) || !get(&data_size, 4) ||
        data_size > (1u << 20)) {
      return std::nullopt;
    }
    relaunch.data.resize(data_size);
    if (!get(relaunch.data.data(), data_size)) return std::nullopt;
    relaunch.data_present = present != 0;
    return relaunch;
  }
};

REXCVAR_DECLARE(bool, cod3_preview_achievement);

class Cod3App : public rex::ReXApp {
 public:
  using rex::ReXApp::ReXApp;

  static std::unique_ptr<rex::ui::WindowedApp> Create(
      rex::ui::WindowedAppContext& ctx) {
    return std::unique_ptr<Cod3App>(new Cod3App(ctx, "cod3",
        PPCImageConfig));
  }

 private:
  void OnConfigurePaths(rex::PathConfig& paths) override {
    const std::filesystem::path root("/app0");
    paths.game_data_root = root / "dump/CallOfDuty3.iso";
    std::error_code ec;
    paths.user_data_root = root / "userdata";
    paths.cache_root = root / "cache";
    paths.metadata_root = root / "metadata";
    paths.config_path = root / "cod3.toml";
    for (const auto& directory : {paths.user_data_root, paths.cache_root, paths.metadata_root}) {
      std::filesystem::create_directories(directory, ec);
      if (ec) REXLOG_WARN("CoD3: could not create {}: {}", directory.string(), ec.message());
    }
  }

  std::optional<rex::PathConfig> OnFinalizePaths(
      const rex::PathConfig& defaults, std::function<void(rex::PathConfig)> resume) override {
#if REX_PLATFORM_PS5
    if (!imgui_drawer() || !immediate_drawer()) {
      REXLOG_ERROR("CoD3: launcher requires the Vulkan presentation drawer");
      catchReturnFromMain(1);
    }
    const auto settings_file = defaults.user_data_root / "launcher.txt";
    // A mission change restarted the title: go straight back into the game
    // with the launcher's saved settings instead of showing the launcher.
    relaunch_ = Cod3Relaunch::Take(defaults.user_data_root / "relaunch.bin");
    if (relaunch_) {
      std::string error;
      auto image = FindDisc(defaults.game_data_root, error);
      if (!image.empty()) {
        const auto settings = cod3::LoadLauncherSettings(settings_file);
        ApplyLauncherSettings(settings);
        REXLOG_INFO("CoD3: relaunching {} (flags {:08X}, {} bytes of launch data) for the next "
                    "mission; {}, {} FPS",
                    relaunch_->path, relaunch_->flags, relaunch_->data.size(),
                    settings.resolution_label(), settings.fps30 ? 30 : 60);
        auto paths = defaults;
        paths.game_data_root = std::move(image);
        return paths;
      }
      REXLOG_ERROR("CoD3: relaunch requested but no disc image: {}", error);
      relaunch_.reset();
    }
    launcher_ = std::make_unique<cod3::Launcher>(
        imgui_drawer(), immediate_drawer(), settings_file,
        cod3::LoadLauncherSettings(settings_file), launcher_font_,
        [this, defaults, resume = std::move(resume)](cod3::LauncherSettings settings) {
          std::string error;
          auto image = FindDisc(defaults.game_data_root, error);
          if (image.empty()) return error;
          auto paths = defaults;
          paths.game_data_root = std::move(image);
          const bool queued = app_context().CallInUIThreadDeferred([settings, paths, resume] {
            ApplyLauncherSettings(settings);
            REXLOG_INFO("CoD3 launcher: {} ({}x draw scale), {} FPS, mounting ISO directly: {}",
                        settings.resolution_label(), settings.draw_scale(),
                        settings.fps30 ? 30 : 60, paths.game_data_root.string());
            resume(paths);
          });
          return queued ? std::string() : std::string("Could not start the game.");
        }, [this] { app_context().RequestDeferredQuit(); });
    return std::nullopt;
#else
    std::string error;
    auto paths = defaults;
    paths.game_data_root = FindDisc(defaults.game_data_root, error);
    if (paths.game_data_root.empty()) {
      REXLOG_ERROR("CoD3: {}", error);
      catchReturnFromMain(1);
    }
    return paths;
#endif
  }

#if REX_PLATFORM_PS5
  static void ApplyLauncherSettings(const cod3::LauncherSettings& settings) {
    const auto scale = std::to_string(settings.draw_scale());
    rex::cvar::SetFlagByName("draw_resolution_scale_x", scale);
    rex::cvar::SetFlagByName("draw_resolution_scale_y", scale);
    rex::cvar::SetFlagByName("cod3_fps30", settings.fps30 ? "true" : "false");
    // GPU profiling is opt-in through cod3.toml (cod3_profile_submit).
  }
#endif

  rex::kernel::xam::XamModule* Xam() {
    auto* kernel = runtime() ? runtime()->kernel_state() : nullptr;
    if (!kernel) return nullptr;
    return kernel->GetKernelModule<rex::kernel::xam::XamModule>("xam.xex").get();
  }

  // Hands the relaunched game the launch data it left for itself.
  void OnPreLaunchModule() override {
#if REX_PLATFORM_PS5
    // Every info line was written to disk as it was logged, on the thread that
    // logged it, so the GPU thread's 5-second timing reports cost it a frame.
    // Buffer them and write once a second from spdlog's own thread instead;
    // warnings and errors still go to disk at once.
    spdlog::apply_all([](const std::shared_ptr<spdlog::logger>& logger) {
      logger->flush_on(spdlog::level::warn);
    });
    spdlog::flush_every(std::chrono::seconds(1));
    REXLOG_INFO("CoD3: info log lines are buffered and written once a second");
#endif
    if (!relaunch_) return;
    if (auto* xam = Xam()) {
      auto& loader = xam->loader_data();
      loader.launch_data_present = relaunch_->data_present;
      loader.launch_data = relaunch_->data;
      loader.launch_flags = relaunch_->flags;
      REXLOG_INFO("CoD3: restored {} bytes of launch data", loader.launch_data.size());
    } else {
      REXLOG_ERROR("CoD3: no XAM module to restore the launch data into");
    }
  }

  // The game ends to start the next mission (XamLoaderLaunchTitle): keep what
  // it asked for and restart the title, which comes back through the relaunch.
  void OnGuestThreadExit(rex::system::XThread*) override {
#if REX_PLATFORM_PS5
    auto* xam = Xam();
    if (!xam || xam->loader_data().launch_path.empty()) return;
    const auto& loader = xam->loader_data();
    Cod3Relaunch relaunch;
    // CoD3 only ever relaunches its own default.xex. The runtime's
    // XamLoaderLaunchTitle keeps a view of a temporary when it completes a bare
    // file name into a full path, so launch_path can be freed memory by now
    // (garbage after mission 2 ended the title with "Invalid UTF-8"). Start the
    // game's own executable instead of trusting it.
    relaunch.path = "game:\\default.xex";
    relaunch.flags = loader.launch_flags;
    relaunch.data_present = loader.launch_data_present;
    relaunch.data = loader.launch_data;
    const auto file = user_data_root() / "relaunch.bin";
    if (!relaunch.Save(file)) {
      REXLOG_ERROR("CoD3: could not save {}; the title will close", file.string());
      return;
    }
    REXLOG_INFO("CoD3: the game launched {} (flags {:08X}, {} bytes of launch data); restarting "
                "the title for it",
                relaunch.path, relaunch.flags, relaunch.data.size());
    rex::FlushLogging();
    const int result = sceSystemServiceLoadExec("/app0/eboot.bin", nullptr);
    if (result != 0) {
      REXLOG_ERROR("CoD3: restarting the title failed ({:08X}); it will close", uint32_t(result));
      std::error_code ec;
      std::filesystem::remove(file, ec);
      return;
    }
    // The shell closes this process and starts the title again; never return
    // into the normal shutdown, which would race it.
    for (;;) sceKernelUsleep(100000);
#endif
  }

  std::optional<Cod3Relaunch> relaunch_;

  static std::filesystem::path FindDisc(const std::filesystem::path& preferred, std::string& error) {
    // Always mount the image itself as game:\\, using the SDK disc device.
    // One ISO in dump/ is accepted under any filename; multiple images require
    // the explicit CallOfDuty3.iso name so a different game is never picked.
    std::error_code ec;
    if (std::filesystem::is_regular_file(preferred, ec)) return preferred;
    std::filesystem::path candidate;
    for (std::filesystem::directory_iterator it(preferred.parent_path(), ec), end;
         !ec && it != end; it.increment(ec)) {
      auto extension = it->path().extension().string();
      std::transform(extension.begin(), extension.end(), extension.begin(),
                     [](unsigned char c) { return c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c; });
      std::error_code file_error;
      if (extension != ".iso" || !it->is_regular_file(file_error)) continue;
      if (!candidate.empty()) {
        error = "Multiple ISOs in dump/. Name the intended disc CallOfDuty3.iso.";
        return {};
      }
      candidate = it->path();
    }
    if (candidate.empty()) error = "Put your Xbox 360 ISO in the title's dump/ folder.";
    return candidate;
  }

  void OnPreSetup(rex::RuntimeConfig& config) override {
    rex::cvar::SetFlagByName("mnk_mode", "false");
    rex::cvar::SetFlagByName("fullscreen", "true");
    rex::cvar::SetFlagByName("vfetch_oob_trace", "false");
    // First boot uses the SDK GPU backend. CoD3's native D3D path must
    // preserve recorded-command-buffer replay order before replacing it.
    config.gpu_plugin.clear();
    config.graphics = std::make_unique<rex::graphics::vulkan::VulkanGraphicsSystem>();
  }

  void OnPostSetup() override {
    REXLOG_INFO("CoD3 ReXGlue PS5: setup complete; game={}, saves={}",
                game_data_root().string(), user_data_root().string());
  }

#if REX_PLATFORM_PS5
  void OnConfigureFonts(ImFontAtlas* atlas) override {
    launcher_font_ = atlas->AddFontFromFileTTF("/app0/launcher-font.ttf", 56.0f);
  }

  // Achievement popups in the game's own style, with their own cue.
  std::unique_ptr<rex::ui::AchievementNotificationDialog> CreateAchievementNotificationDialog()
      override {
    if (!imgui_drawer() || !immediate_drawer() || !runtime()) return nullptr;
    REXLOG_INFO("CoD3: achievement popup ready");
    auto popup = std::make_unique<cod3::AchievementPopup>(imgui_drawer(), immediate_drawer(),
                                                         runtime(), launcher_font_);
    if (REXCVAR_GET(cod3_preview_achievement)) {
      const auto list = achievements().ListAchievements();
      if (!list.empty()) popup->Push({list.front(), 0});
    }
    return popup;
  }

  void OnPostLaunchModule(rex::system::XThread*) override { launcher_.reset(); }
  void OnShutdown() override { launcher_.reset(); }

  ImFont* launcher_font_ = nullptr;
  std::unique_ptr<cod3::Launcher> launcher_;
#endif

  void OnLoadXexImage(std::string& xex_image) override {
    if (relaunch_ && !relaunch_->path.empty() && relaunch_->path != xex_image) {
      REXLOG_INFO("CoD3: loading {} instead of {} for the relaunch", relaunch_->path, xex_image);
      xex_image = relaunch_->path;
    }
    if (!CheckDiscExecutable(xex_image)) {
      REXLOG_ERROR("CoD3: the mounted ISO does not contain the supported USA/Europe default.xex.");
      catchReturnFromMain(1);
    }
  }

  bool CheckDiscExecutable(const std::string& path) {
    constexpr std::size_t expected_size = 7254016;
    constexpr XXH64_hash_t expected_hash = 0x3B75572F7F4D60B6ull;
    auto* entry = runtime()->file_system()->ResolvePath(path);
    if (!entry || entry->size() != expected_size) return false;

    rex::filesystem::File* opened = nullptr;
    if (XFAILED(entry->Open(rex::filesystem::FileAccess::kGenericRead, &opened))) {
      return false;
    }
    std::unique_ptr<rex::filesystem::File, void (*)(rex::filesystem::File*)> file(
        opened, [](auto* value) { value->Destroy(); });
    std::unique_ptr<XXH64_state_t, decltype(&XXH64_freeState)> hash(
        XXH64_createState(), XXH64_freeState);
    if (!hash || XXH64_reset(hash.get(), 0) != XXH_OK) return false;

    std::array<uint8_t, 32 * 1024> buffer;
    for (std::size_t offset = 0; offset < expected_size;) {
      auto chunk = std::span(buffer).first(std::min(buffer.size(), expected_size - offset));
      std::size_t read = 0;
      if (XFAILED(file->ReadSync(chunk, offset, &read)) || read != chunk.size() ||
          XXH64_update(hash.get(), chunk.data(), read) != XXH_OK) {
        return false;
      }
      offset += read;
    }
    return XXH64_digest(hash.get()) == expected_hash;
  }
};
