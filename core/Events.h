#pragma once
// Notable moments of a game, collected for the GUI (message feed, effects). Not used by the rules.
struct Notice
{
    enum class Type { AttackLaunched, CapitalCaptured, TribeDestroyed, NationEliminated, AttackRepelled,
                      AllianceMade, AllianceRefused, AllianceEnded, AllianceBroken };     // actor = who did it
    Type type;
    int actor = -1;     // attacker
    int victim = -1;    // target nation / tribe
    int amount = 0;     // gold (capital loot / tribe bonus) or troops sent
    int tile = -1;
    long tick = 0;
};

// Random events (spec 3.5.2): every EVENT_INTERVAL ticks, with probability EVENT_CHANCE,
// one weighted-random event hits a random nation. The GUI turns GameEvent into text.

class Game;

enum class EventType { None, Revolt, Plague, Harvest };

struct GameEvent
{
    EventType type = EventType::None;
    int nation = -1;            // affected nation
    int region = -1;            // Revolt: region that became neutral
    int amount = 0;             // tiles lost / troops lost / gold gained
    long tick = -1;             // when it happened
};

namespace events
{
// Called by Game::tick() every tick; returns an event with type None if nothing happened.
GameEvent maybeTrigger(Game& game);
}
