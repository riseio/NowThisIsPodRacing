#include "game_options.h"
#include "recompui/config.h"
#include "recompui/recompui.h"
#include "recompinput/profiles.h"
#include "recompinput/input_state.h"
#include "librecomp/game.hpp"
#include "elements/ui_container.h"
#include "elements/ui_label.h"
#include "elements/ui_select.h"
#include <chrono>
#include <algorithm>
#include <array>
#include <cctype>
#include <string>
#include <tuple>
#include <utility>
#include <vector>
#include <atomic>
#include <ctime>
#include <fstream>
#include "audio.hpp"

namespace racer {
namespace {
std::array<std::atomic<unsigned int>, RACER_OPTION_COUNT> values{};
std::atomic<unsigned int> imported_audio_mask{}, native_audio_levels{};

using ControllerLayout = std::vector<std::pair<recompinput::GameInput, std::vector<recompinput::InputField>>>;
const ControllerLayout &controller_layout() {
    using namespace recompinput;
    static const ControllerLayout layout={
        {GameInput::L,{InputField::controller_digital(SDL_CONTROLLER_BUTTON_LEFTSTICK)}},
        {GameInput::C_LEFT,{InputField::controller_digital(SDL_CONTROLLER_BUTTON_LEFTSHOULDER),
            InputField::controller_analog(SDL_CONTROLLER_AXIS_RIGHTX,false)}},
        {GameInput::C_RIGHT,{InputField::controller_digital(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER),
            InputField::controller_analog(SDL_CONTROLLER_AXIS_RIGHTX,true)}},
        {GameInput::C_UP,{InputField::controller_digital(SDL_CONTROLLER_BUTTON_NORTH),
            InputField::controller_analog(SDL_CONTROLLER_AXIS_RIGHTY,false)}},
        {GameInput::C_DOWN,{InputField::controller_digital(SDL_CONTROLLER_BUTTON_RIGHTSTICK),
            InputField::controller_analog(SDL_CONTROLLER_AXIS_RIGHTY,true)}},
        {GameInput::CUSTOM_0,{InputField::controller_digital(SDL_CONTROLLER_BUTTON_EAST)}},
        {GameInput::TOGGLE_MENU,{InputField::controller_digital(SDL_CONTROLLER_BUTTON_PADDLE1)}},
    };
    return layout;
}
const ControllerLayout &keyboard_layout() {
    using namespace recompinput;
    static const ControllerLayout layout={
        {GameInput::R,{InputField::keyboard(SDL_SCANCODE_R)}},
        {GameInput::Z,{InputField::keyboard(SDL_SCANCODE_Z)}},
        {GameInput::L,{}},
        {GameInput::C_LEFT,{InputField::keyboard(SDL_SCANCODE_Q),InputField::keyboard(SDL_SCANCODE_LEFT)}},
        {GameInput::C_RIGHT,{InputField::keyboard(SDL_SCANCODE_E),InputField::keyboard(SDL_SCANCODE_RIGHT)}},
    };
    return layout;
}
const ControllerLayout &previous_controller_layout() {
    using namespace recompinput;
    static const ControllerLayout layout={
        {GameInput::L,{InputField::controller_digital(SDL_CONTROLLER_BUTTON_LEFTSHOULDER)}},
        {GameInput::C_LEFT,{InputField::controller_analog(SDL_CONTROLLER_AXIS_RIGHTX,false),
            InputField::controller_digital(SDL_CONTROLLER_BUTTON_NORTH)}},
        {GameInput::C_RIGHT,{InputField::controller_analog(SDL_CONTROLLER_AXIS_RIGHTX,true),
            InputField::controller_digital(SDL_CONTROLLER_BUTTON_EAST)}},
        {GameInput::C_UP,{InputField::controller_analog(SDL_CONTROLLER_AXIS_RIGHTY,false),
            InputField::controller_digital(SDL_CONTROLLER_BUTTON_RIGHTSTICK)}},
        {GameInput::C_DOWN,{InputField::controller_analog(SDL_CONTROLLER_AXIS_RIGHTY,true),
            InputField::controller_digital(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER)}},
        {GameInput::CUSTOM_0,{}},
        {GameInput::TOGGLE_MENU,{InputField::controller_digital(SDL_CONTROLLER_BUTTON_PADDLE2)}},
    };
    return layout;
}

void update_options() {
    const auto& config = recompui::config::get_general_config();
    values[RACER_OPTION_REPLAY_PRIZE].store(
        std::get<uint32_t>(config.get_option_value("replay_prize")), std::memory_order_relaxed);
    values[RACER_OPTION_DEDICATED_BOOST].store(1, std::memory_order_relaxed);
    values[RACER_OPTION_TWIN_ENGINES].store(
        std::get<uint32_t>(config.get_option_value("steering_mode")), std::memory_order_relaxed);
    values[RACER_OPTION_TWIN_ENGINES_P2].store(
        std::get<uint32_t>(config.get_option_value("steering_mode_p2")), std::memory_order_relaxed);
    values[RACER_OPTION_ADVANCED_SPECS].store(
        std::get<bool>(config.get_option_value("advanced_specs")), std::memory_order_relaxed);
    values[RACER_OPTION_EXTRA_DROIDS].store(
        std::get<bool>(config.get_option_value("extra_droids")), std::memory_order_relaxed);
    values[RACER_OPTION_JUNKYARD_DETAILS].store(
        std::get<bool>(config.get_option_value("junkyard_details")), std::memory_order_relaxed);
    values[RACER_OPTION_LEADERBOARD].store(
        std::get<uint32_t>(config.get_option_value("leaderboard")), std::memory_order_relaxed);
    values[RACER_OPTION_CLEAR_FONTS].store(
        1, std::memory_order_relaxed);
    values[RACER_OPTION_DIFFICULTY].store(
        std::get<uint32_t>(config.get_option_value("difficulty")), std::memory_order_relaxed);
    values[RACER_OPTION_START_MINUTE].store(
        std::get<uint32_t>(config.get_option_value("lighting_start_minute")), std::memory_order_relaxed);
    values[RACER_OPTION_DAY_SECONDS].store(
        std::get<uint32_t>(config.get_option_value("lighting_day_seconds")), std::memory_order_relaxed);
    values[RACER_OPTION_AI_LEVEL_MILLI].store(
        static_cast<unsigned int>(std::clamp(std::get<double>(config.get_option_value("ai_level")),0.0,10.0)*1000.0+.5),std::memory_order_relaxed);
    values[RACER_OPTION_AI_SPREAD_MILLI].store(
        static_cast<unsigned int>(std::clamp(std::get<double>(config.get_option_value("ai_spread")),0.0,200.0)*1000.0+.5),std::memory_order_relaxed);
}
}

unsigned int game_option(unsigned int option) {
    if(option==RACER_OPTION_LOCAL_MINUTE) {
        const auto now=std::time(nullptr);std::tm local{};
#ifdef _WIN32
        localtime_s(&local,&now);
#else
        localtime_r(&now,&local);
#endif
        return unsigned(local.tm_hour*60+local.tm_min);
    }
    return option < values.size() ? values[option].load(std::memory_order_relaxed) : 0;
}

float game_action(int player, unsigned int action) {
    if (action >= RACER_ACTION_COUNT) return 0.0f;
    return recompinput::profiles::get_game_input(player,
        recompinput::GameInput(int(recompinput::GameInput::CUSTOM_0) + action));
}

void initialize_audio_options() {
    auto& config = recompui::config::get_config(recompui::config::sound::id);
    unsigned int mask=0;
    std::string saved_device;
    std::ifstream file(recomp::get_config_path()/"sound.json");
    if(file) {
        auto saved=nlohmann::json::parse(file,nullptr,false);
        if(saved.is_object()) {
            if(saved.contains("output_device") && saved["output_device"].is_string())
                saved_device=saved["output_device"].get<std::string>();
            if(saved.contains("native_volume_import_mask")) {
                if(saved["native_volume_import_mask"].is_number_unsigned() && saved["native_volume_import_mask"]<=3u)
                    mask=saved["native_volume_import_mask"].get<unsigned int>();
            } else {
                if(saved.contains("music_volume"))mask|=1;
                if(saved.contains("sfx_volume"))mask|=2;
            }
        }
    }
    imported_audio_mask.store(mask,std::memory_order_relaxed);
    config.add_number_option("native_volume_import_mask","Native volume migration","",0,3,1,0,false,double(mask),true);
    config.add_percent_number_option("music_volume","Music volume","",100);
    config.add_percent_number_option("sfx_volume","Sound effects volume","",100);
    std::vector<recomp::config::ConfigOptionEnumOption> devices;
    for(const auto &device:audio::output_devices())devices.push_back({device.id,device.name});
    auto same_key=[](const std::string &a,const std::string &b) {
        return a.size()==b.size() && std::equal(a.begin(),a.end(),b.begin(),[](unsigned char x,unsigned char y){return std::tolower(x)==std::tolower(y);});
    };
    if(!saved_device.empty() && std::none_of(devices.begin(),devices.end(),[&](const auto &d){return same_key(d.key,saved_device);})) {
        uint32_t id=2166136261u;for(const unsigned char c:saved_device)id=(id^c)*16777619u;
        if(id && std::none_of(devices.begin(),devices.end(),[&](const auto &d){return d.value==id;}))
            devices.push_back({id,saved_device});
    }
    config.add_enum_option("output_device","Audio output device","",devices,0u);
    for(auto [key,option]:std::array{
        std::pair{"music_volume",RACER_OPTION_MUSIC_VOLUME},
        std::pair{"sfx_volume",RACER_OPTION_SFX_VOLUME}}) {
        const unsigned int bit=option==RACER_OPTION_MUSIC_VOLUME?1u:2u;
        config.add_option_change_callback(key,[option,bit](auto value,auto,auto context){
            if(context==recomp::config::OptionChangeContext::Temporary)return;
            if(context==recomp::config::OptionChangeContext::Permanent) {
                unsigned int mask=imported_audio_mask.fetch_or(bit,std::memory_order_relaxed)|bit;
                recompui::config::get_sound_config().update_option_value("native_volume_import_mask",double(mask));
            }
            unsigned int level=(imported_audio_mask.load(std::memory_order_relaxed)&bit)?
                unsigned(std::clamp(std::get<double>(value),0.0,100.0)+.5):RACER_VOLUME_IMPORT_PENDING;
            values[option].store(level,std::memory_order_relaxed);
        });
    }
    config.add_option_change_callback("output_device",[](auto value,auto previous,auto context){
        if(context==recomp::config::OptionChangeContext::Temporary)return;
        if(!audio::select_output_device(std::get<uint32_t>(value))) {
            auto &sound=recompui::config::get_sound_config();
            sound.update_option_value("output_device",previous);
            recompui::message_box("The selected audio device could not be opened. The previous output is still active.");
        }
    });
    config.add_enum_option("race_music", "Race music",
        "Play music on the final lap or throughout the race.",
        {{0u,"Original"},{1u,"Full race"}},0u);
    config.add_enum_option("watto_chatter", "Watto in the shop",
        "Keep Watto's comments, hear fewer of them, or silence him while shopping.",
        {{0u,"Original"},{1u,"Reduced Chatter"},{2u,"Silent Shopping"}},0u);
    for (auto [key, option] : std::array{
            std::pair{"race_music",RACER_OPTION_RACE_MUSIC},
            std::pair{"watto_chatter",RACER_OPTION_WATTO_CHATTER}}) {
        config.add_option_change_callback(key,[option](auto current, auto, auto context) {
            if(context!=recomp::config::OptionChangeContext::Temporary)
                values[option].store(std::get<uint32_t>(current),std::memory_order_relaxed);
        });
    }
}

void import_native_audio_levels(unsigned int music,unsigned int effects) {
    const unsigned int override_flag=(music&0x100u)?0x20000u:0u;music&=~0x100u;
    if(music<=255 && effects<=255)
        native_audio_levels.store(0x10000u|override_flag|(music<<8)|effects,std::memory_order_release);
}
void update_audio_options() {
    unsigned int levels=native_audio_levels.exchange(0,std::memory_order_acq_rel);
    if(!(levels&0x10000u))return;
    if(recompui::is_context_shown(recompui::config::get_config_context_id())) {
        unsigned int expected=0;native_audio_levels.compare_exchange_strong(expected,levels,std::memory_order_acq_rel);
        return;
    }
    auto& config=recompui::config::get_sound_config();
    unsigned int mask=imported_audio_mask.load(std::memory_order_relaxed);
    if(levels&0x20000u)mask=0;
    auto import=[&](const char* key,unsigned int option,unsigned int bit,unsigned int native) {
        if(mask&bit)return;
        unsigned int percent=(native*100+127)/255;
        config.update_option_value(key,double(percent));
        values[option].store(percent,std::memory_order_relaxed);
        imported_audio_mask.fetch_or(bit,std::memory_order_relaxed);
    };
    import("music_volume",RACER_OPTION_MUSIC_VOLUME,1,(levels>>8)&255);
    import("sfx_volume",RACER_OPTION_SFX_VOLUME,2,levels&255);
    unsigned int completed=imported_audio_mask.load(std::memory_order_relaxed);
    if(mask!=completed) {
        config.update_option_value("native_volume_import_mask",double(completed));
        if(!config.save_config())recompui::message_box("Sound settings could not be saved. The current output remains active.");
    }
}

void initialize_controls_tab() {
    recompui::config::create_controls_tab(recompui::config::controls::tab_name,
        [](recompui::ContextId context, recompui::Element *parent) {
            using namespace recompui;
            parent->set_flex_direction(FlexDirection::Column);
            auto *header = context.create_element<Container>(parent, FlexDirection::Row, JustifyContent::FlexStart);
            header->set_align_items(AlignItems::Center);
            header->set_flex_shrink(0);
            header->set_width(100.0f, Unit::Percent);
            header->set_gap(24.0f);
            header->set_padding(12.0f);
            for (int player=0; player<2; ++player) {
                const std::string key=player ? "steering_mode_p2" : "steering_mode";
                auto *row = context.create_element<Container>(header, FlexDirection::Row, JustifyContent::FlexStart);
                row->set_align_items(AlignItems::Center);
                row->set_flex_grow(1);
                row->set_flex_shrink(1);
                row->set_width(50.0f, Unit::Percent);
                row->set_gap(16.0f);
                context.create_element<Label>(row, player ? "Player 2 steering" : "Player 1 steering", theme::Typography::LabelMD);
                auto &config = recompui::config::get_general_config();
                auto *mode = context.create_element<Select>(row,
                    std::vector<SelectOption>{{"Standard", "standard"}, {"Twin engines", "twin"}},
                    std::get<uint32_t>(config.get_option_value(key)) ? "twin" : "standard");
                mode->get_parent()->set_width(240.0f);
                mode->get_parent()->set_flex_shrink(0);
                mode->add_change_callback([key](SelectOption &option, int) {
                    auto &settings = recompui::config::get_general_config();
                    settings.update_option_value(key, uint32_t(option.value == "twin"));
                    settings.save_config();
                });
            }
        });
}

void initialize_game_options() {
    auto& graphics = recompui::config::get_graphics_config();
    graphics.add_bool_option("modern_lighting", "Lighting",
        "Light the course and vehicles using the selected time of day. Assign Lighting in Controls to switch while playing.", true);
    graphics.add_bool_option("remove_distance_fog", "Remove distance fog",
        "Clear distance fog in races.", false);
    graphics.add_bool_option("extended_draw_distance", "Extended draw distance",
        "Draw the course up to four times as far away. Increases graphics workload.", true);
    graphics.add_bool_option("smooth_models", "Detailed models",
        "Round pods, pilots and shop parts instead of drawing a few flat faces. From the next race on, every opponent also has a complete pod with its cockpit, cables, damage, smoke and flames.", true);
    graphics.add_bool_option("surface_detail", "Surface detail",
        "Relief and fine grain on rock, sand and walls, and the sky's reflection on the pods' paint. Used with Lighting.", true);
    graphics.add_bool_option("glow", "Glow",
        "A soft glow around engine flames, energy binders, lamps and sparks at night, in tunnels and in bad weather. Used with Lighting.", true);
    graphics.add_enum_option("ambient_occlusion", "Ambient occlusion",
        "Soft shadowing from the surrounding course in crevices, at wall bases and under overhangs. Used with Lighting.",
        {{0u, "Off"}, {1u, "Low"}, {2u, "Medium"}, {3u, "High"}}, 2u);
    graphics.add_enum_option("volumetric_effects", "Volumetric effects",
        "Sunlit haze (Low) and light shafts through the air (Medium/High). Used with Lighting; Remove distance fog also clears the haze.",
        {{0u, "Off"}, {1u, "Low"}, {2u, "Medium"}, {3u, "High"}}, 1u);
    graphics.add_enum_option("motion_blur", "Motion blur",
        "Blur the scenery with camera motion during races. Low suits most players; High is a longer shutter.",
        {{0u, "Off"}, {1u, "Low"}, {2u, "High"}}, 1u);
    graphics.add_enum_option("effects", "Effects",
        "Enhanced: shader-driven engine flames, energy binders, water and lava. Used with Lighting.",
        {{0u, "Original"}, {1u, "Enhanced"}}, 1u);
    graphics.add_enum_option("weather", "Weather",
        "Random draws clear skies, rain, snow or a sandstorm for each race, on any course. "
        "Planet climate keeps to each planet's own weather: sandstorms on Tatooine and Mon Gazza, snow on Ando Prime, "
        "rain and thunderstorms on Aquilaris, Baroonda, Malastare and Ord Ibanna. "
        "Rain, Snow and Sandstorm hold that weather on every course. Off keeps fair-weather clouds only. "
        "Remove distance fog also clears rain and snow mist. Used with Lighting.",
        {{0u, "Off"}, {1u, "Dynamic", "Random"}, {5u, "Climate", "Planet climate"}, {2u, "Rain"}, {3u, "Snow"}, {4u, "Sandstorm"}}, 1u);
    graphics.add_enum_option("depth_of_field", "Depth of field",
        "Soften distant scenery during races. The course ahead stays sharp; blur begins far down the track. Half is a subtler blur.",
        {{0u, "Off"}, {2u, "Half"}, {1u, "On"}}, 2u);
    graphics.add_bool_option("modern_visuals_initialized", "", "", false, true);
    for (auto [key, option] : std::array{
            std::pair{"modern_lighting", RACER_OPTION_MODERN_LIGHTING},
            std::pair{"remove_distance_fog", RACER_OPTION_REMOVE_FOG},
            std::pair{"extended_draw_distance", RACER_OPTION_EXTENDED_DRAW_DISTANCE},
            std::pair{"smooth_models", RACER_OPTION_SMOOTH_MODELS},
            std::pair{"surface_detail", RACER_OPTION_SURFACE_DETAIL},
            std::pair{"glow", RACER_OPTION_GLOW}}) {
        graphics.add_option_change_callback(key, [option](auto current, auto, auto context) {
            if (context != recomp::config::OptionChangeContext::Temporary)
                values[option].store(std::get<bool>(current), std::memory_order_relaxed);
        });
    }
    for (auto [key, option] : std::array{
            std::pair{"ambient_occlusion", RACER_OPTION_AMBIENT_OCCLUSION},
            std::pair{"volumetric_effects", RACER_OPTION_VOLUMETRICS},
            std::pair{"motion_blur", RACER_OPTION_MOTION_BLUR},
            std::pair{"depth_of_field", RACER_OPTION_DEPTH_OF_FIELD},
            std::pair{"effects", RACER_OPTION_EFFECTS},
            std::pair{"weather", RACER_OPTION_WEATHER}}) {
        graphics.add_option_change_callback(key, [option](auto current, auto, auto context) {
            if (context != recomp::config::OptionChangeContext::Temporary)
                values[option].store(std::get<uint32_t>(current), std::memory_order_relaxed);
        });
    }
    auto& config = recompui::config::get_general_config();
    config.add_enum_option("replay_prize", "Completed race prizes",
        "Earn a percentage of the placing prize when replaying completed tournament races.",
        {{0u, "Off"}, {25u, "25%"}, {50u, "50%"}, {75u, "75%"}}, 0u);
    config.add_enum_option("steering_mode", "Steering mode",
        "Steer normally or control each engine's thrust separately. Assign engine bindings in Controls.",
        {{0u, "Standard"}, {1u, "Twin engines"}}, 0u, true);
    config.add_enum_option("steering_mode_p2", "Player 2 steering mode",
        "Choose standard or independent engine steering for Player 2.",
        {{0u, "Standard"}, {1u, "Twin engines"}}, 0u, true);
    config.add_bool_option("advanced_specs", "Advanced pod specifications",
        "Show additional pod statistics, including boost, heat, damage resistance and pod size.", false);
    config.add_bool_option("extra_droids", "Seven pit droids",
        "Buy three additional repair droids, one for each remaining upgrade category.", false);
    config.add_bool_option("junkyard_details", "Junkyard economics and preview",
        "Compare part condition, performance, repair potential and trade-in value before buying.", false);
    config.add_enum_option("leaderboard", "Competitive leaderboard",
        "Show positions, names and time gaps in the bottom-left corner. Multiplayer lists only the human players. Nearby follows your position; Full shows everyone.",
        {{0u,"Off"},{1u,"Nearby"},{2u,"Full"}},0u);
    config.add_bool_option("clear_fonts", "", "",true,true);
    config.add_enum_option("difficulty", "Opponent difficulty",
        "Balanced keeps a close field at the selected course speed. Original retains retail tuning. Custom exposes AI Level and Spread.",
        {{4u,"Balanced"},{0u,"Original"},{1u,"Competitive"},{2u,"Expert"},{3u,"Custom"}},4u,true);
    config.add_number_option("ai_level","AI Level",
        "Higher values make opponents faster. Applies to Custom difficulty.",
        0.0,10.0,.01,2,false,1.2,true);
    config.add_enum_option("lighting_start_minute", "Race starting time",
        "Choose the next race's time of day. Random draws a new one for each race. The host chooses this in online races.",
        {{1440u,"Random"},{0u,"Night"},{360u,"Dawn"},{540u,"Morning"},{720u,"Noon"},{1020u,"Evening"},{1080u,"Dusk"}},1440u,true);
    config.add_enum_option("lighting_day_seconds", "24-hour lighting cycle",
        "Choose the length of a full day. Paused keeps the selected time of day.",
        {{0u,"Paused"},{300u,"5 minutes"},{600u,"10 minutes"},{1200u,"20 minutes"},{3600u,"60 minutes"},{86400u,"Real time"}},600u,true);
    config.add_bool_option("lighting_binding_initialized", "", "", false, true);
    config.add_bool_option("menu_paddle_binding_initialized", "", "", false, true);
    config.add_bool_option("lighting_select_binding_initialized", "", "", false, true);
    config.add_bool_option("repair_binding_initialized", "", "", false, true);
    config.add_bool_option("keyboard_lean_binding_initialized", "", "", false, true);
    config.add_bool_option("controller_layout_initialized", "", "", false, true);
    config.add_bool_option("gameplay_options_migrated", "", "", false, true);
    config.add_bool_option("random_time_initialized", "", "", false, true);
    config.add_number_option("ai_spread","AI Spread",
        "Lower values keep opponents closer together. Applies to Custom difficulty.",
        0,200,1,0,false,5,true);
    config.add_option_hidden_dependency("ai_level","difficulty",0u,1u,2u,4u);
    config.add_option_hidden_dependency("ai_spread","difficulty",0u,1u,2u,4u);
    for(const char *key : {"replay_prize", "steering_mode", "steering_mode_p2", "advanced_specs",
            "extra_droids", "junkyard_details", "leaderboard", "difficulty", "ai_level", "ai_spread",
            "lighting_start_minute", "lighting_day_seconds"}) {
        config.add_option_change_callback(key, [](auto, auto, auto context) {
            if(context != recomp::config::OptionChangeContext::Temporary) update_options();
        });
    }
    using namespace recompinput;
    set_game_input_name(GameInput::Y_AXIS_POS, "Nose down / boost (stick up)");
    set_game_input_description(GameInput::Y_AXIS_POS, "Tilts the nose down. Push up while accelerating to charge a boost. Also moves up in menus.");
    set_game_input_name(GameInput::Y_AXIS_NEG, "Nose up (stick down)");
    set_game_input_description(GameInput::Y_AXIS_NEG, "Tilts the nose up. Also moves down in menus.");
    set_game_input_name(GameInput::X_AXIS_NEG, "Steer left");
    set_game_input_description(GameInput::X_AXIS_NEG, "Steers left. Also moves left in menus.");
    set_game_input_name(GameInput::X_AXIS_POS, "Steer right");
    set_game_input_description(GameInput::X_AXIS_POS, "Steers right. Also moves right in menus.");
    set_game_input_name(GameInput::A, "Accelerate / select");
    set_game_input_description(GameInput::A, "N64 A. Hold to accelerate; when the boost is charged, tap it to boost. Selects in menus.");
    set_game_input_name(GameInput::B, "Air brake / back");
    set_game_input_description(GameInput::B, "N64 B. Slows the pod with its air brakes. Goes back in menus.");
    set_game_input_name(GameInput::Z, "Slide");
    set_game_input_description(GameInput::Z, "N64 Z. Hold while turning to slide through tight corners.");
    set_game_input_name(GameInput::L, "N64 L (no race action)");
    set_game_input_description(GameInput::L, "N64 L. Racer does not use it while racing.");
    set_game_input_name(GameInput::R, "Repair (hold) / taunt");
    set_game_input_description(GameInput::R, "N64 R. Hold to repair your engines with your pit droids; tap twice to taunt.");
    set_game_input_name(GameInput::START, "Pause / done");
    set_game_input_description(GameInput::START, "N64 Start. Pauses the race, skips the race intro and finishes name entry.");
    set_game_input_name(GameInput::C_UP, "Change camera");
    set_game_input_description(GameInput::C_UP, "N64 C-Up. Cycles the race camera views.");
    set_game_input_name(GameInput::C_DOWN, "Look behind");
    set_game_input_description(GameInput::C_DOWN, "N64 C-Down. Hold to look behind your pod.");
    set_game_input_name(GameInput::C_LEFT, "Lean left");
    set_game_input_description(GameInput::C_LEFT, "N64 C-Left. Rolls the pod onto its left side to fit through narrow gaps.");
    set_game_input_name(GameInput::C_RIGHT, "Lean right");
    set_game_input_description(GameInput::C_RIGHT, "N64 C-Right. Rolls the pod onto its right side to fit through narrow gaps.");
    for(auto [input,name] : std::array{std::pair{GameInput::DPAD_UP,"Menu up (D-pad)"},
            std::pair{GameInput::DPAD_DOWN,"Menu down (D-pad)"},std::pair{GameInput::DPAD_LEFT,"Menu left (D-pad)"},
            std::pair{GameInput::DPAD_RIGHT,"Menu right (D-pad)"}}) {
        set_game_input_name(input,name);
        set_game_input_description(input,"N64 D-pad. Navigates menus like the stick; no race action.");
    }
    for(const auto &[input,fields] : keyboard_layout())
        set_default_mapping_for_keyboard(input,fields);
    for(const auto &[input,fields] : controller_layout())
        set_default_mapping_for_controller(input,fields);
    set_game_input_name(GameInput::CUSTOM_0, "Boost");
    set_game_input_description(GameInput::CUSTOM_0, "Hold while accelerating to charge and boost. Leave unassigned to use the original boost controls (push up while accelerating, then tap accelerate).");
    set_game_input_disabled(GameInput::CUSTOM_0, false);
    set_default_mapping_for_keyboard(GameInput::CUSTOM_0, {InputField::keyboard(SDL_SCANCODE_F)});
    set_game_input_name(GameInput::CUSTOM_1, "Left engine thrust");
    set_game_input_description(GameInput::CUSTOM_1, "Left engine acceleration in Twin engines mode.");
    set_game_input_disabled(GameInput::CUSTOM_1, false);
    set_default_mapping_for_keyboard(GameInput::CUSTOM_1, {InputField::keyboard(SDL_SCANCODE_U)});
    set_game_input_name(GameInput::CUSTOM_2, "Right engine thrust");
    set_game_input_description(GameInput::CUSTOM_2, "Right engine acceleration in Twin engines mode.");
    set_game_input_disabled(GameInput::CUSTOM_2, false);
    set_default_mapping_for_keyboard(GameInput::CUSTOM_2, {InputField::keyboard(SDL_SCANCODE_O)});
    set_game_input_disabled(GameInput::CUSTOM_3, true);
    set_game_input_name(GameInput::CUSTOM_4, "Lighting");
    set_game_input_description(GameInput::CUSTOM_4, "Switch between original and enhanced lighting.");
    set_game_input_disabled(GameInput::CUSTOM_4, false);
    set_default_mapping_for_keyboard(GameInput::CUSTOM_4, {InputField::keyboard(SDL_SCANCODE_GRAVE)});
    set_default_mapping_for_controller(GameInput::CUSTOM_4, {InputField::controller_digital(SDL_CONTROLLER_BUTTON_BACK)});
    set_game_input_disabled(GameInput::CUSTOM_5, true);
    set_game_input_disabled(GameInput::CUSTOM_6, true);
    set_game_input_disabled(GameInput::CUSTOM_7, true);
    set_default_mapping_for_controller(GameInput::TOGGLE_MENU,{
        InputField::controller_digital(SDL_CONTROLLER_BUTTON_PADDLE1)});
}
void migrate_game_options() {
    auto saved=[](const char *name) {
        const auto path=recomp::get_config_path()/name;
        for(const auto &candidate : {path, std::filesystem::path(path.string()+".bak")}) {
            std::ifstream file(candidate);
            if(!file)continue;
            auto json=nlohmann::json::parse(file,nullptr,false);
            if(json.is_object())return json;
        }
        return nlohmann::json::object();
    };
    auto general=saved("general.json");
    const bool hasDifficulty=general.contains("difficulty");
    if(general.contains("gameplay_options_migrated") && general["gameplay_options_migrated"]==true)return;
    const auto legacy=saved("gameplay.json");
    if(legacy.empty())return;
    auto graphics=saved("graphics.json");
    if(!graphics.contains("modern_lighting") && legacy.contains("modern_lighting")) {
        graphics["modern_lighting"]=legacy["modern_lighting"];
        if(!recompui::config::get_graphics_config().save_config_json(graphics))return;
    }
    for(const char *key : {"replay_prize", "steering_mode", "steering_mode_p2", "advanced_specs",
            "extra_droids", "junkyard_details", "leaderboard", "difficulty", "ai_level", "ai_spread",
            "lighting_start_minute", "lighting_day_seconds", "clear_fonts",
            "lighting_binding_initialized", "menu_paddle_binding_initialized"})
        if(!general.contains(key) && legacy.contains(key))general[key]=legacy[key];
    if(!hasDifficulty && general.contains("difficulty") && general["difficulty"]=="Original")
        general["difficulty"]="Balanced";
    general["gameplay_options_migrated"]=true;
    recompui::config::get_general_config().save_config_json(general);
}
void update_game_options() {
    using namespace recompinput;
    static bool held=false,armed=true;
    static std::chrono::steady_clock::time_point lighting_save_due{};
    if(game_input_disabled() || all_input_disabled()) {held=false;armed=false;}
    if(lighting_save_due!=std::chrono::steady_clock::time_point{} && std::chrono::steady_clock::now()>=lighting_save_due) {
        lighting_save_due={};
        recompui::config::get_graphics_config().save_config();
    }
    if(game_input_disabled() || all_input_disabled()) return;
    const bool pressed=game_action(0,RACER_ACTION_LIGHTING)>.5f;
    if(!pressed)armed=true;
    if(pressed && !held && armed) {
        auto &graphics=recompui::config::get_graphics_config();
        graphics.update_option_value("modern_lighting",!std::get<bool>(graphics.get_option_value("modern_lighting")));
        graphics.apply_option_value("modern_lighting");
        lighting_save_due=std::chrono::steady_clock::now()+std::chrono::seconds(2);
    }
    held=pressed;
    if(lighting_save_due!=std::chrono::steady_clock::time_point{} && std::chrono::steady_clock::now()>=lighting_save_due) {
        lighting_save_due={};
        recompui::config::get_graphics_config().save_config();
    }
}
static void initialize_modern_visuals() {
    auto &graphics=recompui::config::get_graphics_config();
    if(!std::get<bool>(graphics.get_option_value("modern_visuals_initialized"))) {
        auto change=[&](const char *key,recomp::config::ConfigValueVariant from,recomp::config::ConfigValueVariant to) {
            if(graphics.get_option_value(key)!=from) return;
            graphics.update_option_value(key,to);
            graphics.apply_option_value(key);
        };
        change("modern_lighting",false,true);
        change("extended_draw_distance",false,true);
        change("effects",0u,1u);
        change("motion_blur",0u,1u);
        change("depth_of_field",0u,2u);
        graphics.update_option_value("modern_visuals_initialized",true);
        graphics.apply_option_value("modern_visuals_initialized");
        graphics.save_config();
    }
    auto &general=recompui::config::get_general_config();
    if(!std::get<bool>(general.get_option_value("random_time_initialized"))) {
        if(std::get<uint32_t>(general.get_option_value("lighting_start_minute"))==720)
            general.update_option_value("lighting_start_minute",uint32_t(1440));
        general.update_option_value("random_time_initialized",true);
        general.save_config();
    }
}
void migrate_game_input_profiles() {
    using namespace recompinput;
    initialize_modern_visuals();
    update_options();
    for(auto [key,option] : std::array{
            std::pair{"modern_lighting",RACER_OPTION_MODERN_LIGHTING},
            std::pair{"remove_distance_fog",RACER_OPTION_REMOVE_FOG},
            std::pair{"extended_draw_distance",RACER_OPTION_EXTENDED_DRAW_DISTANCE},
            std::pair{"smooth_models",RACER_OPTION_SMOOTH_MODELS},
            std::pair{"surface_detail",RACER_OPTION_SURFACE_DETAIL},
            std::pair{"glow",RACER_OPTION_GLOW}})
        values[option].store(std::get<bool>(recompui::config::get_graphics_config().get_option_value(key)),std::memory_order_relaxed);
    for(auto [key,option] : std::array{
            std::pair{"ambient_occlusion",RACER_OPTION_AMBIENT_OCCLUSION},
            std::pair{"volumetric_effects",RACER_OPTION_VOLUMETRICS},
            std::pair{"motion_blur",RACER_OPTION_MOTION_BLUR},
            std::pair{"depth_of_field",RACER_OPTION_DEPTH_OF_FIELD},
            std::pair{"effects",RACER_OPTION_EFFECTS},
            std::pair{"weather",RACER_OPTION_WEATHER}})
        values[option].store(std::get<uint32_t>(recompui::config::get_graphics_config().get_option_value(key)),std::memory_order_relaxed);
    {
        auto &sound=recompui::config::get_sound_config();
        const unsigned int mask=imported_audio_mask.load(std::memory_order_relaxed);
        for(auto [key,option,bit] : std::array{
                std::tuple{"music_volume",RACER_OPTION_MUSIC_VOLUME,1u},
                std::tuple{"sfx_volume",RACER_OPTION_SFX_VOLUME,2u}})
            values[option].store((mask&bit)?unsigned(std::clamp(std::get<double>(sound.get_option_value(key)),0.0,100.0)+.5):RACER_VOLUME_IMPORT_PENDING,std::memory_order_relaxed);
    }
    auto &config=recompui::config::get_general_config();
    if(!std::get<bool>(config.get_option_value("lighting_select_binding_initialized"))) {
        bool changed=false;
        const auto select=InputField::controller_digital(SDL_CONTROLLER_BUTTON_BACK);
        const auto r4=InputField::controller_digital(SDL_CONTROLLER_BUTTON_PADDLE1);
        for(int profile=0;profile<profiles::get_input_profile_count();++profile) {
            if(profiles::get_input_profile_device(profile)!=InputDevice::Controller || profiles::is_input_profile_custom(profile))continue;
            auto first=profiles::get_input_binding(profile,GameInput::TOGGLE_MENU,0);
            auto second=profiles::get_input_binding(profile,GameInput::TOGGLE_MENU,1);
            const auto l4=InputField::controller_digital(SDL_CONTROLLER_BUTTON_PADDLE2);
            if(first==select && (second==r4 || second==l4 || second.input_type==InputType::None)) {
                profiles::set_input_binding(profile,GameInput::TOGGLE_MENU,0,r4);
                profiles::set_input_binding(profile,GameInput::TOGGLE_MENU,1,{});changed=true;
            }
            bool empty=true,used=false;
            for(size_t binding=0;binding<num_bindings_per_input;++binding) {
                empty&=profiles::get_input_binding(profile,GameInput::CUSTOM_4,binding).input_type==InputType::None;
                for(unsigned int input=0;input<unsigned(GameInput::COUNT);++input)
                    if(GameInput(input)!=GameInput::CUSTOM_4 && profiles::get_input_binding(profile,GameInput(input),binding)==select)used=true;
            }
            if(empty && !used) {profiles::reset_input_binding(profile,InputDevice::Controller,GameInput::CUSTOM_4);changed=true;}
        }
        if(changed && !profiles::save_controls_config(recomp::get_config_path()/"controls.json"))return;
        config.update_option_value("lighting_select_binding_initialized",true);config.save_config();
    }
    if(!std::get<bool>(config.get_option_value("menu_paddle_binding_initialized"))) {
        bool changed=false;
        for(int profile=0;profile<profiles::get_input_profile_count();++profile) {
            if(profiles::get_input_profile_device(profile)!=InputDevice::Controller || profiles::is_input_profile_custom(profile))continue;
            auto first=profiles::get_input_binding(profile,GameInput::TOGGLE_MENU,0);
            auto second=profiles::get_input_binding(profile,GameInput::TOGGLE_MENU,1);
            if(first==InputField::controller_digital(SDL_CONTROLLER_BUTTON_BACK) && second.input_type==InputType::None) {
                profiles::set_input_binding(profile,GameInput::TOGGLE_MENU,1,InputField::controller_digital(SDL_CONTROLLER_BUTTON_PADDLE1));changed=true;
            }
        }
        if(changed && !profiles::save_controls_config(recomp::get_config_path()/"controls.json"))return;
        config.update_option_value("menu_paddle_binding_initialized",true);config.save_config();
    }
    if(!std::get<bool>(config.get_option_value("repair_binding_initialized"))) {
        bool changed=false;
        const auto q=InputField::keyboard(SDL_SCANCODE_Q),r_key=InputField::keyboard(SDL_SCANCODE_R);
        const int default_profile=profiles::get_sp_keyboard_profile_index();
        for(int profile=0;profile<profiles::get_input_profile_count();++profile) {
            if(profile!=default_profile)continue;
            if(profiles::get_input_profile_device(profile)!=InputDevice::Keyboard || profiles::is_input_profile_custom(profile))continue;
            if(profiles::get_input_binding(profile,GameInput::R,0)==r_key && profiles::get_input_binding(profile,GameInput::Z,0)==q) {
                profiles::set_input_binding(profile,GameInput::R,0,q);
                profiles::set_input_binding(profile,GameInput::Z,0,r_key);changed=true;
            }
        }
        if(changed && !profiles::save_controls_config(recomp::get_config_path()/"controls.json"))return;
        config.update_option_value("repair_binding_initialized",true);config.save_config();
    }
    if(!std::get<bool>(config.get_option_value("keyboard_lean_binding_initialized"))) {
        bool changed=false;
        const int default_profile=profiles::get_sp_keyboard_profile_index();
        for(int profile=0;profile<profiles::get_input_profile_count();++profile) {
            if(profile!=default_profile)continue;
            if(profiles::get_input_profile_device(profile)!=InputDevice::Keyboard || profiles::is_input_profile_custom(profile))continue;
            auto holds=[&](GameInput input,std::initializer_list<InputField> fields) {
                std::array<InputField,num_bindings_per_input> expected{};
                size_t index=0;
                for(const auto &field : fields) if(index<num_bindings_per_input) expected[index++]=field;
                for(size_t binding=0;binding<num_bindings_per_input;++binding)
                    if(!(profiles::get_input_binding(profile,input,binding)==expected[binding])) return false;
                return true;
            };
            const auto key=[](SDL_Scancode code) {return InputField::keyboard(code);};
            bool untouched=holds(GameInput::R,{key(SDL_SCANCODE_Q)}) && holds(GameInput::Z,{key(SDL_SCANCODE_R)}) &&
                (holds(GameInput::L,{key(SDL_SCANCODE_E)}) || holds(GameInput::L,{})) &&
                holds(GameInput::C_LEFT,{key(SDL_SCANCODE_LEFT)}) && holds(GameInput::C_RIGHT,{key(SDL_SCANCODE_RIGHT)});
            for(unsigned int input=0;untouched && input<unsigned(GameInput::COUNT);++input)
                for(size_t binding=0;binding<num_bindings_per_input;++binding)
                    if(profiles::get_input_binding(profile,GameInput(input),binding)==key(SDL_SCANCODE_Z)) untouched=false;
            if(!untouched)continue;
            for(GameInput input : {GameInput::R,GameInput::Z,GameInput::L,GameInput::C_LEFT,GameInput::C_RIGHT}) {
                std::array<InputField,num_bindings_per_input> fields{};
                for(const auto &[target,values] : keyboard_layout())
                    if(target==input) for(size_t binding=0;binding<num_bindings_per_input && binding<values.size();++binding) fields[binding]=values[binding];
                for(size_t binding=0;binding<num_bindings_per_input;++binding) profiles::set_input_binding(profile,input,binding,fields[binding]);
            }
            changed=true;
        }
        if(changed && !profiles::save_controls_config(recomp::get_config_path()/"controls.json"))return;
        config.update_option_value("keyboard_lean_binding_initialized",true);config.save_config();
    }
    if(!std::get<bool>(config.get_option_value("controller_layout_initialized"))) {
        bool changed=false;
        auto bindings=[](int profile,GameInput input) {
            std::array<InputField,num_bindings_per_input> fields{};
            for(size_t binding=0;binding<num_bindings_per_input;++binding)fields[binding]=profiles::get_input_binding(profile,input,binding);
            return fields;
        };
        auto padded=[](const std::vector<InputField> &source) {
            std::array<InputField,num_bindings_per_input> fields{};
            for(size_t binding=0;binding<num_bindings_per_input && binding<source.size();++binding)fields[binding]=source[binding];
            return fields;
        };
        for(int profile=0;profile<profiles::get_input_profile_count();++profile) {
            if(profiles::get_input_profile_device(profile)!=InputDevice::Controller || profiles::is_input_profile_custom(profile))continue;
            const auto &next=controller_layout();
            auto target_fields=[&](GameInput input) {
                for(const auto &[target,fields] : next) if(target==input) return padded(fields);
                return padded({});
            };
            auto previous_fields=[&](GameInput input) {
                for(const auto &[target,fields] : previous_controller_layout()) if(target==input) return padded(fields);
                return padded({});
            };
            auto set=[&](GameInput input,const std::array<InputField,num_bindings_per_input> &values) {
                for(size_t binding=0;binding<num_bindings_per_input;++binding)profiles::set_input_binding(profile,input,binding,values[binding]);
                changed=true;
            };
            auto used_elsewhere=[&](GameInput owner,const InputField &field) {
                for(unsigned int input=0;input<unsigned(GameInput::COUNT);++input) {
                    if(GameInput(input)==owner)continue;
                    for(const auto &candidate : bindings(profile,GameInput(input))) if(candidate==field) return true;
                }
                return false;
            };
            constexpr GameInput group[]={GameInput::L,GameInput::C_LEFT,GameInput::C_RIGHT,GameInput::C_UP,GameInput::C_DOWN};
            bool untouched=true;
            for(GameInput input : group) untouched=untouched && bindings(profile,input)==previous_fields(input);
            if(untouched) for(GameInput input : group) set(input,target_fields(input));
            const auto menu_old=previous_fields(GameInput::TOGGLE_MENU),menu_new=target_fields(GameInput::TOGGLE_MENU);
            if(bindings(profile,GameInput::TOGGLE_MENU)==menu_old && !used_elsewhere(GameInput::TOGGLE_MENU,menu_new[0]))
                set(GameInput::TOGGLE_MENU,menu_new);
            const auto boost=InputField::controller_digital(SDL_CONTROLLER_BUTTON_EAST);
            if(!used_elsewhere(GameInput::CUSTOM_0,boost) && bindings(profile,GameInput::CUSTOM_0)==padded({})) {
                profiles::set_input_binding(profile,GameInput::CUSTOM_0,0,boost);changed=true;
            }
        }
        if(changed && !profiles::save_controls_config(recomp::get_config_path()/"controls.json"))return;
        config.update_option_value("controller_layout_initialized",true);config.save_config();
    }
    if(std::get<bool>(config.get_option_value("lighting_binding_initialized"))) return;
    bool changed=false;
    for(int profile=0;profile<profiles::get_input_profile_count();++profile) {
        if(profiles::get_input_profile_device(profile)!=InputDevice::Keyboard || profiles::is_input_profile_custom(profile)) continue;
        bool empty=true;
        for(size_t binding=0;binding<num_bindings_per_input;++binding)
            empty&=profiles::get_input_binding(profile,GameInput::CUSTOM_4,binding).input_type==InputType::None;
        if(empty) {profiles::reset_input_binding(profile,InputDevice::Keyboard,GameInput::CUSTOM_4);changed=true;}
    }
    if(changed && !profiles::save_controls_config(recomp::get_config_path()/"controls.json")) return;
    config.update_option_value("lighting_binding_initialized",true);config.save_config();
}
}
