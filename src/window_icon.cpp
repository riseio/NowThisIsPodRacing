#include <SDL.h>

#if defined(__linux__)
#include "stb/stb_image.h"
#include "app_icon_png.h"
#endif

void racer_set_window_icon(SDL_Window* window) {
#if defined(__linux__)
    if (window == nullptr) return;
    int width = 0, height = 0, channels = 0;
    unsigned char* data = stbi_load_from_memory(reinterpret_cast<const unsigned char*>(racer_app_icon_png),
        static_cast<int>(racer_app_icon_png_size), &width, &height, &channels, 4);
    if (data == nullptr) return;
#if SDL_BYTEORDER == SDL_LIL_ENDIAN
    const Uint32 rmask = 0x000000FF, gmask = 0x0000FF00, bmask = 0x00FF0000, amask = 0xFF000000;
#else
    const Uint32 rmask = 0xFF000000, gmask = 0x00FF0000, bmask = 0x0000FF00, amask = 0x000000FF;
#endif
    SDL_Surface* surface = SDL_CreateRGBSurfaceFrom(data, width, height, 32, width * 4, rmask, gmask, bmask, amask);
    if (surface != nullptr) {
        SDL_SetWindowIcon(window, surface);
        SDL_FreeSurface(surface);
    }
    stbi_image_free(data);
#else
    (void)window;
#endif
}
