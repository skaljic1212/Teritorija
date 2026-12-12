#pragma once
// Command-line options:  -seed=12345  (start the first game with this seed)
//                        -map=200x120 (map size, for the performance test)
//                        -autopilot   (an AI plays your nation: demo, tests the end screens)
#include <cstdint>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include "GameConfig.h"

struct AppArgs
{
    std::uint32_t seed = 0;
    bool hasSeed = false;
    int mapW = cfg::MAP_W;
    int mapH = cfg::MAP_H;
    bool autopilot = false;
    bool customMap = false;     // -map=WxH given: random lakes map instead of Bosnia     // -autopilot: an AI bot plays the player's nation (demo / testing)

    static AppArgs& get()
    {
        static AppArgs a;
        return a;
    }

    void parse(int argc, const char** argv)
    {
        for (int i = 1; i < argc; ++i)
        {
            const char* s = argv[i];
            if (std::strncmp(s, "-seed=", 6) == 0)
            {
                seed = (std::uint32_t)std::strtoul(s + 6, nullptr, 10);
                hasSeed = true;
            }
            else if (std::strcmp(s, "-autopilot") == 0)
                autopilot = true;
            else if (std::strncmp(s, "-map=", 5) == 0)
            {
                int w = 0, h = 0;
                if (std::sscanf(s + 5, "%dx%d", &w, &h) == 2 && w >= 40 && h >= 30 && w <= 400 && h <= 300)
                {
                    customMap = true;
                    mapW = w;
                    mapH = h;
                }
            }
        }
    }
};
