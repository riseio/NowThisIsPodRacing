#define SDL_MAIN_HANDLED
#include <SDL.h>
#ifdef _WIN32
#include <SDL_syswm.h>
#else
#include <csignal>
#include <ctime>
#endif
#include <atomic>
#include <chrono>
#include <cstdio>
#include <algorithm>
#include <filesystem>
#include <exception>
#include <span>
#include <stdexcept>
#include <string>
#include "nfd.h"
#include "audio.hpp"
#include "deck_paddles.h"
#include "frame_threads.hpp"
#include "game_options.h"
#include "online/platform.hpp"
#include "online/revision.hpp"
#include "executable_preload.hpp"
#include "librecomp/game.hpp"
#include "librecomp/mods.hpp"
#include "launcher_png.h"
#include "local_aot.hpp"
#include "librecomp/overlays.hpp"
#include "librecomp/rsp.hpp"
#include "ultramodern/ultramodern.hpp"
#include "ultramodern/error_handling.hpp"
#include "ultramodern/events.hpp"
#include "ultramodern/threads.hpp"
#include "recompui/recompui.h"
#include "recompui/program_config.h"
#include "recompui/renderer.h"
#include "recompui/config.h"
#include "base/ui_game_option.h"
#include "composites/ui_assign_players_modal.h"
#include "recompinput/input_events.h"
#include "recompinput/profiles.h"
#include "util/file.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#include <mmsystem.h>
#else
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif

SDL_Window* window = nullptr;
std::vector<recomp::GameEntry> supported_games;

void racer_initialize_prompt_bindings();
void racer_set_window_icon(SDL_Window* window);
void racer_refresh_prompt_bindings();
namespace {
bool lock_player_folder(const std::filesystem::path& folder) {
#ifdef _WIN32
    HANDLE directory = CreateFileW(folder.c_str(), FILE_READ_ATTRIBUTES,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    if (directory == INVALID_HANDLE_VALUE) return true;
    BY_HANDLE_FILE_INFORMATION info{};
    const bool identified = GetFileInformationByHandle(directory, &info) != 0;
    CloseHandle(directory);
    if (!identified) return true;
    wchar_t name[96];
    std::swprintf(name, 96, L"Local\\RacerPlayerFolder-%08lX-%08lX%08lX",
        info.dwVolumeSerialNumber, info.nFileIndexHigh, info.nFileIndexLow);
    HANDLE mutex = CreateMutexW(nullptr, TRUE, name);
    if (!mutex) return true;
    if (GetLastError() == ERROR_ALREADY_EXISTS) {CloseHandle(mutex); return false;}
    return true;
#else
    const auto lock = folder / ".instance.lock";
    const int descriptor = ::open(lock.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0644);
    if (descriptor < 0) return true;
    if (::flock(descriptor, LOCK_EX | LOCK_NB) != 0) {::close(descriptor); return false;}
    return true;
#endif
}
const std::u8string game_id = u8"racer.n64.us.1.0";
constexpr const char* mod_id = "racer";
bool start_requested = true;
recompui::GameOption* player_option = nullptr;
bool assigning_two_players = false;
bool quit_started = false;
#ifndef _WIN32
volatile std::sig_atomic_t termination_signal = 0, termination_time = 0;
void racer_request_termination(int value) {
    timespec time{};
    clock_gettime(CLOCK_MONOTONIC, &time);
    const auto seconds = std::sig_atomic_t(time.tv_sec);
    if (!termination_signal) { termination_time = seconds; termination_signal = value; }
    else if (seconds - termination_time >= 3) { signal(value, SIG_DFL); raise(value); }
}
#endif

#ifndef _WIN32
std::filesystem::path player_folder() {
    if (const char* folder = std::getenv("APP_FOLDER_PATH"); folder && *folder)
        return std::filesystem::absolute(folder);
    return std::filesystem::read_symlink("/proc/self/exe").parent_path() / "user";
}
#endif

void save_window_display();

void begin_quit() {
    if (quit_started) return;
    quit_started = true;
    save_window_display();
    if (window != nullptr) SDL_HideWindow(window);
    racer::online::platform_session().leave();
}

void use_single_player_controls() {
    recompinput::players::set_single_player_mode(true);
    recompinput::players::set_player_count_range(1, 2);
    assigning_two_players = false;
    if (player_option) player_option->set_title("Use two-player controls");
}

ultramodern::gfx_callbacks_t::gfx_data_t create_gfx() {
    SDL_SetHint(SDL_HINT_WINDOWS_DPI_AWARENESS, "permonitorv2");
    SDL_SetHint(SDL_HINT_GAMECONTROLLER_USE_BUTTON_LABELS, "0");
    SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_PS4_RUMBLE, "1");
    SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_PS5_RUMBLE, "1");
    SDL_SetHint(SDL_HINT_MOUSE_FOCUS_CLICKTHROUGH, "1");
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    SDL_SetHint(SDL_HINT_VIDEO_MINIMIZE_ON_FOCUS_LOSS, "0");
    if (SDL_InitSubSystem(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER | SDL_INIT_HAPTIC) != 0)
        throw std::runtime_error(SDL_GetError());
    const auto controller_db = recompui::file::get_asset_path("recompcontrollerdb.txt").u8string();
    SDL_GameControllerAddMappingsFromFile(reinterpret_cast<const char*>(controller_db.c_str()));
    racer_initialize_prompt_bindings();
    return {};
}

