#include "recomp.h"
#include "game_options.h"
#include "deck_paddles.h"
#include "librecomp/helpers.hpp"
#include "librecomp/addresses.hpp"
#include "recompui/recompui.h"
#include "recompui/renderer.h"
#include "recompinput/input_state.h"
#include "recompinput/profiles.h"
#include "recompinput/players.h"
#include "ultramodern/config.hpp"
#include "ultramodern/ultramodern.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <chrono>
#include <algorithm>
#include <stdexcept>
#include <atomic>
#include <array>
#include <utility>

namespace {
bool steam_deck();
std::atomic<bool> prompt_controller{false};
std::atomic<SDL_JoystickID> prompt_joystick{-1};
int prompt_device_event(void*,SDL_Event* event) {
    switch(event->type) {
    case SDL_KEYDOWN:
        if(!event->key.repeat) prompt_controller.store(false,std::memory_order_relaxed);
        break;
    case SDL_CONTROLLERDEVICEADDED:
        prompt_controller.store(true,std::memory_order_relaxed);break;
    case SDL_CONTROLLERBUTTONDOWN:
        prompt_joystick.store(event->cbutton.which,std::memory_order_relaxed);
        prompt_controller.store(true,std::memory_order_relaxed);break;
    case SDL_CONTROLLERAXISMOTION:
        if(std::abs(int(event->caxis.value))>16000) {
            prompt_joystick.store(event->caxis.which,std::memory_order_relaxed);
            prompt_controller.store(true,std::memory_order_relaxed);
        }
        break;
    }
    return 1;
}
bool steam_deck() {
    static const bool deck=[]{const char *value=std::getenv("SteamDeck");return value && std::strcmp(value,"1")==0;}();
    return deck;
}
SDL_JoystickID deck_pad_without_paddles() {
    for(int i=0;i<SDL_NumJoysticks();++i) {
        const SDL_JoystickID id=SDL_JoystickGetDeviceInstanceID(i);
        SDL_GameController *pad=SDL_GameControllerFromInstanceID(id);
        if(pad && SDL_GameControllerGetVendor(pad)==0x28DE && !SDL_GameControllerHasButton(pad,SDL_CONTROLLER_BUTTON_PADDLE1)) return id;
    }
    return -1;
}
std::string input_label(const recompinput::InputField& field,SDL_GameControllerType family,bool deck=false) {
    using namespace recompinput;
    if(deck && field.input_type==InputType::ControllerDigital) {
        switch(field.input_id) {
        case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: return "L1";
        case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: return "R1";
        case SDL_CONTROLLER_BUTTON_LEFTSTICK: return "L3";
        case SDL_CONTROLLER_BUTTON_RIGHTSTICK: return "R3";
        case SDL_CONTROLLER_BUTTON_BACK: return "View";
        case SDL_CONTROLLER_BUTTON_START: return "Menu";
        default: break;
        }
    }
    if(deck && field.input_type==InputType::ControllerAnalog && field.input_id>0) {
        if(field.input_id==SDL_CONTROLLER_AXIS_TRIGGERLEFT+1) return "L2";
        if(field.input_id==SDL_CONTROLLER_AXIS_TRIGGERRIGHT+1) return "R2";
    }
    if(field.input_type==InputType::Keyboard) {
        const char *name=SDL_GetKeyName(SDL_GetKeyFromScancode(SDL_Scancode(field.input_id)));
        return name && *name ? name : "Unknown key";
    }
    if(field.input_type==InputType::Mouse) return "Mouse "+std::to_string(field.input_id);
    if(field.input_type==InputType::ControllerDigital) {
        const bool sony=family==SDL_CONTROLLER_TYPE_PS3 || family==SDL_CONTROLLER_TYPE_PS4 || family==SDL_CONTROLLER_TYPE_PS5;
        const bool nintendo=family==SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_PRO;
        if(field.input_id<4 && field.input_id>=0) {
            static const char *ps[]={"Cross","Circle","Square","Triangle"},*ns[]={"B","A","Y","X"},*xb[]={"A","B","X","Y"};
            return (sony ? ps : nintendo ? ns : xb)[field.input_id];
        }
        if(sony && field.input_id==SDL_CONTROLLER_BUTTON_LEFTSHOULDER) return "L1";
        if(sony && field.input_id==SDL_CONTROLLER_BUTTON_RIGHTSHOULDER) return "R1";
        if(sony && field.input_id==SDL_CONTROLLER_BUTTON_START) return family==SDL_CONTROLLER_TYPE_PS3 ? "Start" : "Options";
        if(sony && field.input_id==SDL_CONTROLLER_BUTTON_BACK) return family==SDL_CONTROLLER_TYPE_PS3 ? "Select" : "Share";
        if(sony && field.input_id==SDL_CONTROLLER_BUTTON_GUIDE) return "PS";
        if(nintendo) {
            if(field.input_id==SDL_CONTROLLER_BUTTON_START) return "+";
            if(field.input_id==SDL_CONTROLLER_BUTTON_BACK) return "-";
            if(field.input_id==SDL_CONTROLLER_BUTTON_GUIDE) return "Home";
            if(field.input_id==SDL_CONTROLLER_BUTTON_LEFTSHOULDER) return "L";
            if(field.input_id==SDL_CONTROLLER_BUTTON_RIGHTSHOULDER) return "R";
        }
        if(family==SDL_CONTROLLER_TYPE_XBOX360 && field.input_id==SDL_CONTROLLER_BUTTON_START) return "Start";
        if(family==SDL_CONTROLLER_TYPE_XBOX360 && field.input_id==SDL_CONTROLLER_BUTTON_BACK) return "Back";
        static const char *names[]={"A","B","X","Y","View","Guide","Menu","L stick click","R stick click","LB","RB","D-pad up","D-pad down","D-pad left","D-pad right","Share","R4","L4","R5","L5","Touchpad"};
        return field.input_id>=0 && field.input_id<int(std::size(names)) ? names[field.input_id] : "Gamepad button";
    }
    if(field.input_type==InputType::ControllerAnalog) {
        static const char *positive[]={"L stick right","L stick down","R stick right","R stick down","LT","RT"};
        static const char *negative[]={"L stick left","L stick up","R stick left","R stick up","LT release","RT release"};
        int axis=std::abs(field.input_id)-1;
        if((family==SDL_CONTROLLER_TYPE_PS3 || family==SDL_CONTROLLER_TYPE_PS4 || family==SDL_CONTROLLER_TYPE_PS5) && field.input_id>0 && axis>=4 && axis<6) return axis==4 ? "L2" : "R2";
        if(family==SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_PRO && field.input_id>0 && axis>=4 && axis<6) return axis==4 ? "ZL" : "ZR";
        return axis>=0 && axis<6 ? (field.input_id>0 ? positive[axis] : negative[axis]) : "Gamepad axis";
    }
    return {};
}
std::string direction_label(int profile,SDL_GameControllerType family,bool deck) {
    using namespace recompinput;
    constexpr GameInput directions[]={GameInput::Y_AXIS_POS,GameInput::X_AXIS_NEG,
        GameInput::Y_AXIS_NEG,GameInput::X_AXIS_POS};
    std::array<std::array<InputField,num_bindings_per_input>,4> fields{};
    std::array<std::array<bool,num_bindings_per_input>,4> consumed{};
    for(size_t d=0;d<4;++d) for(size_t b=0;b<num_bindings_per_input;++b)
        fields[d][b]=profiles::get_input_binding(profile,directions[d],b);
    std::string result;
    auto append=[&](const std::string& text) {
        if(text.empty()) return;
        if(!result.empty()) result+=" / ";result+=text;
    };
    auto group=[&](const std::array<InputField,4>& expected,const char* name) {
        std::array<size_t,4> found{};
        for(size_t d=0;d<4;++d) {
            found[d]=num_bindings_per_input;
            for(size_t b=0;b<num_bindings_per_input;++b)
                if(!consumed[d][b] && fields[d][b]==expected[d]) {found[d]=b;break;}
            if(found[d]==num_bindings_per_input) return;
        }
        for(size_t d=0;d<4;++d) consumed[d][found[d]]=true;
        append(name);
    };
    group({InputField::controller_analog(SDL_CONTROLLER_AXIS_LEFTY,false),
        InputField::controller_analog(SDL_CONTROLLER_AXIS_LEFTX,false),
        InputField::controller_analog(SDL_CONTROLLER_AXIS_LEFTY,true),
        InputField::controller_analog(SDL_CONTROLLER_AXIS_LEFTX,true)},"Left stick");
    group({InputField::controller_analog(SDL_CONTROLLER_AXIS_RIGHTY,false),
        InputField::controller_analog(SDL_CONTROLLER_AXIS_RIGHTX,false),
        InputField::controller_analog(SDL_CONTROLLER_AXIS_RIGHTY,true),
        InputField::controller_analog(SDL_CONTROLLER_AXIS_RIGHTX,true)},"Right stick");
    group({InputField::controller_digital(SDL_CONTROLLER_BUTTON_DPAD_UP),
        InputField::controller_digital(SDL_CONTROLLER_BUTTON_DPAD_LEFT),
        InputField::controller_digital(SDL_CONTROLLER_BUTTON_DPAD_DOWN),
        InputField::controller_digital(SDL_CONTROLLER_BUTTON_DPAD_RIGHT)},"D-pad");
    for(size_t d=0;d<4;++d) for(size_t b=0;b<num_bindings_per_input;++b)
        if(!consumed[d][b]) append(input_label(fields[d][b],family,deck));
    return result;
}
}

