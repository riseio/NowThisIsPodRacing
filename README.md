# Now This Is Pod Racing

A native PC and Steam Deck port of the N64 version of **Star Wars Episode I: Racer**, with
widescreen support, high refresh rates, online multiplayer and optional modern lighting and weather.

**This is an early release for feedback, so expect to find some issues. Please report them and I will get to them.**

## Download and play

Windows and Linux builds are available from [Releases](https://github.com/riseio/NowThisIsPodRacing/releases).
You need your own **(USA), revision 0** N64 ROM. The downloads contain
no ROM, derived code or extracted game assets.

- **Windows:** put `NowThisIsPodRacing-Portable.exe` in its own folder and run it. There is nothing to install.
  The Windows build is still [0.4.0](https://github.com/riseio/NowThisIsPodRacing/releases/tag/NowThisIsPodRacing_0.4.0),
  without random weather and time, Detailed models, Surface detail and Glow.
- **Linux / Steam Deck:** put the AppImage in its own folder, make it executable and run it.
  On a Steam Deck, add it to Steam as a non-Steam game and use the **Gamepad** layout.

Choose your ROM on the first launch. The game is then prepared from it, which takes a minute or so
(longer on a Steam Deck) and needs about 700 MB of free space. This happens once and works offline.
After that the game goes straight to the main menu.

Saves, settings and mods are kept in the `user` folder beside the game. Keep that folder
when updating or moving it.

## Enhancements

- Widescreen and ultrawide support, with menus and a HUD that fit.
- Resolutions up to 8K and interpolated rendering for high refresh rate displays.
- Modern lighting with moving suns, shadows and a full day and night cycle.
- Rain, snow, sandstorms and thunderstorms.
- New weather and a new time of day for each race.
- Rounder pods, pilots and shop parts, and a complete pod for every opponent.
- Online races and championships for up to 12 players, plus local split-screen.
- Every racer is available from the start.
- A dedicated boost button, and optional twin-stick style control of each engine.
- Sharper fonts, and button prompts that follow your own bindings.
- Mod support for new racers, tracks and textures. Put mods in `user/mods`.

## Options

Weather, Surface detail, Glow, Effects, Ambient occlusion and Volumetric effects need Lighting on.

| Setting | Default | What it does |
| --- | --- | --- |
| Lighting | On | Modern lighting with the time of day. Off is the original N64 look. |
| Weather | Random | New for each race, the weather of each planet, or always rain, snow or a sandstorm. |
| Detailed models | On | Rounder pods, pilots and shop parts, and complete opponents. |
| Surface detail | On | Relief on rock, sand and walls, and reflections on pod paint. |
| Glow | On | A soft glow around flames, energy binders and lamps. |
| Effects | Enhanced | Improved engine flames, energy binders, water and lava. |
| Ambient occlusion | Medium | Soft shadowing under overhangs and along walls. |
| Volumetric effects | Low | Sunlit haze, with light shafts on Medium and High. |
| Remove distance fog | Off | Clears the fog in races. |
| Extended draw distance | On | Draws the course up to four times further away. |
| Motion blur / Depth of field | Low / Half | Camera effects during races. |
| Race starting time | Random | New for each race, or always night, dawn, morning, noon, evening or dusk. |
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

## Controls

| Action | Keyboard | Controller / Steam Deck |
| --- | --- | --- |
| Steer | A / D | Left stick |
| Nose down / up | W / S | Left stick |
| Accelerate, confirm | Space | A |
| Air brake, back | Left Shift | X |
| Boost | F | B |
| Slide | Z | L2 |
| Repair (hold), taunt (double tap) | R | R2 |
| Lean left / right | Q / E | L1 / R1 |
| Change camera / look behind | Up / Down arrow | Y / R3 |
| Lighting on or off | ` (backtick) | View |
| Pause | Enter | Menu |
| Settings | Escape | R4 |
| Fullscreen | F11 | |

Everything can be remapped under **Controls** in the settings. Twin engines mode uses U / O, or
controller buttons of your choice, for the thrust of each engine.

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
