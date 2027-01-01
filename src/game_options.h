#pragma once

enum RacerOption {
    RACER_OPTION_REPLAY_PRIZE,
    RACER_OPTION_DEDICATED_BOOST,
    RACER_OPTION_TWIN_ENGINES,
    RACER_OPTION_ADVANCED_SPECS,
    RACER_OPTION_EXTRA_DROIDS,
    RACER_OPTION_JUNKYARD_DETAILS,
    RACER_OPTION_LEADERBOARD,
    RACER_OPTION_CLEAR_FONTS,
    RACER_OPTION_TWIN_ENGINES_P2,
    RACER_OPTION_RACE_MUSIC,
    RACER_OPTION_WATTO_CHATTER,
    RACER_OPTION_DIFFICULTY,
    RACER_OPTION_AI_LEVEL_MILLI,
    RACER_OPTION_AI_SPREAD_MILLI,
    RACER_OPTION_MODERN_LIGHTING,
    RACER_OPTION_START_MINUTE,
    RACER_OPTION_DAY_SECONDS,
    RACER_OPTION_MUSIC_VOLUME,
    RACER_OPTION_SFX_VOLUME,
    RACER_OPTION_LOCAL_MINUTE,
    RACER_OPTION_REMOVE_FOG,
    RACER_OPTION_EXTENDED_DRAW_DISTANCE,
    RACER_OPTION_AMBIENT_OCCLUSION,
    RACER_OPTION_VOLUMETRICS,
    RACER_OPTION_MOTION_BLUR,
    RACER_OPTION_DEPTH_OF_FIELD,
    RACER_OPTION_EFFECTS,
    RACER_OPTION_WEATHER,
    RACER_OPTION_SMOOTH_MODELS,
    RACER_OPTION_SURFACE_DETAIL,
    RACER_OPTION_GLOW,
    RACER_OPTION_COUNT
};
enum { RACER_VOLUME_IMPORT_PENDING = 256 };

enum RacerAction {
    RACER_ACTION_BOOST,
    RACER_ACTION_LEFT_ENGINE,
    RACER_ACTION_RIGHT_ENGINE,
    RACER_ACTION_DETAILS,
    RACER_ACTION_LIGHTING,
    RACER_ACTION_COUNT
};

enum RacerPrompt { RACER_PROMPT_DIRECTIONS = 18 };

#ifdef __cplusplus
namespace racer {
void initialize_game_options();
void migrate_game_options();
void update_game_options();
void migrate_game_input_profiles();
void initialize_audio_options();
void update_audio_options();
void import_native_audio_levels(unsigned int music, unsigned int effects);
void initialize_controls_tab();
unsigned int game_option(unsigned int option);
float game_action(int player, unsigned int action);
bool take_quit_game_request();
}
#endif
