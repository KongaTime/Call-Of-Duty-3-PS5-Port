# Building the Call of Duty 3 PS5 Port

Standalone ReXGlue development project for the Xbox 360 USA/Europe retail single-player disc. It follows the PS5 title and in-place disc mount used by the Dante's Inferno and Tron: Evolution ports.

## Build

From the project folder in Ubuntu or WSL, stage the supported executable revision from your ISO and generate the host sources.

```bash
python3 tools/prepare.py '/path/to/Call of Duty 3 (USA, Europe).iso'
python3 tools/codegen.py --rexglue /path/to/rexglue
bash ps5/build.sh
```

The tested host code generator is ReXGlue 0.10.0.24 at `bd833a2`. The first command verifies the executable hashes and stages the main executable and 15 mission DLLs for the local build. ReXGlue generates each level separately because the Xbox 360 game loads the DLLs into the same guest address range. The PS5 link gives each compiled module its own symbol prefix.

Set `PS5_REXGLUE_TEMPLATE` to a checkout containing commit `c91ff84`, with `PS5_PayloadSDK` and `PS5_Mesa` checkouts beside it for packaging notices. Set `PS5_PAYLOAD_SDK` to the installed Prospero toolchain, `PS5_VULKAN_DIR` to the prepared RADV checkout, and `REXGLUE_SRC` and `REXGLUE_PS5_BUILD` to the Tron-patched ReXGlue checkout and its PS5 build folder. The build uses CMake, Ninja, Python 3.11 or newer, Clang 21, GNU patch, and the SPIRV-Tools command-line tools. It compiles title-local Vulkan runtime sources and generates the 4× resolve-shader variants for CoD3. `COD3_BUILD_DIR` can place the build on a Linux filesystem. `COD3_JOBS` controls parallel compilation.

The files in `game/`, `generated/`, and the resulting development executable are local build products.

## Launch from the ISO

The development title ID is `PPSA90121`. Its title folder is written to `build/ps5/template/dist/PPSA90121/` by default. On a PS5 already set up to run homebrew, add your original supported ISO as `dump/CallOfDuty3.iso` inside the title folder. If `dump/` holds a single ISO, the title also accepts its original filename. Launch the title from your homebrew launcher. The runtime reads from the mounted ISO in place. It writes saves and settings under the title folder.

The Xbox 360 executable is compiled ahead of time. At launch, the runtime validates the disc revision and opens assets and level images directly from the ISO. No separate game-data preparation step is needed on the PS5.

The launcher starts before the disc is mounted. Use the D-pad and Cross to select **Play**, **Settings**, or **Exit**, and Circle to go back from Settings. Resolution and frame-rate choices are saved in `userdata/launcher.txt` and applied when you press Play.

**Original** keeps the 1040 × 624 gameplay render size. The **1440p** and **4K** options supersample the game's render targets at 3× and 4× on each axis, respectively, using the Vulkan backend's integer draw scale. Their nominal gameplay sizes are 3120 × 1872 and 4160 × 2496 before presentation. **30 FPS** paces swaps every two guest vblanks and **60 FPS** uses the original one-vblank target. Actual frame rate depends on the scene and render scale.

This first build uses ReXGlue's Xenos Vulkan renderer for startup and campaign bring-up. The signed package passed its integrity check. A Linux harness built from the same ReXGlue disc-reader sources read the main executable and all 15 mission DLLs directly from the original ISO and matched their fingerprints against the build inputs.

The PS5 booted directly from the ISO, played Saint-Lô and Island, wrote and reloaded single-player saves, and moved between missions. A mission change restarts the title with the game's launch data (`src/cod3_app.h`).

The runtime changes are the patches in `ps5/`, applied by `ps5/build.sh` to copies of ReXGlue sources: flip-wait deferral, shared-memory upload hoisting, persistent pipeline storage on the PS5's C library, and a draw filter (`cod3_skip_shaders`) that hides the light glows and Island's rain sheet, which draw through walls.

The PS5 build disables the grass-blade pass to suppress camera-dependent streaks. The native override follows [Clippy95's Remove Grass patch](https://github.com/xenia-canary/game-patches/blob/main/patches/415607E1%20-%20Call%20Of%20Duty%203.patch.toml) for the supported single-player revision and leaves terrain textures in place.

Press Cross to skip a mission briefing after the level has loaded. The patch unlocks the game's existing skip input at the start of the post-load movie loop. [CoD3Recomp briefing analysis](https://github.com/FrankHUN88453/CoD3Recomp/blob/main/STATUS.md#sound-and-the-films)

The package includes `cod3.toml` with the Vulkan settings used in the Saint-Lô performance tests. These settings use a 512 MB shared graphics buffer and take effect when the game starts.

The project registers the initially missing indirect targets and uses ReXGlue's native `setjmp` and `longjmp` for the campaign scheduler. Each guest script can run on a host fiber so its native stack stays live when the guest scheduler suspends it. Host smoke tests exercised fiber start, suspension, resume, completion, and cleanup with Linux fibers and the PS5 x64 stack-switch implementation.
