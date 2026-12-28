# Now This Is Pod Racing

A native PC and Steam Deck port of the N64 version of **Star Wars Episode I: Racer**, with
widescreen support, high refresh rates, online multiplayer and optional modern lighting and weather.

**This is an early release for feedback, so expect to find some issues. Please report them and I'll get to them.**

## Download and play

Windows and Linux builds are available from [Releases](https://github.com/riseio/NowThisIsPodRacing/releases).
You need your own **(USA), revision 0** N64 ROM. The downloads contain
no ROM, derived code or extracted game assets.

- **Windows:** put `NowThisIsPodRacing-Portable.exe` in its own folder and run it. There is nothing to install.
- **Linux / Steam Deck:** put the AppImage in its own folder, make it executable and run it.
  On a Steam Deck, add it to Steam as a non-Steam game and use the **Gamepad** layout.

Choose your ROM on the first launch. The game is then prepared from it, which takes a minute or so
(longer on a Steam Deck) and needs about 700 MB of free space. This happens once and works offline.
After that the game goes straight to the main menu.

Saves, settings and mods are kept in the `user` folder beside the game. Keep that folder
when updating or moving it.

## Enhancements

- Widescreen and ultrawide support, with the menus and HUD adjusted to fit.
- Resolutions up to 8K and interpolated rendering for high refresh rate displays.
- Modern lighting with moving suns, shadows and a full day and night cycle.
- Rain, snow, sandstorms and thunderstorms that suit each planet.
- Online races and championships for up to 12 players, plus local split-screen.
- Every racer is available from the start.
- A dedicated boost button, and optional twin-stick style control of each engine.
- Sharper fonts, and button prompts that follow your own bindings.
- Mod support for new racers, tracks and textures. Drop mods into `user/mods`.

## Options

| Setting | Default | What it does |
| --- | --- | --- |
| Lighting | On | Lights the course and pods using the time of day. Off is the original N64 look. |
| Weather | Dynamic | Weather to suit the planet, or hold rain, snow or a sandstorm on every course. Used with Lighting. |
| Effects | Enhanced | Improved engine flames, energy binders, water and lava. Used with Lighting. |
| Ambient occlusion | Medium | Soft shadowing under overhangs and along walls. Used with Lighting. |
| Volumetric effects | Low | Sunlit haze, with light shafts on Medium and High. Used with Lighting. |
| Remove distance fog | Off | Clears the fog in races. |
| Extended draw distance | Off | Draws the course up to four times further away. |
| Motion blur / Depth of field | Off | Optional camera effects during races. |
| Race starting time | Noon | Night, dawn, morning, noon, evening or dusk. |
| 24-hour lighting cycle | 10 minutes | How long a full day lasts, or pause it. |
| Opponent difficulty | Balanced | Balanced, Original, Competitive, Expert or Custom. |
| Competitive leaderboard | Off | Live positions and time gaps during a race. |
| Completed race prizes | Off | Earn 25%, 50% or 75% of the prize when replaying a race. |
| Seven pit droids | Off | Buy three more droids, one for each remaining upgrade. |
| Junkyard economics and preview | Off | Compare condition, performance and trade-in value before buying. |
| Advanced pod specifications | Off | Shows boost, heat, damage resistance and other hidden stats. |
| Steering mode | Standard | Twin engines gives each engine its own thrust control. |
| Race music | Original | Play music for the full race instead of only the final lap. |
| Watto in the shop | Original | Hear less of Watto, or none of him. |

## Playing online

Open **Online Multiplayer** from the main menu. Host a game, or join by IP address.
Rooms on your own network and hosts you joined before are listed for a quick join.

The host's router needs to allow the connection. The game sets this up automatically where the
router supports it, and the lobby shows the address to share or what still needs doing.
Everyone needs the same version and the same gameplay mods.

## PC controls

| Input | Action |
| --- | --- |
| A / D | Steer |
| W / S | Pitch the nose down / up |
| Space | Accelerate; confirm in menus |
| Left Shift | Air brake; back in menus |
| F | Boost |
| Z | Slide |
| R | Hold to repair; double tap to taunt |
| Q / E or Left / Right arrow | Lean left / right |
| Up arrow / Down arrow | Change camera / look behind |
| U / O | Left / right engine thrust, in Twin engines mode |
| ` (backtick) | Switch Lighting on or off |
| Enter | Pause |
| Escape | Settings |
| F11 or Alt + Enter | Toggle fullscreen |

## Steam Deck and controller controls

| Input | Action |
| --- | --- |
| Left stick | Steer and pitch |
| A | Accelerate; confirm in menus |
| X | Air brake; back in menus |
| B | Boost |
| L2 | Slide |
| R2 | Hold to repair; double tap to taunt |
| L1 / R1 | Lean left / right |
| Y | Change camera |
| R3 | Look behind |
| Left stick or D-pad | Move through menus |
| View | Switch Lighting on or off |
| Menu | Pause |
| R4 | Settings |

Everything can be remapped under **Controls** in the settings.

## Disclaimer

Now This Is Pod Racing is an unofficial fan project. It is not affiliated with, endorsed by or
sponsored by Lucasfilm, Disney, Nintendo or the original game's other rights holders.

Provide your own lawfully obtained ROM of the supported release. Do not upload ROMs or extracted
game assets to this repository or its issues. The original game and its content belong to their
respective owners.

## Project

Built with N64Recomp, N64ModernRuntime, RecompFrontend and RT64.

[Report a bug](https://github.com/riseio/NowThisIsPodRacing/issues/new) and include the build
version and steps to reproduce it.
