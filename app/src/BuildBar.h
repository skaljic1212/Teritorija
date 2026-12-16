#pragma once
// Bottom bar under the map: troops (with a fill bar), gold and income, and the shop:
// clickable cards for City and Factory with their current price. Clicking a card starts
// placement mode in the map (GameCanvas::startPlacing); the next click on a valid own tile builds.
// Style: see Ui.h. Drawn in its own canvas, so it keeps its size while the map is zoomed.
#include <gui/Canvas.h>
#include <gui/DrawableString.h>
#include <gui/Shape.h>
#include "GameCanvas.h"
#include "Palette.h"
#include "Icons.h"
#include "Format.h"
#include "Ui.h"

class BuildBar : public gui::Canvas
{
    static constexpr int H = 84;            // bar height
    static constexpr double CARD_W = 150, CARD_H = 72;
    static constexpr int N_SHARES = 4;
    static constexpr double SHARES[N_SHARES] = {0.10, 0.25, 0.50, 0.75};   // attack buttons
    GameCanvas* _canvas;
    ui::Round _round;
    gui::Shape _disc;
    gui::Point _mouse{-1, -1};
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
        const int cost = g->buildCost(me, b);
        const double part = std::clamp(double(g->nation(me).gold) / std::max(1, cost), 0.0, 1.0);
        const bool affordable = part >= 1, selected = _canvas->placing() == b, hover = inside(r, _mouse);
        _round.fill(r, 10, selected || hover ? ui::FieldHot : ui::Field);
        if (selected || (hover && affordable)) _round.wire(r, 10, ui::AccentHot, selected ? 2.5 : 1);
        // icon in a round badge, like on the map
        const gui::Point ic(r.left + 27, r.top + 27);
        _disc.drawFillAndWireAtPointWithScale(ui::Panel, affordable ? ui::AccentHot : ui::FieldHot, ic, 18);
        const td::ColorID fg = affordable ? ui::Text : ui::Muted;
        const gui::Shape& icon = b == Building::City ? _star : b == Building::Factory ? _factory : _shield;
        icon.drawFillAtPointWithScale(affordable ? ui::AccentHot : ui::Muted, ic, 10);
        if (b == Building::City) icons::drawHouseWindows(ic, 10, ui::Panel);
        else if (b == Building::Factory) icons::drawFactoryWindows(ic, 10, ui::Panel);
        else icons::drawShieldCross(ic, 10, ui::Panel, 2.0f);
        text(b == Building::City ? tr("city") : b == Building::Factory ? tr("factory") : tr("shield"), r.left + 52, r.top + 5, r.right - 26, r.top + 23, gui::Font::ID::SystemBold, fg);
        const gui::Rect key(r.right - 24, r.top + 6, r.right - 7, r.top + 22);      // keyboard shortcut
        _round.fill(key, 4, ui::Panel);
        text(b == Building::City ? "1" : b == Building::Factory ? "2" : "3", key.left, key.top, key.right, key.bottom, gui::Font::ID::SystemSmaller, ui::Muted, td::TextAlignment::Center);
        td::String desc;
        if (b == Building::City) desc = tr("cityDesc");
        else if (b == Building::Factory) desc.format(tr("factoryDesc").c_str(), compact(cfg::FACTORY_INCOME * 1000 / cfg::TICK_MS, true).c_str());
        else desc = tr("shieldDesc");
        text(desc, r.left + 52, r.top + 23, r.right - 4, r.top + 40, gui::Font::ID::SystemSmaller, fg);
        // price; the gold fills it up until the building can be bought
        const gui::Rect pr(r.left + 8, r.bottom - 23, r.right - 8, r.bottom - 6);
        _round.fill(pr, 6, ui::Panel);
        _round.fill(gui::Rect(pr.left, pr.top, pr.left + part * pr.width(), pr.bottom), 6, affordable ? ui::AccentHot : td::ColorID::Sepia);
        text(compact(cost, true), pr.left, pr.top, pr.right, pr.bottom, gui::Font::ID::SystemBold, affordable ? td::ColorID::Black : ui::Text, td::TextAlignment::Center);
    }

