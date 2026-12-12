#pragma once
// Bottom bar under the map: troops (with a fill bar), gold and income, and the shop:
// clickable cards for City and Factory with their current price. Clicking a card starts
// placement mode in the map (GameCanvas::startPlacing); the next click on a valid own tile builds.
// Drawn in its own canvas, so it keeps its size while the map is zoomed.
#include <gui/Canvas.h>
#include <gui/DrawableString.h>
#include <gui/Shape.h>
#include "GameCanvas.h"
#include "Palette.h"

class BuildBar : public gui::Canvas
{
    static constexpr int H = 84;            // bar height
    static constexpr double CARD_W = 150, CARD_H = 72;
    static constexpr int N_SHARES = 4;
    static constexpr double SHARES[N_SHARES] = {0.10, 0.25, 0.50, 0.75};   // attack buttons
    GameCanvas* _canvas;
    gui::Shape _star, _factory, _shield;    // card icons (created once, outside onDraw)
    gui::Rect _cardCity, _cardFactory, _cardShield;
    gui::Rect _shareBtn[N_SHARES];

    static bool inside(const gui::Rect& r, const gui::Point& p)
    {
        return p.x >= r.left && p.x <= r.right && p.y >= r.top && p.y <= r.bottom;
    }

    void text(const td::String& s, double l, double t, double r, double b, gui::Font::ID f, td::ColorID c,
              td::TextAlignment a = td::TextAlignment::Left)
    {
        gui::DrawableString::draw(s, gui::Rect(l, t, r, b), f, c, a, td::VAlignment::Center, td::TextEllipsize::End);
    }

    void drawCard(const gui::Rect& r, Building b, const Game* g, int me)
    {
        int cost = g->buildCost(me, b);
        bool affordable = g->nation(me).gold >= cost;
        bool selected = _canvas->placing() == b;
        gui::Shape::drawRect(r, selected ? 0.6f : 0.35f, selected ? td::ColorID::DimGray : td::ColorID::Black);
        gui::Shape::drawRect(r, selected ? td::ColorID::Gold : td::ColorID::DimGray, selected ? 2.5f : 1.0f);
        gui::Shape::drawRect(gui::Rect(r.left, r.top, r.right, r.top + 3),
                             b == Building::City ? td::ColorID::White : b == Building::Factory ? td::ColorID::Silver : td::ColorID::DeepSkyBlue);
        td::ColorID fg = affordable ? td::ColorID::White : td::ColorID::Gray;
        gui::Point ic(r.left + 24, r.top + 26);
        if (b == Building::City)
            _star.drawFillAndWireAtPointWithScale(affordable ? td::ColorID::White : td::ColorID::Gray, td::ColorID::Black, ic, 14);
        else if (b == Building::Factory)
            _factory.drawFillAndWireAtPointWithScale(affordable ? td::ColorID::LightGray : td::ColorID::Gray, td::ColorID::Black, ic, 11);
        else
            _shield.drawFillAndWireAtPointWithScale(affordable ? td::ColorID::LightSkyBlue : td::ColorID::Gray, td::ColorID::Navy, ic, 12);
        td::String title;
        int key = b == Building::City ? 1 : b == Building::Factory ? 2 : 3;
        title.format("%s  [%d]", (b == Building::City ? tr("city") : b == Building::Factory ? tr("factory") : tr("shield")).c_str(), key);
        text(title, r.left + 46, r.top + 6, r.right - 6, r.top + 26, gui::Font::ID::SystemBold, fg);
        td::String desc;
        if (b == Building::City) desc = tr("cityDesc");
        else if (b == Building::Factory) desc.format(tr("factoryDesc").c_str(), cfg::FACTORY_GOLD * 1000 / cfg::TICK_MS);
        else desc = tr("shieldDesc");
        text(desc, r.left + 46, r.top + 26, r.right - 6, r.top + 44, gui::Font::ID::SystemSmaller, fg);
        td::String price;
        price.format("%d", cost);
        text(price, r.left + 8, r.bottom - 24, r.right - 8, r.bottom - 4, gui::Font::ID::SystemBold,
             affordable ? td::ColorID::Gold : td::ColorID::IndianRed, td::TextAlignment::Center);
    }

public:
    BuildBar(GameCanvas* canvas)
    : gui::Canvas({gui::InputDevice::Event::PrimaryClicks})
    , _canvas(canvas)
    {
        setFixedHeight(H);
        gui::Point star[10];
        for (int i = 0; i < 10; ++i)
        {
            double r = (i % 2 == 0) ? 1.0 : 0.45, a = -M_PI / 2 + i * M_PI / 5;
            star[i] = gui::Point(r * std::cos(a), r * std::sin(a));
        }
        _star.createPolygon(star, 10, 0.08f);
        gui::Point fac[] = {{-1, 1}, {-1, -0.2}, {-0.4, -0.6}, {-0.4, -0.2}, {0.2, -0.6}, {0.2, -1},
                            {0.6, -1}, {0.6, -0.2}, {1, -0.2}, {1, 1}};
        _factory.createPolygon(fac, 10, 0.08f);
        gui::Point sh[] = {{-1, -1}, {1, -1}, {1, 0.1}, {0.6, 0.6}, {0, 1}, {-0.6, 0.6}, {-1, 0.1}};
        _shield.createPolygon(sh, 7, 0.08f);
    }

