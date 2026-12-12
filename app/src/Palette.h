#pragma once
// Colours. natID shapes take only named td::ColorID values (no arbitrary RGB), so every nation
// gets a pair: territory colour + darker border colour.
#include <td/ColorID.h>
#include "GameConfig.h"

namespace pal
{
constexpr td::ColorID Water = td::ColorID::SteelBlue;
constexpr td::ColorID Neutral = td::ColorID::AntiqueWhite;
// Territory look: inner tiles = neutral land tinted with the nation colour at this alpha,
// border tiles = the full colour -> a light area with a strong outline.
constexpr float NationTint = 0.45f;
constexpr float TribeTint = 0.6f;
constexpr td::ColorID Text = td::ColorID::Black;
constexpr td::ColorID Danger = td::ColorID::Red;

constexpr td::ColorID Abroad = td::ColorID::DarkSlateGray;     // outside Bosnia: not playable
constexpr int N_NATION_COLORS = 24;
constexpr td::ColorID NationFill[N_NATION_COLORS] = {
    td::ColorID::DodgerBlue, td::ColorID::Crimson, td::ColorID::LimeGreen, td::ColorID::Orange, td::ColorID::MediumOrchid,
    td::ColorID::Gold, td::ColorID::DeepPink, td::ColorID::Teal, td::ColorID::Chocolate, td::ColorID::Turquoise,
    td::ColorID::OliveDrab, td::ColorID::Tomato, td::ColorID::RoyalBlue, td::ColorID::YellowGreen, td::ColorID::DarkOrange,
    td::ColorID::Orchid, td::ColorID::SeaGreen, td::ColorID::Firebrick, td::ColorID::DarkViolet, td::ColorID::CadetBlue,
    td::ColorID::Coral, td::ColorID::SpringGreen, td::ColorID::MediumSlateBlue, td::ColorID::Sienna};

// Tribes (ids from NUM_NATIONS on) are gray: alternating shades so neighbours stay distinguishable.
constexpr td::ColorID TribeFill[5] = {td::ColorID::Silver, td::ColorID::DarkGray, td::ColorID::LightSlateGray,
                                      td::ColorID::Gray, td::ColorID::SlateGray};
constexpr td::ColorID TribeBorder[5] = {td::ColorID::Gray, td::ColorID::DimGray, td::ColorID::SlateGray,
                                        td::ColorID::DimGray, td::ColorID::Gray};

inline bool isTribe(int nation) { return nation >= cfg::NUM_NATIONS; }
inline td::ColorID fill(int nation)
{
    if (nation < 0) return Neutral;
    return isTribe(nation) ? TribeFill[(nation - cfg::NUM_NATIONS) % 5] : NationFill[nation % N_NATION_COLORS];
}
inline td::ColorID border(int nation)
{
    if (nation < 0) return Neutral;
    return isTribe(nation) ? TribeBorder[(nation - cfg::NUM_NATIONS) % 5] : NationFill[nation % N_NATION_COLORS];
}
// outline drawn on border tiles: nations use their bright colour, tribes a darker gray
inline td::ColorID outline(int nation) { return isTribe(nation) ? border(nation) : fill(nation); }
inline float tint(int nation) { return isTribe(nation) ? TribeTint : NationTint; }
}