void racer::deck_paddles::update() {
    using clock=std::chrono::steady_clock;
    static Reader reader;
    static SDL_JoystickID pad=-1;
    static clock::time_point next_search{};
    if(!steam_deck()) return;
    const auto send=[](unsigned paddle,bool down) {
        const auto button=SDL_GameControllerButton(SDL_CONTROLLER_BUTTON_PADDLE1+paddle);
        recompinput::set_host_button(pad,button,down);
        SDL_Event event{};
        event.type=down?SDL_CONTROLLERBUTTONDOWN:SDL_CONTROLLERBUTTONUP;
        event.cbutton.timestamp=SDL_GetTicks();
        event.cbutton.which=pad;
        event.cbutton.button=Uint8(button);
        event.cbutton.state=down?SDL_PRESSED:SDL_RELEASED;
        SDL_PushEvent(&event);
    };
    if(pad>=0 && !SDL_GameControllerFromInstanceID(pad)) {reader.release(send);reader.close();pad=-1;}
    if(!reader.is_open()) {
        const auto now=clock::now();
        if(now<next_search) return;
        next_search=now+std::chrono::seconds(2);
        pad=deck_pad_without_paddles();
        if(pad<0) return;
        const bool opened=reader.open();
        if(!opened) return;
    }
    if(!SDL_GetKeyboardFocus()) {
        reader.release(send);
        reader.poll([](unsigned,bool){});
        return;
    }
    reader.poll(send);
}