    // dark section box with a coloured top line
    static void section(const gui::Rect& r, td::ColorID accent)
    {
        gui::Shape::drawRect(r, 0.35f, td::ColorID::Black);
        gui::Shape::drawRect(r, td::ColorID::DimGray, 1.0f);
        gui::Shape::drawRect(gui::Rect(r.left, r.top, r.right, r.top + 3), accent);
    }

    void onDraw(const gui::Rect& rect) override
    {
        gui::Size sz;
        getSize(sz);
        gui::Shape::drawRect(gui::Rect(0, 0, sz.width, sz.height), td::ColorID::DarkSlateGray);
        gui::Shape::drawRect(gui::Rect(0, 0, sz.width, sz.height), 0.55f, td::ColorID::Black);
        _cardCity = _cardFactory = _cardShield = gui::Rect(0, 0, 0, 0);
        for (auto& r : _shareBtn) r = gui::Rect(0, 0, 0, 0);
        const Game* g = _canvas->game();
        if (!g || _canvas->menuLike()) return;
        int me = g->humanId();
        const Nation& n = g->nation(me);
        const double perSec = 1000.0 / cfg::TICK_MS;
        td::String s;
        const double T = 8, B = H - 6;

        // --- troops: fill bar, growth, troops in attacks
        gui::Rect sec(10, T, 280, B);
        section(sec, pal::fill(me));
        double cap = g->troopCap(me);
        text(tr("bbTroops"), sec.left + 10, sec.top + 6, sec.right, sec.top + 24, gui::Font::ID::SystemBold, td::ColorID::White);
        double growth = n.troops < cap ? (cfg::BASE_GROWTH + cfg::TILE_GROWTH * n.tiles + cfg::CITY_GROWTH * n.cities) * perSec : 0;
        s.format(tr("bbTroopsSub").c_str(), growth, g->troopsInAttacks(me));
        text(s, sec.left + 70, sec.top + 6, sec.right - 10, sec.top + 24, gui::Font::ID::SystemSmaller, td::ColorID::Silver, td::TextAlignment::Right);
        gui::Rect bar(sec.left + 10, sec.top + 32, sec.right - 10, sec.top + 58);
        gui::Shape::drawRect(bar, td::ColorID::Black);
        double f = cap > 0 ? std::clamp(n.troops / cap, 0.0, 1.0) : 0.0;
        if (f > 0)
        {
            gui::Rect fill(bar.left, bar.top, bar.left + f * bar.width(), bar.bottom);
            gui::Shape::drawRect(fill, pal::fill(me));
            gui::Shape::drawRect(gui::Rect(fill.left, fill.top, fill.right, fill.top + fill.height() / 2), 0.18f, td::ColorID::White);
        }
        gui::Shape::drawRect(bar, td::ColorID::Gray, 1.0f);
        s.format("%.0f / %.0f", n.troops, cap);
        text(s, bar.left, bar.top, bar.right, bar.bottom, gui::Font::ID::SystemBold, td::ColorID::White, td::TextAlignment::Center);

        // --- attack share: how many of your troops one click sends
        gui::Rect asec(290, T, 290 + 4 * 52 + 18, B);
        section(asec, td::ColorID::Crimson);
        s.format("%s  %.0f", tr("bbAttack").c_str(), n.troops * _canvas->attackShare());
        text(s, asec.left + 10, asec.top + 6, asec.right - 6, asec.top + 24, gui::Font::ID::SystemBold, td::ColorID::White);
        for (int i = 0; i < N_SHARES; ++i)
        {
            gui::Rect r(asec.left + 10 + i * 52, asec.top + 30, asec.left + 10 + i * 52 + 46, asec.top + 60);
            _shareBtn[i] = r;
            bool sel = std::abs(_canvas->attackShare() - SHARES[i]) < 0.005;
            gui::Shape::drawRect(r, sel ? td::ColorID::Gold : td::ColorID::DimGray, sel ? td::ColorID::White : td::ColorID::Gray, sel ? 2.0f : 1.0f);
            s.format("%d%%", (int)std::lround(SHARES[i] * 100));
            text(s, r.left, r.top, r.right, r.bottom, gui::Font::ID::SystemBold, sel ? td::ColorID::Black : td::ColorID::White, td::TextAlignment::Center);
        }

        // --- gold and income
        gui::Rect gsec(asec.right + 10, T, asec.right + 170, B);
        section(gsec, td::ColorID::Gold);
        text(tr("bbGold"), gsec.left + 10, gsec.top + 6, gsec.right, gsec.top + 24, gui::Font::ID::SystemBold, td::ColorID::White);
        s.format("%d", n.gold);
        text(s, gsec.left + 10, gsec.top + 26, gsec.right - 8, gsec.top + 52, gui::Font::ID::SystemLargestBold, td::ColorID::Gold);
        double income = (double(cfg::GOLD_PER_TILE * n.tiles) / cfg::GOLD_TILE_DIVISOR + cfg::FACTORY_GOLD * n.factories) * perSec;
        s.format(tr("bbIncome").c_str(), income);
        text(s, gsec.left + 10, gsec.top + 52, gsec.right - 8, gsec.bottom - 4, gui::Font::ID::SystemSmaller, td::ColorID::Silver);

        // --- shop
        double x = gsec.right + 10, top = T;
        const double ch = B - T;
        _cardCity = gui::Rect(x, top, x + CARD_W, top + ch);
        _cardFactory = gui::Rect(x + CARD_W + 8, top, x + 2 * CARD_W + 8, top + ch);
        _cardShield = gui::Rect(x + 2 * CARD_W + 16, top, x + 3 * CARD_W + 16, top + ch);
        drawCard(_cardCity, Building::City, g, me);
        drawCard(_cardFactory, Building::Factory, g, me);
        drawCard(_cardShield, Building::Shield, g, me);

        // --- hint
        double hx = x + 3 * CARD_W + 30;
        if (hx < sz.width - 60)
            text(_canvas->placing() != Building::None ? tr("placeHint") : tr("shopHint"), hx, 10, sz.width - 10, H - 10,
                 gui::Font::ID::SystemSmaller, _canvas->placing() != Building::None ? td::ColorID::Gold : td::ColorID::Silver);
    }

    void onPrimaryButtonPressed(const gui::InputDevice& inputDevice) override
    {
        const gui::Point& p = inputDevice.getFramePoint();
        if (inside(_cardCity, p)) _canvas->startPlacing(Building::City);
        else if (inside(_cardFactory, p)) _canvas->startPlacing(Building::Factory);
        else if (inside(_cardShield, p)) _canvas->startPlacing(Building::Shield);
        else
        {
            int i = 0;
            while (i < N_SHARES && !inside(_shareBtn[i], p)) ++i;
            if (i == N_SHARES) return;
            _canvas->setAttackShare(SHARES[i]);
        }
        reDraw();
    }
};
