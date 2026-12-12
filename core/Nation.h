#pragma once
// Per-nation state (spec 3.2). Counts are kept up to date by Game::setOwner().
#include <string>

struct Nation
{
    int id = -1;
    std::string name;           // bots: municipalities of Sarajevo; player name is translated in the GUI
    bool isHuman = false;
    bool isTribe = false;       // gray scripted tribe (no AI, see GameConfig "Tribes")
    double troops = 0;          // troops at home (troops committed to attacks live in Attack)
    int gold = 0;
    double goldFrac = 0;        // fractional gold carried to the next tick (tiles / GOLD_TILE_DIVISOR)
    bool alive = true;
    int tiles = 0;              // owned land tiles
    int cities = 0;             // includes the capital while it is held
    int factories = 0;
    int shields = 0;
    int capitalTile = -1;       // -1 after the capital was captured
    int spawnTile = -1;
    // Personality (aggressive / economic / cautious) is added in milestone 5.
};