std::filesystem::path window_display_path() {
    return recomp::get_config_path() / "window_display.txt";
}

int choose_window_display() {
    std::string saved;
    {
        std::FILE *file = nullptr;
#ifdef _WIN32
        _wfopen_s(&file, window_display_path().c_str(), L"rb");
#else
        file = std::fopen(window_display_path().c_str(), "rb");
#endif
        if (file != nullptr) {
            char buffer[256] = {};
            const size_t read = std::fread(buffer, 1, sizeof(buffer) - 1, file);
            std::fclose(file);
            saved.assign(buffer, read);
            while (!saved.empty() && (saved.back() == '\n' || saved.back() == '\r')) saved.pop_back();
        }
    }

    const int count = SDL_GetNumVideoDisplays();
    int chosen = 0, best_rate = -1;
    for (int index = 0; index < count; ++index) {
        SDL_DisplayMode mode{};
        const char *name = SDL_GetDisplayName(index);
        const int rate = SDL_GetCurrentDisplayMode(index, &mode) == 0 ? mode.refresh_rate : 0;
        if (!saved.empty() && name != nullptr && saved == name) {
            chosen = index;
            best_rate = INT32_MAX;
        }
        else if (rate > best_rate) {
            chosen = index;
            best_rate = rate;
        }
    }

    return chosen;
}

void save_window_display() {
    if (window == nullptr) return;
    const int index = SDL_GetWindowDisplayIndex(window);
    const char *name = index >= 0 ? SDL_GetDisplayName(index) : nullptr;
    if (name == nullptr) return;
    std::FILE *file = nullptr;
#ifdef _WIN32
    _wfopen_s(&file, window_display_path().c_str(), L"wb");
#else
    file = std::fopen(window_display_path().c_str(), "wb");
#endif
    if (file == nullptr) return;
    std::fputs(name, file);
    std::fclose(file);
}

ultramodern::renderer::WindowHandle create_window(ultramodern::gfx_callbacks_t::gfx_data_t) {
    uint32_t flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI;
#ifndef _WIN32
    flags |= SDL_WINDOW_VULKAN;
#endif
    const int display = choose_window_display();
    window = SDL_CreateWindow("Now This Is Pod Racing", SDL_WINDOWPOS_CENTERED_DISPLAY(display),
                              SDL_WINDOWPOS_CENTERED_DISPLAY(display), 1280, 720, flags);
    if (!window) throw std::runtime_error(SDL_GetError());
    racer_set_window_icon(window);
#ifdef _WIN32
    SDL_SysWMinfo info{};
    SDL_VERSION(&info.version);
    if (!SDL_GetWindowWMInfo(window, &info)) throw std::runtime_error(SDL_GetError());
    return {info.info.win.window, GetCurrentThreadId()};
#else
    return window;
#endif
}

