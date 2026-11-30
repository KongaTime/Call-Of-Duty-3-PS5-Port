<p align="center">
  <img src="docs/ps5-icon.png" alt="Call of Duty 3 PS5 home-screen icon" width="192">
</p>

# Call of Duty 3 PS5 Port

Play the Call of Duty 3 campaign on a homebrew-enabled PS5. The port runs the Xbox 360 game recompiled for the PS5 at up to 4K and 60 fps, with a launcher that plays straight from your own Xbox 360 disc image, mission-to-mission progression, and achievement popups in the game's own style.

<p align="center">
  <img src="docs/launcher.jpg" alt="The Call of Duty 3 Recomp launcher" width="720">
</p>

## Install V1.0

1. Download `Call.Of.Duty.3.PS5.Port.V1.0.zip` from [GitHub Releases](https://github.com/KongaTime/Call-Of-Duty-3-PS5-Port/releases/tag/v1.0).
2. Extract the `PPSA90121` folder to `/data/homebrew/` on a PS5 set up to run homebrew. Register the title with ShadowMount+.
3. Place your Xbox 360 disc ISO in `PPSA90121/dump/`.
4. Open **Call of Duty 3** on the PS5 and choose **PLAY**. The launcher checks the disc and starts the game. The disc isn't copied: the game reads it directly from `dump/`, so leave the ISO there.

The port supports the **Call of Duty 3 (USA, Europe)** Xbox 360 disc (title ID `415607E1`). No title update is needed. A single ISO in `dump/` can have any name. If you keep more than one ISO there, name this one `CallOfDuty3.iso`. If the launcher says the disc isn't the supported release, check that the ISO is a full, unmodified image of that disc.

Saves, settings and achievements are kept in `PPSA90121/userdata/`.

## Settings

Choose **SETTINGS** in the launcher. Up/Down moves, Left/Right or Cross changes a value, and Circle goes back. Your choices are saved and apply when you press **PLAY**.

| Setting | Options |
|---|---|
| Resolution | Original (default, the Xbox 360's 1040×624), 1440p, or 4K. 1440p and 4K render the game at 3× and 4× its resolution. |
| Frame rate | 60 fps (default) or 30 fps. |

## Features

- **Up to 4K at 60 fps.** Saint-Lô holds about 60 fps at 4K, and Island at 1440p. Briefings and loading screens run at 30 fps.
- **Plays from your ISO.** Nothing is extracted or copied to the console.
- **The whole campaign.** Finishing a mission loads the next one, and saves carry your progress.
- **Smooth play.** Shaders and pipelines are saved as you play and loaded at startup, so places you have been don't stutter the next time.
- **Achievements** unlock as on the Xbox 360, are saved between sessions, and pop up as a field dispatch with a medal, a typed-out name and an AWARDED stamp, with a snare roll and bugle call of their own.
- **Skippable briefings.** Press Cross to skip a mission briefing once the level has loaded.

The game's light glows are hidden, as is a rain sheet on Island. On the Xbox 360 they are hidden when a wall is in front of them, which the port can't do yet, so they showed through walls. The grass-blade pass is off, which removes streaks that followed the camera.

## Screenshots

<p align="center">
  <img src="docs/screenshots/truck-ride.jpg" alt="Riding into Saint-Lô in the back of a truck" width="720">
</p>
<p align="center">
  <img src="docs/screenshots/saint-lo-wall.jpg" alt="Taking cover behind a stone wall in Saint-Lô" width="720">
</p>
<p align="center">
  <img src="docs/screenshots/saint-lo-assault.jpg" alt="The assault through Saint-Lô" width="720">
</p>
<p align="center">
  <img src="docs/screenshots/saint-lo-street.jpg" alt="A street on the edge of Saint-Lô" width="720">
</p>

## Build and source

See the [build notes](docs/BUILD.md). The runtime changes are the patches in [ps5/](ps5), applied to copies of ReXGlue's sources at build time. Building needs your own `default.xex` and mission DLLs from the disc to generate the game code; neither game files nor generated code are part of this repository.

## Credits

- **KongaTime** for the PS5 port and console testing.
- **The ReXGlue contributors** for the Xbox 360 recompilation tools and runtime. [ReXGlue SDK](https://github.com/rexglue/rexglue-sdk)
- **mihawk-99 and the Mesa/RADV contributors** for the Vulkan stack that runs the renderer on PS5. [PS5 Vulkan](https://github.com/mihawk-99/PS5_Vulkan)
- **Clippy95** for the Remove Grass patch the port's grass fix follows. [Xenia Canary game patches](https://github.com/xenia-canary/game-patches/blob/main/patches/415607E1%20-%20Call%20Of%20Duty%203.patch.toml)
- **FrankHUN88453** for the analysis behind skippable briefings. [CoD3Recomp](https://github.com/FrankHUN88453/CoD3Recomp)
- **Christian Robertson** for the Roboto font used in the launcher and popups.

Call of Duty is a trademark of Activision Publishing, Inc. This is an unofficial fan project, not affiliated with or endorsed by Activision. You need your own copy of the game: no game files are included.