void racer_initialize_prompt_bindings() {
    SDL_AddEventWatch(prompt_device_event,nullptr);
    for(int i=0;i<SDL_NumJoysticks();++i) if(SDL_IsGameController(i)) {
        if(prompt_joystick.load(std::memory_order_relaxed)<0)
            prompt_joystick.store(SDL_JoystickGetDeviceInstanceID(i),std::memory_order_relaxed);
        prompt_controller.store(true,std::memory_order_relaxed);
    }
}

namespace {
bool kseg0_range(uint32_t address, uint32_t size) {
    const uint32_t offset = address & 0x1FFFFFFFu;
    return (address & 0xE0000000u) == 0x80000000u && size && offset < recomp::mem_size && size <= recomp::mem_size - offset;
}
std::mutex prompt_mutex;
std::array<std::string, 2 * 32> prompt_labels;
std::array<bool, 2 * 32> prompt_requested{};
std::string binding_label(int player, unsigned action);
}
std::atomic<bool> prompt_new_request{false};
void racer_refresh_prompt_bindings() {
    static auto next_refresh = std::chrono::steady_clock::now();
    static bool primed = false;
    if (!primed) {
        primed = true;
        std::lock_guard lock(prompt_mutex);
        for (unsigned key = 0; key < prompt_requested.size(); ++key)
            if (key % 32 <= RACER_PROMPT_DIRECTIONS) prompt_requested[key] = true;
        prompt_new_request.store(true, std::memory_order_relaxed);
    }
    const auto now = std::chrono::steady_clock::now();
    if (!prompt_new_request.exchange(false, std::memory_order_relaxed) && now < next_refresh) return;
    next_refresh = now + std::chrono::milliseconds(100);
    std::array<bool, 2 * 32> requested;
    {std::lock_guard lock(prompt_mutex);requested=prompt_requested;}
    for (unsigned key = 0; key < requested.size(); ++key) if (requested[key]) {
        std::string label = binding_label(int(key / 32), key % 32);
        std::lock_guard lock(prompt_mutex);prompt_labels[key] = std::move(label);
    }
}
extern "C" void recomp_get_racer_binding(uint8_t* rdram,recomp_context* context) {
    const int player=_arg<0,int>(rdram,context);
    const unsigned action=_arg<1,unsigned>(rdram,context);
    const auto output=_arg<2,PTR(char)>(rdram,context);
    const unsigned capacity=_arg<3,unsigned>(rdram,context);
    if(!capacity || capacity>1024 || player<0 || player>1 || action>RACER_PROMPT_DIRECTIONS || action>=32 ||
       !kseg0_range(uint32_t(output),capacity)) { _return(context,0);return; }
    std::string label;
    {
        std::lock_guard lock(prompt_mutex);
        const unsigned key=unsigned(player)*32+action;
        if(!prompt_requested[key])prompt_new_request.store(true,std::memory_order_relaxed);
        prompt_requested[key]=true;label=prompt_labels[key];
    }
    unsigned length=std::min<unsigned>(capacity-1,unsigned(label.size()));
    for(unsigned i=0;i<length;++i) MEM_B(i,(gpr)output)=label[i];
    MEM_B(length,(gpr)output)=0;_return(context,length);
}
namespace {
std::string binding_label(int player, unsigned action) {
    using namespace recompinput;
    static constexpr GameInput actions[]={GameInput::A,GameInput::B,GameInput::Z,GameInput::START,
        GameInput::Y_AXIS_POS,GameInput::Y_AXIS_NEG,GameInput::X_AXIS_NEG,GameInput::X_AXIS_POS,
        GameInput::L,GameInput::R,GameInput::C_UP,GameInput::C_DOWN,GameInput::C_LEFT,GameInput::C_RIGHT,
        GameInput::CUSTOM_0,GameInput::CUSTOM_1,GameInput::CUSTOM_2,GameInput::TOGGLE_MENU};
    static_assert(std::size(actions)==RACER_PROMPT_DIRECTIONS);
    bool connected=false;SDL_GameController *controller=SDL_GameControllerFromInstanceID(prompt_joystick.load(std::memory_order_relaxed));
    for(int i=0;i<SDL_NumJoysticks();++i) if(SDL_IsGameController(i)) {
        connected=true;if(!controller) controller=SDL_GameControllerFromInstanceID(SDL_JoystickGetDeviceInstanceID(i));
    }
    InputDevice device=players::is_single_player_mode()
        ? (connected && prompt_controller.load(std::memory_order_relaxed) ? InputDevice::Controller : InputDevice::Keyboard)
        : players::get_player_input_device(player);
    int profile=players::is_single_player_mode()
        ? (device==InputDevice::Controller ? profiles::get_sp_controller_profile_index() : profiles::get_sp_keyboard_profile_index())
        : (device==InputDevice::COUNT ? -1 : profiles::get_input_profile_for_player(player,device));
    if(!players::is_single_player_mode()) controller=players::get_player(player).controller;
    const auto family=controller ? SDL_GameControllerGetType(controller) : SDL_CONTROLLER_TYPE_UNKNOWN;
    std::string label;
    const bool deck=steam_deck() && controller && SDL_GameControllerGetVendor(controller)==0x28DE;
    if(profile>=0 && action==RACER_PROMPT_DIRECTIONS) label=direction_label(profile,family,deck);
    else if(profile>=0) for(size_t i=0;i<num_bindings_per_input;++i) {
        std::string next=input_label(profiles::get_input_binding(profile,actions[action],i),family,deck);
        if(!next.empty()) {if(!label.empty()) label+=" / ";label+=next;}
    }
    if(label.empty()) label="Unbound";
    return label;
}
}

