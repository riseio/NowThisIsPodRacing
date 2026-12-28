#include "local_aot.hpp"
#include "librecomp/overlays.hpp"
#include "librecomp/mods.hpp"
#include "core/ui_context.h"
#include "recomp_data.h"
#include "recomp_support.h"

void register_racer_game() {
    const auto& game = racer::local_aot::module();
    recomp::overlays::register_overlays(
        {game.cpu.sections, game.cpu.section_count, game.cpu.total_sections},
        {game.cpu.overlays, game.cpu.overlay_count});
    recomp::overlays::register_patches(game.patch_image, game.patch_image_size, game.patch_sections, game.patch_section_count);
    recomp::overlays::register_base_exports(game.exports);
    recomp::overlays::register_base_events(game.events);
    recomp::overlays::register_manual_patch_symbols(game.manual_symbols);
    recomp::overlays::register_base_export("recomp_get_target_aspect_ratio", recomp_get_target_aspect_ratio);
    recomp::overlays::register_base_export("recomp_get_target_hud_aspect_ratio", recomp_get_target_hud_aspect_ratio);
    recomp::overlays::register_base_export("recomp_get_window_resolution", recomp_get_window_resolution);
    recomp::overlays::register_base_export("recomp_get_resolution_scale", recomp_get_resolution_scale);
    recomp::overlays::register_base_export("recomp_get_framebuffer_scale", recomp_get_framebuffer_scale);
    recomp::overlays::register_base_export("recomp_get_target_framerate", recomp_get_target_framerate);
    recompui::register_ui_exports();
    recomputil::register_data_api_exports();
}