std::string racer_thread_name(const OSThread* thread) {
    std::string name = "[Game] ";
    switch (thread->id) {
        case 0:
            name += thread->priority == 150 ? "PIMGR" : thread->priority == 80 ? "VIMGR" : "0";
            break;
        case 1:
            name += "IDLE";
            break;
        case 3:
            name += "MAIN";
            break;
        default:
            name += std::to_string(thread->id);
            break;
    }
    return name;
}

ultramodern::input::connected_device_info_t connected_device(int player) {
    if ((player == 0 && recompinput::players::is_single_player_mode()) ||
        recompinput::players::get_player_is_assigned(player)) {
        return {ultramodern::input::Device::Controller, ultramodern::input::Pak::RumblePak};
    }
    return {ultramodern::input::Device::None, ultramodern::input::Pak::None};
}

RspUcodeFunc* get_rsp_microcode(const OSTask* task) {
    if (task->t.type == M_AUDTASK) {
        return [](uint8_t* rdram, uint32_t microcode) {
            return static_cast<RspExitReason>(racer::local_aot::module().audio(rdram, microcode));
        };
    }
    return nullptr;
}

void initialize_settings() {
    recompui::config::create_general_tab({true, false, false});
    auto& graphics = recompui::config::create_graphics_tab(recompui::config::graphics::tab_name, 360);
    graphics.update_option_description(recompui::config::graphics::options::res_option,
        "Choose 720p, 900p, 1080p, 1440p, 2160p / 4K or 4320p / 8K. Presets set render height; width follows your aspect ratio, including ultrawide. "
        "<recomp-color primary>Auto</recomp-color> scales rendering to your window or display. "
        "<recomp-color primary>Original</recomp-color> preserves Racer's native resolution; "
        "<recomp-color primary>Original 2x</recomp-color> doubles it. Use Fullscreen and Auto for your display's resolution.");
    graphics.update_option_description(recompui::config::graphics::options::ds_option,
        "Render above Original or Original 2x resolution, then downsample to that resolution. "
        "Racer uses both 240- and 480-line native video modes; the selected multiplier applies to the current mode. "
        "For a fixed render height such as 2160p / 4K, select that Resolution preset.");
    auto resolution_details=[](recomp::config::ConfigValueVariant,
            recomp::config::ConfigValueVariant,recomp::config::OptionChangeContext context) {
        using namespace recompui::config::graphics;
        auto& settings=recompui::config::get_graphics_config();
        auto value=[&](const std::string& key) {
            return context==recomp::config::OptionChangeContext::Temporary
                ? settings.get_temp_option_value(key) : settings.get_option_value(key);
        };
        const auto resolution=ultramodern::renderer::Resolution(std::get<uint32_t>(value(options::res_option)));
        const unsigned downsample=std::max(std::get<uint32_t>(value(options::ds_option)),1u);
        using Resolution=ultramodern::renderer::Resolution;
        std::string details="Downsampling applies to Original and Original 2x resolution";
        if(resolution==Resolution::Original || resolution==Resolution::Original2x) {
            const unsigned output=resolution==Resolution::Original2x ? 2u : 1u;
            const unsigned render=output*downsample;
            details="Render height: "+std::to_string(240*render)+" / "+std::to_string(480*render)+
                " lines; output: "+std::to_string(240*output)+" / "+std::to_string(480*output)+
                " lines, according to Racer's native video mode";
        }
        settings.update_option_enum_details(options::ds_option,details);
    };
    graphics.add_option_change_callback(recompui::config::graphics::options::res_option,resolution_details);
    graphics.add_option_change_callback(recompui::config::graphics::options::ds_option,resolution_details);
    racer::initialize_controls_tab();
    racer::initialize_game_options();
    recompui::config::create_sound_tab();
    racer::initialize_audio_options();
    racer::online::initialize_online_options();
    recompui::config::create_mods_tab();
    racer::migrate_game_options();
    recompui::config::finalize();
    racer::migrate_game_input_profiles();
    use_single_player_controls();
}