extern "C" void recomp_get_racer_option(uint8_t* rdram, recomp_context* context) {
    _return(context, racer::game_option(_arg<0, uint32_t>(rdram, context)));
}
extern "C" void recomp_racer_import_audio_levels(uint8_t* rdram,recomp_context* context) {
    racer::import_native_audio_levels(_arg<0,uint32_t>(rdram,context),_arg<1,uint32_t>(rdram,context));
}

extern "C" void recomp_racer_quitting(uint8_t*, recomp_context* context) {
    _return(context, ultramodern::is_quitting() ? 1 : 0);
}

namespace { std::atomic<bool> quit_game_requested{false}; }
bool racer::take_quit_game_request() {
    return quit_game_requested.exchange(false, std::memory_order_acq_rel);
}
extern "C" void recomp_racer_quit_game(uint8_t*, recomp_context*) {
    quit_game_requested.store(true, std::memory_order_release);
}

extern "C" void recomp_error(uint8_t* rdram, recomp_context* context) {
    const PTR(u8) text = _arg<0, PTR(u8)>(rdram, context);
    const uint32_t address = uint32_t(text);
    const bool readable = (address & 0xE0000000u) == 0x80000000u && (address & 0x1FFFFFFFu) < recomp::mem_size;
    const size_t limit = readable ? std::min<size_t>(512, recomp::mem_size - (address & 0x1FFFFFFFu)) : 0;
    std::string message;
    for (size_t i = 0; i < limit; i++) {
        const char c = static_cast<char>(MEM_B(i, text));
        if (c == '\0') break;
        message += (c >= 32 && c != 127) ? c : ' ';
    }
    if (message.empty()) message = "An unrecoverable game error occurred.";
    recompui::message_box(("Now This Is Pod Racing stopped: " + message).c_str());
    ultramodern::error_handling::quick_exit(__FILE__, __LINE__, __FUNCTION__);
}