public:
    BuildBar(GameCanvas* canvas)
    : gui::Canvas({gui::InputDevice::Event::PrimaryClicks, gui::InputDevice::Event::CursorMove})
    , _canvas(canvas)
    {
        setFixedHeight(H);
        icons::createHouse(_star, 0.08f);
        icons::createFactory(_factory, 0.08f);
        icons::createShield(_shield, 0.08f);
        _disc.createCircle(gui::Circle(gui::Point(0, 0), 1.0), 0.08f);
    }

    void onDraw(const gui::Rect& rect) override
    {
        gui::Size sz;
        getSize(sz);
        gui::Shape::drawRect(gui::Rect(0, 0, sz.width, sz.height), ui::Panel);
        gui::Shape::drawRect(gui::Rect(0, 0, sz.width, 1.5), ui::FieldHot);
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
        _round.fill(sec, 10, ui::Field);
        const double cap = g->troopCap(me);
        text(tr("bbTroops"), sec.left + 12, sec.top + 5, sec.right, sec.top + 23, gui::Font::ID::SystemBold, ui::Text);
        const double growth = g->growthPerTick(me) * perSec;
        s.format(tr("bbTroopsSub").c_str(), compact(growth).c_str(), compact(g->troopsInAttacks(me)).c_str());
        text(s, sec.left + 70, sec.top + 5, sec.right - 12, sec.top + 23, gui::Font::ID::SystemSmaller, ui::Text, td::TextAlignment::Right);
        const gui::Rect bar(sec.left + 10, sec.top + 29, sec.right - 10, sec.top + 59);
        _round.fill(bar, 8, ui::Panel);
        const double f = cap > 0 ? std::clamp(n.troops / cap, 0.0, 1.0) : 0.0;
        if (f > 0)
        {
            const gui::Rect fill(bar.left, bar.top, bar.left + std::max(12.0, f * bar.width()), bar.bottom);
            _round.fill(fill, 8, pal::fill(me));
            gui::Shape::drawRect(gui::Rect(fill.left + 6, fill.top + 3, fill.right - 6, fill.top + 11), 0.2f, td::ColorID::White);
        }
        const double best = bar.left + 0.42 * bar.width();      // troops grow fastest around here
        gui::Shape::drawRect(gui::Rect(best - 1, bar.bottom, best + 1, bar.bottom + 5), ui::AccentHot);
        gui::Shape::drawRect(gui::Rect(best - 1, bar.top, best + 1, bar.top + 5), ui::AccentHot);
        s.format("%s / %s", compact(n.troops).c_str(), compact(cap).c_str());
        text(s, bar.left, bar.top, bar.right, bar.bottom, gui::Font::ID::SystemBold, td::ColorID::White, td::TextAlignment::Center);

        // --- attack share: how many of your troops one click sends
        gui::Rect asec(288, T, 288 + 4 * 52 + 14, B);
        _round.fill(asec, 10, ui::Field);
        text(tr("bbAttack"), asec.left + 12, asec.top + 5, asec.right - 6, asec.top + 23, gui::Font::ID::SystemBold, ui::Text);
        text(compact(n.troops * _canvas->attackShare()), asec.left + 60, asec.top + 5, asec.right - 12, asec.top + 23, gui::Font::ID::SystemBold, ui::AccentHot, td::TextAlignment::Right);
        for (int i = 0; i < N_SHARES; ++i)
        {
            gui::Rect r(asec.left + 10 + i * 52, asec.top + 29, asec.left + 10 + i * 52 + 46, asec.top + 59);
            _shareBtn[i] = r;
            const bool sel = std::abs(_canvas->attackShare() - SHARES[i]) < 0.005, hover = inside(r, _mouse);
            _round.fill(r, 8, sel ? ui::AccentHot : hover ? ui::FieldHot : ui::Panel);
            s.format("%d%%", (int)std::lround(SHARES[i] * 100));
            text(s, r.left, r.top, r.right, r.bottom, gui::Font::ID::SystemBold, sel ? td::ColorID::Black : ui::Text, td::TextAlignment::Center);
        }

        // --- gold and income
        gui::Rect gsec(asec.right + 8, T, asec.right + 158, B);
        _round.fill(gsec, 10, ui::Field);
        const gui::Point coin(gsec.left + 28, (gsec.top + gsec.bottom) / 2);
        _disc.drawFillAndWireAtPointWithScale(ui::AccentHot, td::ColorID::Sepia, coin, 16);
        _disc.drawWireAtPointWithScale(td::ColorID::Sepia, coin, 11);
        text(compact(n.gold), gsec.left + 54, gsec.top + 10, gsec.right - 6, gsec.top + 40, gui::Font::ID::SystemLargestBold, ui::AccentHot);
        s.format(tr("bbIncome").c_str(), compact(g->goldPerTick(me) * perSec, true).c_str());
        text(s, gsec.left + 54, gsec.top + 40, gsec.right - 4, gsec.top + 58, gui::Font::ID::SystemSmaller, ui::Text);

        // --- shop
        double x = gsec.right + 8, top = T;
        const double ch = B - T;
        _cardCity = gui::Rect(x, top, x + CARD_W, top + ch);
        _cardFactory = gui::Rect(x + CARD_W + 8, top, x + 2 * CARD_W + 8, top + ch);
        _cardShield = gui::Rect(x + 2 * CARD_W + 16, top, x + 3 * CARD_W + 16, top + ch);
        drawCard(_cardCity, Building::City, g, me);
        drawCard(_cardFactory, Building::Factory, g, me);
        drawCard(_cardShield, Building::Shield, g, me);

        // --- hint
        const double hx = x + 3 * CARD_W + 34;
        if (hx > sz.width - 120) return;
        const bool placing = _canvas->placing() != Building::None;
        const std::string lines = (placing ? tr("placeHint") : tr("shopHint")).c_str();     // '|' separates lines
        double y = T + 8;
        for (size_t pos = 0; pos <= lines.size();)
        {
            const size_t nl = std::min(lines.find('|', pos), lines.size());
            text(td::String(lines.substr(pos, nl - pos).c_str()), hx, y, sz.width - 8, y + 18, gui::Font::ID::SystemSmaller, placing ? ui::AccentHot : ui::Muted);
            y += 18;
            pos = nl + 1;
        }
    }

    void onCursorMoved(const gui::InputDevice& inputDevice) override
    {
        _mouse = inputDevice.getFramePoint();
        bool over = inside(_cardCity, _mouse) || inside(_cardFactory, _mouse) || inside(_cardShield, _mouse);
        for (const gui::Rect& r : _shareBtn) over = over || inside(r, _mouse);
        setCursor(over ? gui::Cursor::Type::Finger : gui::Cursor::Type::Default, true);
        reDraw();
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