void initialize_launcher(recompui::LauncherMenu* launcher) {
    racer::local_aot::create_page();
    launcher->set_launcher_background_svg("launcher-background.svg");
    auto* options = launcher->init_game_options_menu(
        game_id, mod_id, "Star Wars Episode I: Racer",
        std::span<const char>{racer_launcher_png, racer_launcher_png_size},
        recompui::GameOptionsMenuLayout::Right);
    recompui::update_game_mod_id(mod_id);
    options->add_default_options();
    player_option = options->add_option("Use two-player controls", [] {
        if (!recompinput::players::is_single_player_mode()) {
            use_single_player_controls();
            return;
        }
        recompinput::players::set_single_player_mode(false);
        recompinput::players::set_player_count_range(2, 2);
        if (recompinput::players::has_enough_players_assigned()) {
            player_option->set_title("Use single-player controls");
            return;
        }
        assigning_two_players = true;
        recompinput::playerassignment::start();
        recompui::AssignPlayersModal::open();
    });
}

void update_launcher(recompui::LauncherMenu* launcher) {
    if (assigning_two_players && !recompinput::playerassignment::is_active()) {
        recompui::AssignPlayersModal::close();
        if (recompinput::players::has_enough_players_assigned()) {
            assigning_two_players = false;
            player_option->set_title("Use single-player controls");
        } else {
            use_single_player_controls();
        }
    }
    if (start_requested) {
        auto stored_game_id = game_id;
        if (!recomp::is_rom_valid(stored_game_id)) {
            if (!std::filesystem::exists(recomp::get_config_path() /
                                         supported_games.front().stored_filename())) return;
            recomp::check_all_stored_roms();
            if (!recomp::is_rom_valid(stored_game_id)) return;
        }
        start_requested = false;
        recompui::update_game_mod_id(mod_id);
        if (recomp::mods::game_mode_count(mod_id, false) > 0) {
            const auto& game = supported_games.front();
            launcher->show_game_mode_menu(game_id, game.display_name, game.thumbnail_bytes);
        } else {
            recomp::start_game(game_id, {});
            recompui::hide_all_contexts();
        }
    }
}
}

