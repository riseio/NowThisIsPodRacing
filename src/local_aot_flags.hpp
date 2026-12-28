#pragma once
#include <array>

namespace racer::local_aot::flags {
#ifdef _WIN32
inline constexpr char target[] = "x86_64-windows-gnu";
inline constexpr char library[] = "game.dll";
#else
inline constexpr char target[] = "x86_64-linux-gnu.2.31";
inline constexpr char library[] = "game.so";
#endif
inline constexpr std::array compile{
    "-O2", "-DNDEBUG", "-fno-strict-aliasing", "-falign-functions=16", "-fexceptions", "-funwind-tables",
    "-msse4.1", "-frounding-math", "-ffp-contract=off", "-fvisibility=hidden", "-fPIC", "-w",
    "-Werror=implicit-function-declaration"
};
inline constexpr std::array link{"-shared", "-O2", "-s"};
}