extern "C" void recomp_get_racer_action(uint8_t* rdram, recomp_context* context) {
    _return(context, racer::game_action(_arg<0, int>(rdram, context), _arg<1, uint32_t>(rdram, context)));
}

extern "C" void recomp_get_input_blocked(uint8_t*, recomp_context* context) {
    _return(context, uint32_t(recompinput::game_input_disabled()));
}

extern "C" void recomp_puts(uint8_t* rdram, recomp_context* context) {
    const auto address = _arg<0, PTR(char)>(rdram, context);
    const uint32_t start = uint32_t(address);
    if ((start & 0xE0000000u) != 0x80000000u || (start & 0x1FFFFFFFu) >= recomp::mem_size) return;
    const auto length = std::min<uint32_t>({_arg<1, uint32_t>(rdram, context), 65536u,
        uint32_t(recomp::mem_size - (start & 0x1FFFFFFFu))});
    char bytes[256];
    for (uint32_t offset = 0; offset < length;) {
        const uint32_t count = std::min<uint32_t>(sizeof(bytes), length - offset);
        for (uint32_t i = 0; i < count; ++i) bytes[i] = MEM_BU(offset + i, (gpr)address);
        std::fwrite(bytes, 1, count, stdout);
        offset += count;
    }
}

extern "C" void recomp_get_window_resolution(uint8_t* rdram, recomp_context* context) {
    int width, height;
    recompui::get_window_size(width, height);
    const auto width_out = _arg<0, PTR(uint32_t)>(rdram, context);
    const auto height_out = _arg<1, PTR(uint32_t)>(rdram, context);
    if (kseg0_range(uint32_t(width_out), 4) && !(uint32_t(width_out) & 3)) MEM_W(0, width_out) = width;
    if (kseg0_range(uint32_t(height_out), 4) && !(uint32_t(height_out) & 3)) MEM_W(0, height_out) = height;
}