int main(int argc, char** argv) {
#ifdef _WIN32
    SDL_setenv("SDL_AUDIODRIVER", "wasapi", 0);
#endif
#ifndef _WIN32
    SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1");
    {
        struct sigaction action{};
        action.sa_handler = racer_request_termination;
        action.sa_flags = SA_RESTART;
        sigemptyset(&action.sa_mask);
        for (const int signal_number : {SIGTERM, SIGINT, SIGHUP}) sigaction(signal_number, &action, nullptr);
    }
#endif
    racer::ExecutablePreload executable_preload;
#ifdef _WIN32
    timeBeginPeriod(1);
#endif
    try {
        SDL_SetMainReady();
        recompui::programconfig::set_program_name("Now This Is Pod Racing");
        recompui::programconfig::set_program_id(u8"NowThisIsPodRacing");
        std::filesystem::path rom;
        for (int i = 1; i < argc; ++i) {
            const std::string argument = argv[i];
            if (argument == "--rom" && i+1 < argc) rom = std::filesystem::u8path(argv[++i]);
            else if (argument == "--start") start_requested = true;
            else if (argument == "--launcher") start_requested = false;
            else {
                if (argument != "--help")
                    recompui::message_box(("Unknown option: " + argument + "\nUse --rom <path> to choose a ROM.").c_str());
                return argument == "--help" ? 0 : 1;
            }
        }
        if (NFD_Init() != NFD_OKAY) throw std::runtime_error(NFD_GetError());
        recompui::register_primary_font("fonts/Oxanium-Medium.ttf", "Oxanium");
        recompui::register_extra_font("LatoLatin-Regular.ttf");
        recompui::register_extra_font("LatoLatin-Bold.ttf");
        recompui::register_extra_font("LatoLatin-Italic.ttf");
        recompui::register_extra_font("fonts/Oxanium-Medium.ttf");
        recompui::register_extra_font("fonts/Oxanium-SemiBold.ttf");
        if (!rom.empty()) rom = std::filesystem::absolute(rom);
#ifdef _WIN32
        char* base_path = SDL_GetBasePath();
        if (!base_path) throw std::runtime_error(SDL_GetError());
        const auto executable_directory = std::filesystem::u8path(base_path);
        SDL_free(base_path);
        auto config_path = executable_directory / "user";
        const auto runtime_folder = executable_directory.parent_path().filename() == "runtime"
            ? executable_directory.parent_path() : executable_directory;
        if (runtime_folder.filename() == "runtime" && runtime_folder.parent_path().filename() == "user")
            config_path = runtime_folder.parent_path();
        if (const wchar_t* portable_root = _wgetenv(L"RACER_PORTABLE_ROOT");
            portable_root && portable_root[0]) {
            const std::filesystem::path root{portable_root};
            if (!root.is_absolute() || !std::filesystem::equivalent(
                    root / "user" / "runtime", executable_directory))
                throw std::runtime_error("Invalid portable runtime location");
            config_path = root / "user";
        }
        std::filesystem::current_path(executable_directory);
#else
        const auto config_path = player_folder();
#endif
        std::error_code path_error;
        std::filesystem::create_directories(config_path, path_error);
        if (path_error) throw std::runtime_error(
            "Cannot create the game data folder: " + config_path.string() +
            "\n" + path_error.message() + "\nMove the game to a writable folder.");
        if (!lock_player_folder(config_path)) {
            recompui::message_box("Now This Is Pod Racing is already running with this game data folder.");
            return 1;
        }
        recomp::register_config_path(config_path);
#ifndef _WIN32
        if (!std::filesystem::exists("assets/LatoLatin-Regular.ttf")) {
            char* base_path = SDL_GetBasePath();
            if (!base_path) throw std::runtime_error(SDL_GetError());
            const std::filesystem::path executable_directory{base_path};
            SDL_free(base_path);
            auto assets_directory = executable_directory;
            if (!std::filesystem::exists(assets_directory / "assets/LatoLatin-Regular.ttf")) {
                assets_directory = executable_directory / "../share/NowThisIsPodRacing";
            }
            std::filesystem::current_path(assets_directory);
        }
#endif
        const recomp::GameEntry game{
            .rom_hash = 0x9B89D0F9EBC12D32ULL,
            .internal_name = "STAR WARS EP1 RACER",
            .display_name = "Star Wars Episode I: Racer",
            .game_id = game_id,
            .mod_game_id = mod_id,
            .save_type = recomp::SaveType::Eep16k,
            .thumbnail_bytes = std::span<const char>{racer_launcher_png, racer_launcher_png_size},
            .is_enabled = true,
            .has_compressed_code = false,
            .entrypoint_address = static_cast<gpr>(static_cast<int32_t>(0x80000400)),
            .entrypoint = [](uint8_t* rdram, recomp_context* context) {
                racer::local_aot::module().entrypoint(rdram, context);
            },
            .prepare_callback = racer::local_aot::prepare,
        };
        supported_games.push_back(game);
        if (!recomp::register_game(game)) throw std::runtime_error("Game registration failed");
        if (!rom.empty()) {
            std::u8string imported = game_id;
            if (recomp::select_rom(rom, imported) != recomp::RomValidationError::Good)
                throw std::runtime_error("The selected ROM does not match Racer USA revision 0");
        }
        initialize_settings();
        racer::audio::initialize();
        recompui::register_launcher_init_callback(initialize_launcher);
        recompui::register_launcher_update_callback(update_launcher);

        recomp::mods::ModContentType textures{
            .content_filename = "rt64.json",
            .allow_runtime_toggle = true,
            .on_enabled = [](recomp::mods::ModContext& context, const recomp::mods::ModHandle& mod) {
                recompui::renderer::enable_texture_pack(context, mod);
            },
            .on_disabled = [](recomp::mods::ModContext&, const recomp::mods::ModHandle& mod) {
                recompui::renderer::disable_texture_pack(mod);
            },
            .on_reordered = [](recomp::mods::ModContext&) {
                recompui::renderer::trigger_texture_pack_update();
            },
        };
        auto texture_type = recomp::mods::register_mod_content_type(textures);
        recomp::mods::register_mod_container_type("rtz", std::vector{texture_type}, false);

        recomp::rsp::callbacks_t rsp_callbacks{get_rsp_microcode};
        ultramodern::renderer::callbacks_t renderer_callbacks{
            .create_render_context = [](uint8_t* rdram, ultramodern::renderer::WindowHandle handle,
                                        bool developer) {
                return recompui::renderer::create_render_context(
                    rdram, handle, ultramodern::renderer::PresentationMode::PresentEarly, developer);
            },
        };
        ultramodern::gfx_callbacks_t gfx_callbacks{
            .create_gfx = create_gfx,
            .create_window = create_window,
            .update_gfx = [](void*) {
                racer::deck_paddles::update();
                recompinput::handle_events();
#ifndef _WIN32
                if (termination_signal && !ultramodern::is_quitting()) {
                    ultramodern::quit();
                }
#endif
                if (racer::take_quit_game_request() && !ultramodern::is_quitting()) {
                    ultramodern::quit();
                }
                if (ultramodern::is_quitting()) {begin_quit();return;}
                racer::update_game_options(); racer::update_audio_options(); racer::audio::service_output_device(); racer::online::update_frontend();
                racer_refresh_prompt_bindings();
                racer::frame_threads::update();
                if (ultramodern::is_quitting()) begin_quit();
            },
        };
        ultramodern::audio_callbacks_t audio_callbacks{
            .queue_samples = racer::audio::queue_samples,
            .get_frames_remaining = racer::audio::frames_remaining,
            .set_frequency = racer::audio::set_frequency,
        };
        ultramodern::input::callbacks_t input_callbacks{
            .poll_input = recompinput::poll_inputs,
            .get_input = recompinput::profiles::get_n64_input,
            .set_rumble = recompinput::set_rumble,
            .get_connected_device_info = connected_device,
        };
        ultramodern::events::callbacks_t events_callbacks{
            .vi_callback = recompinput::update_rumble,
            .gfx_init_callback = nullptr,
        };
        ultramodern::error_handling::callbacks_t error_callbacks{recompui::message_box};
        ultramodern::threads::callbacks_t threads_callbacks{
            .get_game_thread_name = racer_thread_name,
        };
        recompui::renderer::prepare_texture_packs(mod_id);
        recomp::start({RACER_VERSION_MAJOR, RACER_VERSION_MINOR, RACER_VERSION_PATCH, ""}, {}, rsp_callbacks, renderer_callbacks,
                      audio_callbacks, input_callbacks, gfx_callbacks, events_callbacks,
                      error_callbacks, threads_callbacks);
        racer::online::platform_session().shutdown();
        racer::audio::shutdown();
        racer::frame_threads::shutdown();
        NFD_Quit();
        SDL_Quit();
#ifdef _WIN32
        timeEndPeriod(1);
#endif
        return 0;
    } catch (const std::exception& error) {
#ifdef _WIN32
        timeEndPeriod(1);
#endif
        recompui::message_box(error.what());
        return 1;
    }
}
