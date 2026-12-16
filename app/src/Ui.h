#pragma once
// Look of the whole interface: near-black panels, moss fields, cream text and gold accents (the colours of
// the logo). Shared by the map overlays (GameCanvas) and the bottom bar (BuildBar).
#include <gui/Shape.h>
#include <cmath>
#include <map>
#include <memory>
#include <tuple>

namespace ui
{
constexpr td::ColorID Panel = td::ColorID::Black;
constexpr td::ColorID Field = td::ColorID::Moss;            // rows, cards, buttons on a panel
constexpr td::ColorID FieldHot = td::ColorID::DarkOliveGreen;   // ... under the cursor; also thin outlines
constexpr td::ColorID Text = td::ColorID::Beige;
constexpr td::ColorID Muted = td::ColorID::Sage;
constexpr td::ColorID Accent = td::ColorID::GoldenRod;
constexpr td::ColorID AccentHot = td::ColorID::Gold;
constexpr td::ColorID Danger = td::ColorID::Firebrick;

// Rounded rectangles of natID are prepared shapes, so every size (in screen pixels) is made once and reused.
// `px` = model units per screen pixel (1 in a canvas that is not zoomed).
class Round
{
    std::map<std::tuple<int, int, int, int>, std::unique_ptr<gui::Shape>> _shapes;
    const gui::Shape& get(double w, double h, double r, double line)
    {
        const std::tuple<int, int, int, int> key((int)std::lround(w), (int)std::lround(h), (int)std::lround(r), (int)std::lround(line * 10));
        auto it = _shapes.find(key);
        if (it != _shapes.end()) return *it->second;
        if (_shapes.size() > 800) _shapes.clear();          // many different bar lengths
        auto s = std::make_unique<gui::Shape>();
        const double W = std::max(1, std::get<0>(key)) / 2.0, H = std::max(1, std::get<1>(key)) / 2.0;
        s->createRoundedRect(gui::Rect(-W, -H, W, H), std::min({(double)std::get<2>(key), W, H}), (float)line);
        return *(_shapes[key] = std::move(s));
    }
public:
    void fill(const gui::Rect& r, double radius, td::ColorID c, double px = 1)
    {
        if (r.right - r.left < 0.5 * px || r.bottom - r.top < 0.5 * px) return;
        get((r.right - r.left) / px, (r.bottom - r.top) / px, radius, 1)
            .drawFillAtPointWithScale(c, gui::Point((r.left + r.right) / 2, (r.top + r.bottom) / 2), px);
    }
    void wire(const gui::Rect& r, double radius, td::ColorID c, double line, double px = 1)
    {
        get((r.right - r.left) / px, (r.bottom - r.top) / px, radius, line)
            .drawWireAtPointWithScale(c, gui::Point((r.left + r.right) / 2, (r.top + r.bottom) / 2), px);
    }
    // soft shadow: thin transparent layers around the box
    static void shadow(const gui::Rect& r, double size, double px = 1)
    {
        for (int i = 1; i <= 6; ++i)
        {
            const double d = size * i / 6 * px;
            gui::Shape::drawRect(gui::Rect(r.left - d, r.top - d * 0.6, r.right + d, r.bottom + d * 1.2), 0.07f, td::ColorID::Black);
        }
    }
};
}