extern "C" void recomp_get_resolution_scale(uint8_t*, recomp_context* context) {
    _return(context, ultramodern::get_resolution_scale());
}

extern "C" void recomp_get_framebuffer_scale(uint8_t* rdram,recomp_context* context) {
    const unsigned height=_arg<0,unsigned>(rdram,context);
    if(!height || height>4096) {_return(context,0.0f);return;}
    const auto config=ultramodern::renderer::get_graphics_config();
    using Resolution=ultramodern::renderer::Resolution;
    const unsigned reference=std::max(height,60u);
    float scale;
    if(config.res_option>=Resolution::Fixed720p && config.res_option<=Resolution::Fixed4320p) {
        constexpr unsigned heights[]={720,900,1080,1440,2160,4320};
        scale=float(heights[int(config.res_option)-int(Resolution::Fixed720p)])/reference;
    } else if(config.res_option==Resolution::Original || config.res_option==Resolution::Original2x) {
        scale=float(std::max(config.ds_option,1))*(config.res_option==Resolution::Original2x ? 2.0f : 1.0f);
    } else {
        int width,window_height;recompui::get_window_size(width,window_height);
        scale=window_height>0 ? float(std::max((unsigned(window_height)+reference-1)/reference,1u)) : 1.0f;
    }
    _return(context,scale);
}

extern "C" void recomp_get_target_framerate(uint8_t* rdram, recomp_context* context) {
    const auto divisor = _arg<0, uint32_t>(rdram, context);
    if (!divisor || divisor > 60) { _return(context, 0); return; }
    _return(context, ultramodern::get_target_framerate(60 / divisor));
}

extern "C" void recomp_get_target_aspect_ratio(uint8_t* rdram, recomp_context* context) {
    const float original = _arg<0, float>(rdram, context);
    const auto config = ultramodern::renderer::get_graphics_config();
    int width, height;
    recompui::get_window_size(width, height);
    const float target = config.ar_option == ultramodern::renderer::AspectRatio::Expand && height > 0
        ? std::max(static_cast<float>(width) / height, original) : original;
    _return(context, target);
}

extern "C" void recomp_get_target_hud_aspect_ratio(uint8_t* rdram, recomp_context* context) {
    const float original = _arg<0, float>(rdram, context);
    const auto config = ultramodern::renderer::get_graphics_config();
    int width, height;
    recompui::get_window_size(width, height);
    float target = config.ar_option == ultramodern::renderer::AspectRatio::Expand && height > 0
        ? std::max(static_cast<float>(width) / height, original) : original;
    if (config.hr_option == ultramodern::renderer::HUDRatioMode::Original) target = original;
    if (config.hr_option == ultramodern::renderer::HUDRatioMode::Clamp16x9) target = std::min(target, 16.0f / 9.0f);
    _return(context, target);
}

extern "C" void recomp_prepare_racer_lighting(uint8_t *rdram, recomp_context *context) {
    _return(context, recompui::renderer::request_raster_lighting(_arg<0, int>(rdram, context) != 0) ? 1 : 0);
}
