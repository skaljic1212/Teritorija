#include "GameCanvas.h"
#include "Icons.h"
#include "AppArgs.h"
#include "Palette.h"
#include <gui/Transformation.h>
#include <gui/ViewScroller.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>

namespace
{
const gui::Font::ID kFontSmall = gui::Font::ID::SystemSmallest;
const gui::Font::ID kFontLabel = gui::Font::ID::SystemSmallerBold;
const gui::Font::ID kFontTitle = gui::Font::ID::SystemLargestBold;
const gui::Font::ID kFontButton = gui::Font::ID::SystemBold;
}

GameCanvas::GameCanvas()
: gui::Canvas({gui::InputDevice::Event::PrimaryClicks, gui::InputDevice::Event::SecondaryClicks,
               gui::InputDevice::Event::Zoom, gui::InputDevice::Event::Keyboard,
               gui::InputDevice::Event::CursorMove, gui::InputDevice::Event::CursorDrag})
, _timer(this, cfg::TICK_MS / 1000.0f, false)
, _strTitle(tr("appTitle"))
, _strPaused(tr("paused"))
{
    // building icons (house / factory / shield), radius 1, scaled when drawn
    icons::createHouse(_star, 0.12f);
    icons::createFactory(_factory, 0.12f);
    icons::createShield(_shield, 0.12f);
    _ring.createCircle(gui::Circle(gui::Point(0, 0), 1.0), 0.03f);
    _badge.createCircle(gui::Circle(gui::Point(0, 0), 1.0), 0.12f);
    // label fonts (bold), sizes in model units: the label grows with the territory
    const float sizes[N_FONTS] = {7, 9, 12, 16, 21, 28, 37, 49};
    _fontsOk = true;
    for (int i = 0; i < N_FONTS; ++i)
        _fontsOk = _fontsOk && _fonts[i].create("Helvetica", sizes[i], gui::Font::Style::Bold, gui::Font::Unit::LogicalPixel);
    for (int i = 0; i < N_UI; ++i)
        for (int b = 0; b < 2; ++b)
            _fontsOk = _fontsOk && _ui[b][i].create("Helvetica", (float)(3.0 * std::pow(1.15, i)),
                                                    b ? gui::Font::Style::Bold : gui::Font::Style::Normal, gui::Font::Unit::LogicalPixel);

    enableResizeEvent(true);
    registerForScrollEvents();      // mouse wheel -> onScroll (zoom)
    _timer.onTimer([this]() { step(); });
    _timer.start();

    startDemo();
}

// ------------------------------------------------------------------ game control

void GameCanvas::newGame(std::uint32_t seed)
{
    const AppArgs& args = AppArgs::get();
    _game = std::make_unique<Game>(seed, 0, cfg::NUM_NATIONS, args.mapW, args.mapH, cfg::NUM_TRIBES, !args.customMap, _difficulty);
    if (args.autopilot) _game->enableAutopilot();
    else _game->deferHumanSpawn();      // the player clicks the start position first
    fitToWindow();                      // show all of Bosnia to choose the start
    _screen = Screen::Playing;
    _iBeam = false;                     // the menu's text cursor is gone
    _cursor = gui::Cursor::Type::Default;
    setCursor(_cursor, true);
    _paused = false;
    _placing = Building::None;
    _flashes.clear();
    _floaters.clear();
    _feed.clear();
    _goldShown.clear();
    _noticesSeen = 0;
    _prevOwner.clear();
    _frontTile.clear();
    _overReported = false;
    refreshRows(true);
    handleModelSizeChanged();
    if (onUpdate) onUpdate();
    reDraw();
    setFocus();
}

void GameCanvas::restart(bool sameSeed)
{
    newGame(sameSeed ? _game->seed() : Rng::randomSeed());
}

void GameCanvas::startDemo()
{
    // start screen background: the AI plays a whole game (the player's nation too) behind the menu
    const AppArgs& args = AppArgs::get();
    _game = std::make_unique<Game>(Rng::randomSeed(), 0, cfg::NUM_NATIONS, args.mapW, args.mapH, cfg::NUM_TRIBES, !args.customMap);
    _game->enableAutopilot();
    _flashes.clear();
    _floaters.clear();
    _prevOwner.clear();
    _frontTile.clear();
    refreshRows(true);
}

void GameCanvas::showMenu()
{
    _screen = Screen::Menu;
    _placing = Building::None;
    startDemo();
    fitToWindow();
    reDraw();
}

void GameCanvas::togglePause()
{
    if (_screen != Screen::Playing) return;
    _paused = !_paused;
    if (onUpdate) onUpdate();
    reDraw();
}

void GameCanvas::setSpeed(int s)
{
    _speed = s;
    if (onUpdate) onUpdate();
}

void GameCanvas::toggleDebug()
{
    _debug = !_debug;
    if (onUpdate) onUpdate();
    reDraw();
}

void GameCanvas::toggleRegions()
{
    _regions = !_regions;
    reDraw();
}

void GameCanvas::nextDebugBot()
{
    int n = (int)_game->nations().size();
    for (int k = 0; k < n; ++k)
    {
        _debugBot = (_debugBot + 1) % n;
        if (_game->bot(_debugBot)) break;
    }
    if (onUpdate) onUpdate();
    reDraw();
}

void GameCanvas::fitToWindow()
{
    _userZoomed = false;
    gui::Rect vis;
    visibleRect(vis);
    if (vis.width() <= 0 || vis.height() <= 0) return;
    double viewW = vis.width() * getScale(), viewH = vis.height() * getScale();
    double s = std::min(viewW / (_game->map().width() * TILE_PX), viewH / (_game->map().height() * TILE_PX));
    scale(std::clamp(s, 0.2, 8.0));
    updateViewport();
    handleModelSizeChanged();
    reDraw();
}

void GameCanvas::onResize(const gui::Size& newSize)
{
    if (newSize.width < 50 || newSize.height < 50) return;
    updateViewport();
    if (_userZoomed) return;
    // visible model width * current scale = view width in screen units (independent of Retina)
    gui::Rect vis;
    visibleRect(vis);
    if (vis.width() <= 0 || vis.height() <= 0) return;
    double viewW = vis.width() * getScale(), viewH = vis.height() * getScale();
    double s = std::min(viewW / (_game->map().width() * TILE_PX), viewH / (_game->map().height() * TILE_PX));
    if (std::abs(s - getScale()) > 0.01) scale(std::clamp(s, 0.2, 8.0));
}

void GameCanvas::zoom(double factor)
{
    _userZoomed = true;
    gui::Rect vis;
    visibleRect(vis);
    gui::Point c((vis.left + vis.right) / 2, (vis.top + vis.bottom) / 2);
    double s = std::clamp(getScale() * factor, 0.2, 8.0);
    scaleToPoint(s, c);
    handleModelSizeChanged();
}

void GameCanvas::cancelAttacks()
{
    if (_screen != Screen::Playing) return;
    int n = _game->cancelAttacks(_game->humanId());
    if (n > 0 && onMessage) onMessage(tr("msgCancelled"));
}

void GameCanvas::startPlacing(Building b)
{
    if (_screen != Screen::Playing) return;
    _placing = (_placing == b) ? Building::None : b;
    if (_placing != Building::None && _game->nation(_game->humanId()).gold < _game->buildCost(_game->humanId(), b))
    {
        _placing = Building::None;
        if (onMessage) onMessage(tr("msgNoGold"));
    }
    if (onUpdate) onUpdate();
    reDraw();
}

void GameCanvas::cancelAttack(int attackId)
{
    if (_screen != Screen::Playing) return;
    for (const Attack& a : _game->attacks())
        if (a.id == attackId && a.attacker == _game->humanId())
        {
            _game->cancelAttack(attackId);
            if (onMessage) onMessage(tr("msgCancelled"));
            if (onUpdate) onUpdate();
            reDraw();
            return;
        }
}

bool GameCanvas::tryBuild(int tile, Building b)
{
    if (_screen != Screen::Playing || tile < 0) return false;
    int me = _game->humanId();
    int cost = _game->buildCost(me, b);
    if (_game->build(me, tile, b))
    {
        td::String s;
        s.format("-%d", cost);
        addFloater(tile, s, td::ColorID::Gold);
        _flashes.push_back({tile, now(), true});
        refreshRows(false);
        reDraw();
        return true;
    }
    if (onMessage)
    {
        const Map& m = _game->map();
        if (m.owner(tile) != me) onMessage(tr("msgBuildOwn"));
        else if (m.tile(tile).building != Building::None) onMessage(tr("msgBuildOccupied"));
        else if (m.isBorder(tile)) onMessage(tr("msgBuildBorder"));
        else onMessage(tr("msgNoGold"));
    }
    return false;
}

// ------------------------------------------------------------------ tick loop (gui::Timer)

void GameCanvas::step()
{
    if (_screen == Screen::Playing && !_paused)
    {
        for (int i = 0; i < _speed && _game->state() == Game::State::Running; ++i)
            _game->tick();
        refreshRows(false);
        processEffects();
        updateFrontTiles();
        if (_game->state() == Game::State::Over && !_overReported)
        {
            _overReported = true;
            _screen = Screen::Over;
            if (onGameOver) onGameOver();
        }
        reDraw();
    }
    else if (_screen == Screen::Menu)       // demo game behind the start screen
    {
        _game->tick();
        if (_game->state() != Game::State::Running) startDemo();
        refreshRows(false);
        reDraw();
    }
    if (onUpdate) onUpdate();
}

// ------------------------------------------------------------------ render cache

int GameCanvas::styleOf(int t) const
{
    const Map& m = _game->map();
    if (m.tile(t).abroad)
    {
        // outside tiles touching Bosnia form a dark outline around the country
        // (2 tiles wide: any Bosnian tile within distance |dx| + |dy| <= 2)
        int x = m.xOf(t), y = m.yOf(t);
        for (int dy = -2; dy <= 2; ++dy)
            for (int dx = -2; dx <= 2; ++dx)
                if (std::abs(dx) + std::abs(dy) <= 2 && (dx || dy) && m.inBounds(x + dx, y + dy) &&
                    !m.tile(m.idx(x + dx, y + dy)).abroad) return -2;
        return 2;
    }
    if (!m.isLand(t)) return 0;
    int o = m.owner(t);
    if (o < 0) return 1;
    return 3 + 2 * o + (m.isBorder(t) ? 1 : 0);
}

// Run-length encoding per row: neighbouring tiles of the same colour become one rectangle.
// Only rows whose colours changed since the last refresh are rebuilt.
void GameCanvas::refreshRows(bool force)
{
    const Map& m = _game->map();
    const int W = m.width(), H = m.height();
    if (force || (int)_tileStyle.size() != m.size())
    {
        _tileStyle.assign(m.size(), -1);
        _rows.assign(H, {});
        force = true;
    }
    // conquered / lost tiles of the player blink (satisfying feedback)
    const int me = _game->humanId();
    if ((int)_prevOwner.size() != m.size())
    {
        _prevOwner.resize(m.size());
        for (int i = 0; i < m.size(); ++i) _prevOwner[i] = m.owner(i);
    }
    else
    {
        double t = now();
        for (int i = 0; i < m.size(); ++i)
        {
            int o = m.owner(i);
            if (o == _prevOwner[i]) continue;
            if (me >= 0 && (o == me || _prevOwner[i] == me) && _flashes.size() < 4000)
                _flashes.push_back({i, t, o == me});
            _prevOwner[i] = o;
        }
    }
    _rowsRebuilt = 0;
    std::vector<int> row(W);
    for (int y = 0; y < H; ++y)
    {
        bool changed = force;
        for (int x = 0; x < W; ++x)
        {
            row[x] = styleOf(m.idx(x, y));
            if (row[x] != _tileStyle[m.idx(x, y)]) changed = true;
        }
        if (!changed) continue;
        ++_rowsRebuilt;
        std::copy(row.begin(), row.end(), _tileStyle.begin() + m.idx(0, y));
        auto& runs = _rows[y];
        runs.clear();
        int start = 0;
        for (int x = 1; x <= W; ++x)
            if (x == W || row[x] != row[start])
            {
                runs.push_back({start, x - 1, row[start]});
                start = x;
            }
    }

    // nation label positions = centroid of owned tiles
    const int nN = (int)_game->nations().size();
    std::vector<double> sx(nN, 0), sy(nN, 0);
    std::vector<int> cnt(nN, 0);
    for (int i = 0; i < m.size(); ++i)
    {
        int o = m.owner(i);
        if (o < 0) continue;
        sx[o] += m.xOf(i);
        sy[o] += m.yOf(i);
        cnt[o]++;
    }
    _centroid.assign(nN, gui::Point(-1, -1));
    for (int n = 0; n < nN; ++n)
        if (cnt[n]) _centroid[n] = gui::Point((sx[n] / cnt[n] + 0.5) * TILE_PX, (sy[n] / cnt[n] + 0.5) * TILE_PX);
}

// ------------------------------------------------------------------ geometry helpers

// The model is at least as large as the viewport, so the canvas always fills the window;
// the area outside the map is drawn like the land outside Bosnia.
bool GameCanvas::getModelSize(gui::Size& modelSize) const
{
    double s = getScale() > 0 ? getScale() : 1.0;
    modelSize.width = std::max(_game->map().width() * TILE_PX, _viewPxW / s);
    modelSize.height = std::max(_game->map().height() * TILE_PX, _viewPxH / s);
    return true;
}

void GameCanvas::updateViewport()
{
    gui::Rect vis;
    visibleRect(vis);
    if (vis.width() <= 0 || vis.height() <= 0) return;
    double w = vis.width() * getScale(), h = vis.height() * getScale();
    if (std::abs(w - _viewPxW) < 0.5 && std::abs(h - _viewPxH) < 0.5) return;
    _viewPxW = w;
    _viewPxH = h;
    handleModelSizeChanged();
}

int GameCanvas::tileAt(const gui::Point& p) const
{
    int x = (int)std::floor(p.x / TILE_PX), y = (int)std::floor(p.y / TILE_PX);
    if (!_game->map().inBounds(x, y)) return -1;
    return _game->map().idx(x, y);
}

gui::Rect GameCanvas::tileRect(int t) const
{
    const Map& m = _game->map();
    double x = m.xOf(t) * TILE_PX, y = m.yOf(t) * TILE_PX;
    return gui::Rect(x, y, x + TILE_PX, y + TILE_PX);
}

gui::Point GameCanvas::regionCenter(int r) const
{
    const Region& R = _game->regions().region(r);
    return gui::Point((R.cx + 0.5) * TILE_PX, (R.cy + 0.5) * TILE_PX);
}

void GameCanvas::visibleRect(gui::Rect& r) const
{
    getVisiblePartInModelCoordinates(r);
    if (_mapSpace)
    {
        gui::Point o = mapOffset();
        r.left -= o.x; r.right -= o.x; r.top -= o.y; r.bottom -= o.y;
    }
}

gui::Point GameCanvas::mapOffset() const
{
    double s = getScale() > 0 ? getScale() : 1.0;
    double mw = _game->map().width() * TILE_PX, mh = _game->map().height() * TILE_PX;
    return gui::Point(std::max(0.0, (_viewPxW / s - mw) / 2), std::max(0.0, (_viewPxH / s - mh) / 2));
}

// ------------------------------------------------------------------ drawing

void GameCanvas::onDraw(const gui::Rect& rect)
{
    auto t0 = std::chrono::steady_clock::now();
    _buttons.clear();
    gui::Shape::drawRect(rect, pal::Abroad);       // outside the map (wide windows)
    // the map is drawn centred in the window: shift the context, draw in map space, restore
    const gui::Point off = mapOffset();
    gui::Transformation::saveContext();
    gui::Transformation shift;
    shift.translate(off.x, off.y);
    shift.appendToContext();
    _mapSpace = true;
    gui::Rect mrect(rect.left - off.x, rect.top - off.y, rect.right - off.x, rect.bottom - off.y);
    drawMap(mrect);
    drawBuildings(mrect);
    if (_regions) drawRegionGrid();
    if (_screen == Screen::Playing) drawUnderAttack(mrect);
    drawEffects();
    drawLabels();
    drawFrontLabels();
    if (_debug) drawDebugOverlay();
    if (_hoverTile >= 0 && _screen == Screen::Playing)
        gui::Shape::drawRect(tileRect(_hoverTile), td::ColorID::White, 1.0f);
    drawPlacement();
    _mapSpace = false;
    gui::Transformation::restoreContext();
    drawSpawnChoice();      // banner in model space; its tile preview is shifted inside

    _overlayRects.clear();
    if (_screen == Screen::Playing || _screen == Screen::Over || (_screen == Screen::Manual && _beforeManual != Screen::Menu))
    {
        drawHud();
        if (_debug) drawDebugHud();
    }
    if (_screen == Screen::Menu) drawMenu();
    else if (_screen == Screen::Manual) drawManual();
    else if (_screen == Screen::Over) drawOverOverlay();
    else if (_paused)
    {
        gui::Rect vis;
        visibleRect(vis);
        gui::Rect box(vis.left, vis.top + vis.height() / 2 - px(36), vis.right, vis.top + vis.height() / 2 + px(36));
        gui::Shape::drawRect(box, 0.6f, td::ColorID::Black);
        if (const gui::Font* f = uiFont(40, true)) gui::DrawableString::draw(tr("paused"), box, f, td::ColorID::White, td::TextAlignment::Center, td::VAlignment::Center);
        else _strPaused.draw(box, kFontTitle, td::ColorID::White, td::TextAlignment::Center, td::VAlignment::Center);
    }
    if (_iBeam)     // text cursor (I-beam) drawn at the mouse position
    {
        const double h = px(9), w = px(3.5), x = _hoverPt.x, y = _hoverPt.y;
        for (int pass = 0; pass < 2; ++pass)     // white outline, then black
        {
            double o = pass == 0 ? px(1) : 0;
            td::ColorID c = pass == 0 ? td::ColorID::White : td::ColorID::Black;
            gui::Shape::drawRect(gui::Rect(x - px(0.75) - o, y - h - o, x + px(0.75) + o, y + h + o), c);
            gui::Shape::drawRect(gui::Rect(x - w - o, y - h - px(0.75) - o, x + w + o, y - h + px(0.75) + o), c);
            gui::Shape::drawRect(gui::Rect(x - w - o, y + h - px(0.75) - o, x + w + o, y + h + px(0.75) + o), c);
        }
    }
    double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    _frameMs = _frameMs == 0 ? ms : 0.9 * _frameMs + 0.1 * ms;
}

void GameCanvas::drawMap(const gui::Rect& rect)
{
    const Map& m = _game->map();
    int y0 = std::max(0, (int)std::floor(rect.top / TILE_PX));
    int y1 = std::min(m.height() - 1, (int)std::floor(rect.bottom / TILE_PX));
    int x0 = std::max(0, (int)std::floor(rect.left / TILE_PX));
    int x1 = std::min(m.width() - 1, (int)std::floor(rect.right / TILE_PX));
    // overlap of neighbouring rectangles: 1.5 screen pixels (a fixed model overlap shrinks below
    // a pixel when zoomed out and the dark background showed through as lines)
    const double seam = std::max(1.0, px(1.5));
    for (int y = y0; y <= y1; ++y)
        for (const Run& r : _rows[y])
        {
            if (r.x1 < x0 || r.x0 > x1) continue;   // only what intersects the redraw rect
            // the overlap hides anti-aliasing seams between rows at fractional zoom
            gui::Rect rr(r.x0 * TILE_PX, y * TILE_PX, (r.x1 + 1) * TILE_PX + seam, (y + 1) * TILE_PX + seam);
            if (r.style == 0) gui::Shape::drawRect(rr, pal::Water);
            else if (r.style == 1) gui::Shape::drawRect(rr, pal::Neutral);
            else if (r.style == 2) gui::Shape::drawRect(rr, pal::Abroad);
            else if (r.style == -2)     // outline of Bosnia
            {
                gui::Shape::drawRect(rr, td::ColorID::Gray);
            }
            else
            {
                int o = (r.style - 3) / 2;
                if ((r.style - 3) & 1) gui::Shape::drawRect(rr, pal::outline(o));   // outline
                else
                {
                    gui::Shape::drawRect(rr, pal::Neutral);                    // light inside
                    gui::Shape::drawRect(rr, pal::tint(o), pal::fill(o));
                }
            }
        }
}

void GameCanvas::drawBuildingBadge(const gui::Point& c, Building b, int owner, int level, bool capital, bool pending)
{
    const double R = iconR(0.85, capital ? 1.25 : 1.0);
    const td::ColorID col = pending ? td::ColorID::Silver : owner >= 0 ? pal::fill(owner) : td::ColorID::White;
    const td::ColorID ring = pending ? td::ColorID::Gray : capital ? td::ColorID::Gold : b == Building::Shield ? td::ColorID::DeepSkyBlue : td::ColorID::White;
    // dark disc with a ring, the icon inside in the owner's colour
    _badge.drawFillAndWireAtPointWithScale(td::ColorID::Black, ring, c, R);
    const double r = R * 0.62;
    if (b == Building::City)
    {
        _star.drawFillAndWireAtPointWithScale(col, td::ColorID::White, c, r);
        icons::drawHouseWindows(c, r, td::ColorID::Black);
    }
    else if (b == Building::Factory)
    {
        _factory.drawFillAndWireAtPointWithScale(col, td::ColorID::White, c, r);
        icons::drawFactoryWindows(c, r, td::ColorID::Black);
    }
    else
    {
        _shield.drawFillAndWireAtPointWithScale(col, td::ColorID::White, c, r);
        icons::drawShieldCross(c, r, td::ColorID::White, (float)(r * 0.16));
    }
    if (level > 1)      // stack count: small pill above the badge
    {
        td::String n;
        n.format("%d", level);
        const double w = px(level >= 10 ? 17 : 12), h = px(11);
        gui::Rect pill(c.x - w / 2, c.y - R - h * 0.8, c.x + w / 2, c.y - R + h * 0.2);
        gui::Shape::drawRect(pill, td::ColorID::Black, ring, 1.0f);
        textPx(n, pill, 9, true, td::ColorID::White, td::TextAlignment::Center);
    }
}

void GameCanvas::drawBuildings(const gui::Rect& rect)
{
    const Map& m = _game->map();
    for (int i = 0; i < m.size(); ++i)
    {
        Building b = m.tile(i).building;
        if (b == Building::None) continue;
        gui::Rect tRect = tileRect(i);
        if (tRect.right < rect.left || tRect.left > rect.right || tRect.bottom < rect.top || tRect.top > rect.bottom) continue;
        gui::Point c((tRect.left + tRect.right) / 2, (tRect.top + tRect.bottom) / 2);
        int o = m.owner(i);
        bool capital = o >= 0 && _game->nation(o).capitalTile == i;
        drawBuildingBadge(c, b, o, m.tile(i).level, capital, false);
    }
    // under construction (0.5 s): gray badge and a progress bar under it
    for (const Game::PendingView& p : _game->pendingBuilds())
    {
        gui::Rect tRect = tileRect(p.tile);
        if (tRect.right < rect.left || tRect.left > rect.right || tRect.bottom < rect.top || tRect.top > rect.bottom) continue;
        gui::Point c((tRect.left + tRect.right) / 2, (tRect.top + tRect.bottom) / 2);
        const double r = iconR(0.85);
        int lvl = m.tile(p.tile).building == p.b ? m.tile(p.tile).level + 1 : 1;     // stacking: the next number
        drawBuildingBadge(c, p.b, p.nation, lvl, false, true);
        double f = std::clamp(p.progress, 0.0, 1.0);
        gui::Rect bar(c.x - r, c.y + r * 1.15, c.x + r, c.y + r * 1.45);
        gui::Shape::drawRect(bar, td::ColorID::Black);
        gui::Shape::drawRect(gui::Rect(bar.left, bar.top, bar.left + f * bar.width(), bar.bottom), td::ColorID::Gold);
    }
}

namespace
{
// 950 -> "950", 1220 -> "1.22K", 12600 -> "12.6K"
td::String shortNum(double v)
{
    td::String s;
    if (v < 1000) s.format("%.0f", v);
    else if (v < 10000) s.format("%.2fK", v / 1000);
    else if (v < 1e6) s.format("%.1fK", v / 1000);
    else s.format("%.2fM", v / 1e6);
    return s;
}
}

// Name in big letters with the troops below; the size follows the territory size.
void GameCanvas::drawLabels()
{
    static const double fontSize[N_FONTS] = {7, 9, 12, 16, 21, 28, 37, 49};
    for (const Nation& n : _game->nations())
    {
        if (!n.alive || _centroid[n.id].x < 0) continue;
        td::String name = displayName(n.id);
        double target = std::sqrt((double)n.tiles) * 1.25;   // ~ territory width / 6
        int k = 0;
        while (k + 1 < N_FONTS && fontSize[k + 1] <= target) ++k;
        double fs = fontSize[k];
        gui::Point p = _centroid[n.id];
        gui::Rect rName(p.x - fs * 12, p.y - fs * 1.0, p.x + fs * 12, p.y + fs * 0.25);
        gui::Rect rTroops(p.x - fs * 12, p.y + fs * 0.2, p.x + fs * 12, p.y + fs * 0.2 + fontSize[std::max(0, k - 2)] * 1.3);
        td::ColorID c = n.isTribe ? td::ColorID::DimGray : td::ColorID::DarkSlateGray;
        td::String troops = shortNum(n.troops);
        if (_fontsOk)
        {
            gui::DrawableString::draw(name, rName, font(k), c, td::TextAlignment::Center, td::VAlignment::Center);
            gui::DrawableString::draw(troops, rTroops, font(k - 2), c, td::TextAlignment::Center, td::VAlignment::Center);
        }
        else
        {
            td::String s;
            s.format("%s %s", name.c_str(), troops.c_str());
            gui::DrawableString::draw(s, rName, kFontLabel, c, td::TextAlignment::Center, td::VAlignment::Center);
        }
    }
}

void GameCanvas::drawRegionGrid()
{
    const Map& m = _game->map();
    const RegionGraph& rg = _game->regions();
    double W = m.width() * TILE_PX, H = m.height() * TILE_PX, R = cfg::REGION_SIZE * TILE_PX;
    for (int i = 1; i < rg.regionsWide(); ++i)
        gui::Shape::drawLine(gui::Point(i * R, 0), gui::Point(i * R, H), td::ColorID::Black, 0.5f, td::LinePattern::Dot, 0.5f);
    for (int j = 1; j < rg.regionsHigh(); ++j)
        gui::Shape::drawLine(gui::Point(0, j * R), gui::Point(W, j * R), td::ColorID::Black, 0.5f, td::LinePattern::Dot, 0.5f);
    const BotAgent* b = _game->bot(_debugBot);
    for (const Region& r : rg.regions())
    {
        if (!r.isNode) continue;
        td::String s;
        if (b && (int)b->debug().regionCost.size() == rg.count())
            s.format("R%d %.1f", r.id, b->debug().regionCost[r.id]);
        else
            s.format("R%d", r.id);
        gui::Rect box(r.rx * R + 2, r.ry * R + 1, r.rx * R + R, r.ry * R + 12);
        gui::DrawableString::draw(s, box, kFontSmall, td::ColorID::Black);
    }
}

void GameCanvas::drawDebugOverlay()
{
    for (const Nation& n : _game->nations())
    {
        const BotAgent* b = _game->bot(n.id);
        if (!b || !n.alive) continue;
        const BotDebug& d = b->debug();
        td::ColorID c = pal::border(n.id);
        // tiles this bot considers in danger (P(lose) > threshold)
        for (int t : d.dangerTiles)
            gui::Shape::drawRect(tileRect(t), 0.55f, pal::Danger);
        // A* route through region centres, dotted, in the bot's colour
        for (size_t k = 1; k < d.route.size(); ++k)
            gui::Shape::drawLine(regionCenter(d.route[k - 1]), regionCenter(d.route[k]), c, 2.5f, td::LinePattern::Dot);
        if (d.targetTile >= 0 && (d.goal == Goal::Attack || d.goal == Goal::Expand))
        {
            gui::Rect tRect = tileRect(d.targetTile);
            gui::Rect box(tRect.left - 6, tRect.top - 6, tRect.right + 6, tRect.bottom + 6);
            gui::Shape::drawRect(box, c, 2.0f);
            td::String s;
            s.format("P=%.2f EU=%.1f", d.pSuccess, d.eu);
            gui::Rect txt(box.right + 2, box.top - 2, box.right + 120, box.top + 12);
            gui::Shape::drawRect(txt, 0.7f, td::ColorID::White);
            gui::DrawableString::draw(s, txt, kFontSmall, c);
        }
    }
}

// Shop placement preview: the tile under the cursor is outlined green (can build) or red.
void GameCanvas::drawPlacement()
{
    if (_placing == Building::None || _hoverTile < 0 || _screen != Screen::Playing) return;
    bool ok = _game->canBuild(_game->humanId(), _hoverTile, _placing);
    gui::Rect r = tileRect(_hoverTile);
    gui::Point c((r.left + r.right) / 2, (r.top + r.bottom) / 2);
    gui::Rect box(r.left - 3, r.top - 3, r.right + 3, r.bottom + 3);
    gui::Shape::drawRect(box, 0.35f, ok ? td::ColorID::LimeGreen : td::ColorID::Red);
    gui::Shape::drawRect(box, ok ? td::ColorID::LimeGreen : td::ColorID::Red, 1.5f);
    const Tile& ht = _game->map().tile(_hoverTile);
    if (_placing != Building::Shield)       // preview badge (with the stack number it would get)
        drawBuildingBadge(c, _placing, _game->humanId(), ht.building == _placing ? ht.level + 1 : 1, false, false);
    else
    {
        // shield: show the protected area of the new shield and of the ones already built
        const Map& m = _game->map();
        for (int i = 0; i < m.size(); ++i)
            if (m.owner(i) == _game->humanId() && m.tile(i).building == Building::Shield)
                _ring.drawWireAtPointWithScale(td::ColorID::Navy, tileCenter(i), cfg::SHIELD_RADIUS * TILE_PX);
        _ring.drawWireAtPointWithScale(ok ? td::ColorID::LimeGreen : td::ColorID::Red, c, cfg::SHIELD_RADIUS * TILE_PX);
        drawBuildingBadge(c, Building::Shield, _game->humanId(), 1, false, false);
    }
}

// Start of a game: the player chooses where the nation begins.
void GameCanvas::drawSpawnChoice()
{
    if (_screen != Screen::Playing || !_game->awaitingSpawn()) return;
    gui::Rect vis;
    visibleRect(vis);
    double s = getScale() > 0 ? getScale() : 1.0;
    gui::Rect band(vis.left, vis.top, vis.right, vis.top + 48 / s);
    gui::Shape::drawRect(band, 0.7f, td::ColorID::Black);
    if (const gui::Font* f = uiFont(22, true)) gui::DrawableString::draw(tr("pickSpawn"), band, f, td::ColorID::Gold, td::TextAlignment::Center, td::VAlignment::Center);
    else gui::DrawableString::draw(tr("pickSpawn"), band, kFontButton, td::ColorID::White, td::TextAlignment::Center, td::VAlignment::Center);
    if (_hoverTile < 0) return;
    bool ok = _game->canPlaceHuman(_hoverTile);
    gui::Point c = tileCenter(_hoverTile);
    gui::Point o = mapOffset();         // drawn after the map transform is restored
    c.x += o.x; c.y += o.y;
    double r = 4 * TILE_PX;     // about the size of the starting area
    gui::Rect box(c.x - r, c.y - r, c.x + r, c.y + r);
    gui::Shape::drawRect(box, 0.35f, ok ? pal::fill(_game->humanId()) : td::ColorID::Red);
    gui::Shape::drawRect(box, ok ? pal::fill(_game->humanId()) : td::ColorID::Red, 2.0f);
    if (ok) drawBuildingBadge(c, Building::City, _game->humanId(), 1, true, false);
}

// ------------------------------------------------------------------ effects (GUI only)

double GameCanvas::now()
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

gui::Point GameCanvas::tileCenter(int t) const
{
    gui::Rect r = tileRect(t);
    return gui::Point((r.left + r.right) / 2, (r.top + r.bottom) / 2);
}

void GameCanvas::addFloater(int tile, const td::String& s, td::ColorID c, int fnt)
{
    if (tile < 0) return;
    _floaters.push_back({tileCenter(tile), s, c, now(), fnt});
}

void GameCanvas::addFeed(const td::String& s, td::ColorID c)
{
    // the same message within 10 s is not repeated (bots often re-launch attacks)
    for (const FeedItem& f : _feed)
        if (f.text == s && now() - f.t0 < 10.0) return;
    _feed.push_front({s, c, now()});
    while (_feed.size() > 8) _feed.pop_back();
}

void GameCanvas::processEffects()
{
    const int me = _game->humanId();
    auto nameOf = [this, me](int n) { return n == me ? tr("you") : td::String(_game->nation(n).name.c_str()); };
    const auto& ns = _game->notices();
    for (; _noticesSeen < ns.size(); ++_noticesSeen)
    {
        const Notice& n = ns[_noticesSeen];
        td::String s, amount;
        amount.format("+%d", n.amount);
        bool mine = n.actor == me, vsMe = n.victim == me;
        switch (n.type)
        {
        case Notice::Type::AttackLaunched:
            if (vsMe) { s.format(tr("feedAttacked").c_str(), nameOf(n.actor).c_str()); addFeed(s, td::ColorID::Red); }
            break;
        case Notice::Type::TribeDestroyed:
            if (mine)
            {
                s.format(tr("feedTribeMine").c_str(), nameOf(n.victim).c_str(), n.amount);
                addFeed(s, td::ColorID::DarkGreen);
                addFloater(n.tile, amount, td::ColorID::Gold, 5);
            }
            else { s.format(tr("feedTribeOther").c_str(), nameOf(n.actor).c_str(), nameOf(n.victim).c_str()); addFeed(s, td::ColorID::Gray); }
            break;
        case Notice::Type::CapitalCaptured:
            if (mine)
            {
                s.format(tr("feedCapitalMine").c_str(), nameOf(n.victim).c_str(), n.amount);
                addFeed(s, td::ColorID::DarkGreen);
                addFloater(n.tile, amount, td::ColorID::Gold, 5);
            }
            else if (vsMe) { s.format(tr("feedCapitalLost").c_str(), nameOf(n.actor).c_str()); addFeed(s, td::ColorID::Red); }
            else { s.format(tr("feedCapitalOther").c_str(), nameOf(n.actor).c_str(), nameOf(n.victim).c_str()); addFeed(s, td::ColorID::Gray); }
            break;
        case Notice::Type::AttackRepelled:
            if (mine)
            {
                s.format(tr("feedRepelled").c_str(), nameOf(n.victim).c_str(), n.amount);
                addFeed(s, td::ColorID::DarkGreen);
                td::String f;
                f.format("-%d", n.amount);
                addFloater(n.tile, f, td::ColorID::OrangeRed, 4);
            }
            break;
        case Notice::Type::NationEliminated:
            if (mine)
            {
                s.format(tr("feedElimMine").c_str(), nameOf(n.victim).c_str(), n.amount);
                addFeed(s, td::ColorID::DarkGreen);
                addFloater(n.tile, amount, td::ColorID::Gold, 5);
            }
            else if (!vsMe) { s.format(tr("feedElimOther").c_str(), nameOf(n.actor).c_str(), nameOf(n.victim).c_str()); addFeed(s, td::ColorID::Gray); }
            break;
        }
    }
    // gold from tribe tiles: one "+N" per attack every half second
    bool any = false;
    for (const Attack& a : _game->attacks())
    {
        if (a.attacker != me) continue;
        any = true;
        int& shown = _goldShown[a.id];
        if (a.goldGained - shown >= cfg::TRIBE_TILE_GOLD && _game->tickCount() % 5 == 0)
        {
            td::String s;
            s.format("+%d", a.goldGained - shown);
            addFloater(a.lastTile, s, td::ColorID::Gold, 3);
            shown = a.goldGained;
        }
    }
    if (!any) _goldShown.clear();
}

void GameCanvas::drawEffects()
{
    const double t = now(), FLASH = 0.6, FLOAT = 1.6;
    _flashes.erase(std::remove_if(_flashes.begin(), _flashes.end(), [t, FLASH](const Flash& f) { return t - f.t0 > FLASH; }),
                   _flashes.end());
    for (const Flash& f : _flashes)
    {
        float a = (float)(0.85 * (1.0 - (t - f.t0) / FLASH));
        gui::Shape::drawRect(tileRect(f.tile), a, f.good ? td::ColorID::White : td::ColorID::Red);
    }
    _floaters.erase(std::remove_if(_floaters.begin(), _floaters.end(), [t, FLOAT](const Floater& f) { return t - f.t0 > FLOAT; }),
                    _floaters.end());
    static const double fontSize[N_FONTS] = {7, 9, 12, 16, 21, 28, 37, 49};
    for (const Floater& f : _floaters)
    {
        double age = t - f.t0, fs = fontSize[std::clamp(f.font, 0, N_FONTS - 1)];
        gui::Point p(f.p.x, f.p.y - 6 - age * 18);      // rises
        gui::Rect r(p.x - fs * 6, p.y - fs, p.x + fs * 6, p.y + fs * 0.4);
        gui::Rect sh(r.left + 1, r.top + 1, r.right + 1, r.bottom + 1);
        if (_fontsOk)
        {
            gui::DrawableString::draw(f.text, sh, font(f.font), td::ColorID::Black, td::TextAlignment::Center, td::VAlignment::Center);
            gui::DrawableString::draw(f.text, r, font(f.font), f.color, td::TextAlignment::Center, td::VAlignment::Center);
        }
        else
            gui::DrawableString::draw(f.text, r, kFontLabel, f.color, td::TextAlignment::Center, td::VAlignment::Center);
    }
}

// The player's border tiles that an enemy front is pushing on pulse red.
void GameCanvas::drawUnderAttack(const gui::Rect& rect)
{
    const int me = _game->humanId();
    std::vector<int> attackers;
    for (const Attack& a : _game->attacks())
        if (a.active && a.target == me && a.delayTicks == 0) attackers.push_back(a.attacker);
    if (attackers.empty()) return;
    const Map& m = _game->map();
    float pulse = (float)(0.3 + 0.25 * std::sin(now() * 8.0));
    int x0 = std::max(0, (int)(rect.left / TILE_PX)), x1 = std::min(m.width() - 1, (int)(rect.right / TILE_PX));
    int y0 = std::max(0, (int)(rect.top / TILE_PX)), y1 = std::min(m.height() - 1, (int)(rect.bottom / TILE_PX));
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x)
        {
            int i = m.idx(x, y);
            if (m.owner(i) != me) continue;
            for (int att : attackers)
                if (m.touchesOwner(i, att)) { gui::Shape::drawRect(tileRect(i), pulse, td::ColorID::Red); break; }
        }
}

// For every attack of the player (and every attack on the player): the front tile closest to the
// middle of the whole front, where its troop label is drawn.
void GameCanvas::updateFrontTiles()
{
    const int me = _game->humanId();
    const Map& m = _game->map();
    std::map<int, int> next;
    std::vector<int> front;
    for (const Attack& a : _game->attacks())
    {
        if (!a.active || (a.attacker != me && a.target != me)) continue;
        if (a.delayTicks > 0) { next[a.id] = a.focusTile; continue; }   // troops still marching
        battle::frontier(m, a.attacker, a.target, front);
        if (front.empty()) continue;
        double sx = 0, sy = 0;
        for (int t : front) { sx += m.xOf(t); sy += m.yOf(t); }
        sx /= front.size();
        sy /= front.size();
        int best = front[0];
        double bestD = 1e18;
        for (int t : front)
        {
            double d = (m.xOf(t) - sx) * (m.xOf(t) - sx) + (m.yOf(t) - sy) * (m.yOf(t) - sy);
            if (d < bestD) { bestD = d; best = t; }
        }
        next[a.id] = best;
    }
    _frontTile.swap(next);
}

// Troop label on the front: blue box = my attack, red box = an attack on me.
void GameCanvas::drawFrontLabels()
{
    if (_screen == Screen::Menu) return;
    const int me = _game->humanId();
    for (const Attack& a : _game->attacks())
    {
        auto it = _frontTile.find(a.id);
        if (!a.active || it == _frontTile.end() || it->second < 0) continue;
        bool mine = a.attacker == me;
        td::String s;
        if (mine) s = shortNum(a.troops);
        else s.format("%s %s", _game->nation(a.attacker).name.c_str(), shortNum(a.troops).c_str());
        gui::Point c = tileCenter(it->second);
        double w = 9 + 6.5 * s.length(), h = 14;
        gui::Rect box(c.x - w / 2, c.y - h / 2, c.x + w / 2, c.y + h / 2);
        gui::Shape::drawRect(box, mine ? pal::fill(me) : td::ColorID::Red, td::ColorID::White, 1.5f);
        if (_fontsOk)
            gui::DrawableString::draw(s, box, font(2), td::ColorID::White, td::TextAlignment::Center, td::VAlignment::Center);
        else
            gui::DrawableString::draw(s, box, kFontSmall, td::ColorID::White, td::TextAlignment::Center, td::VAlignment::Center);
    }
}

void GameCanvas::addButton(const gui::Rect& r, int id, const td::String& txt)
{
    gui::Shape::drawRect(r, td::ColorID::WhiteSmoke, td::ColorID::DarkSlateGray, 1.5f);
    gui::DrawableString::draw(txt, r, kFontButton, td::ColorID::Black, td::TextAlignment::Center, td::VAlignment::Center);
    _buttons.push_back({r, id});
}

const gui::Font* GameCanvas::uiFont(double screenPx, bool bold) const
{
    if (!_fontsOk) return nullptr;
    double model = px(screenPx);
    int i = (int)std::lround(std::log(std::max(model, 3.0) / 3.0) / std::log(1.15));
    return &_ui[bold ? 1 : 0][std::clamp(i, 0, N_UI - 1)];
}

void GameCanvas::textPx(const td::String& t, const gui::Rect& r, double size, bool bold, td::ColorID c, td::TextAlignment a, td::VAlignment v)
{
    if (const gui::Font* f = uiFont(size, bold))
        gui::DrawableString::draw(t, r, f, c, a, v, td::TextEllipsize::End);
    else
        gui::DrawableString::draw(t, r, bold ? kFontButton : kFontSmall, c, a, v, td::TextEllipsize::End);
}

// dark translucent panel with a thin accent line on top
void GameCanvas::panelPx(const gui::Rect& r, td::ColorID accent)
{
    gui::Shape::drawRect(r, 0.78f, td::ColorID::Black);
    gui::Shape::drawRect(r, td::ColorID::DimGray, 1.0f);
    gui::Shape::drawRect(gui::Rect(r.left, r.top, r.right, r.top + px(3)), accent);
    _overlayRects.push_back(r);
}

td::String GameCanvas::displayName(int n) const
{
    const Nation& nat = _game->nation(n);
    if (nat.isHuman) return _playerName.empty() ? tr("you") : td::String(_playerName.c_str());
    return td::String(nat.name.c_str());
}

td::String GameCanvas::difficultyName() const
{
    static const char* ids[3] = {"diffEasy", "diffNormal", "diffHard"};
    return tr(ids[(int)_difficulty]);
}

void GameCanvas::showManual()
{
    if (_screen == Screen::Manual) return;
    _beforeManual = _screen;
    _pausedBeforeManual = _paused;
    if (_screen == Screen::Playing) _paused = true;
    _screen = Screen::Manual;
    reDraw();
}

// Start screen: the AI plays on the map of Bosnia behind a large panel. All sizes are in screen
// pixels (converted with px()), so the panel looks the same at every zoom.
void GameCanvas::drawMenu()
{
    constexpr double K = 0.8;          // menu size
    auto mp = [&](double v) { return px(v * K); };
    gui::Rect vis;
    visibleRect(vis);
    gui::Shape::drawRect(vis, 0.35f, td::ColorID::Black);
    const double cx = (vis.left + vis.right) / 2, cy = (vis.top + vis.bottom) / 2;
    const double W = mp(540), H = mp(600);
    // (gui::Rect normalises top/bottom, so build it with the final bottom)
    const double top = std::max(vis.top + mp(16), cy - H / 2);
    gui::Rect panel(cx - W / 2, top, cx + W / 2, top + H);
    gui::Shape::drawRect(gui::Rect(panel.left + mp(8), panel.top + mp(8), panel.right + mp(8), panel.bottom + mp(8)), 0.45f, td::ColorID::Black);
    gui::Shape::drawRect(panel, 0.94f, td::ColorID::DarkSlateGray);
    gui::Shape::drawRect(panel, td::ColorID::Gold, 2.0f);

    double y = panel.top + mp(34);
    // title with a drop shadow
    textPx(tr("appTitleBig"), gui::Rect(panel.left + mp(3), y + mp(3), panel.right + mp(3), y + mp(86)), 70 * K, true, td::ColorID::Black, td::TextAlignment::Center);
    textPx(tr("appTitleBig"), gui::Rect(panel.left, y, panel.right, y + mp(83)), 70 * K, true, td::ColorID::Gold, td::TextAlignment::Center);
    y += mp(112);

    // player name input
    const double bw = mp(420);
    textPx(tr("yourName"), gui::Rect(cx - bw / 2, y, cx + bw / 2, y + mp(22)), 15 * K, true, td::ColorID::Silver);
    y += mp(26);
    gui::Rect input(cx - bw / 2, y, cx + bw / 2, y + mp(50));
    if (_nameFocus)     // focused: gold glow around the box
        gui::Shape::drawRect(gui::Rect(input.left - mp(4), input.top - mp(4), input.right + mp(4), input.bottom + mp(4)), 0.35f, td::ColorID::Gold);
    gui::Shape::drawRect(input, td::ColorID::WhiteSmoke, _nameFocus ? td::ColorID::Gold : td::ColorID::Gray, _nameFocus ? 2.5f : 1.0f);
    _buttons.push_back({input, BtnNameBox});
    const gui::Rect inner(input.left + mp(14), input.top, input.right - mp(10), input.bottom);
    const gui::Font* fName = uiFont(22 * K, true);
    if (_playerName.empty())
        textPx(_nameFocus ? tr("namePlaceholder") : tr("nameClick"), gui::Rect(inner.left + mp(6), inner.top, inner.right, inner.bottom), 18 * K, false, td::ColorID::DarkGray);
    else
        textPx(td::String(_playerName.c_str()), inner, 22 * K, true, td::ColorID::Black);
    // blinking caret after the text (solid for 0.6 s after each key)
    if (_nameFocus && (now() - _caretT0 < 0.6 || std::fmod(now() - _caretT0, 1.0) < 0.55))
    {
        double tw = 0;
        if (!_playerName.empty() && fName)
        {
            gui::Size sz;
            fName->measureString(_playerName.c_str(), _playerName.size(), sz);
            tw = sz.width;
        }
        double xc = std::min(inner.left + tw + mp(2), inner.right - mp(2));
        gui::Shape::drawRect(gui::Rect(xc, input.top + mp(11), xc + mp(2.5), input.bottom - mp(11)), td::ColorID::Black);
    }
    y += mp(62);

    // difficulty: three toggle buttons
    textPx(tr("difficulty"), gui::Rect(cx - bw / 2, y, cx + bw / 2, y + mp(22)), 15 * K, true, td::ColorID::Silver);
    y += mp(26);
    {
        const double gap = mp(8), dw = (bw - 2 * gap) / 3;
        const td::ColorID accent[3] = {td::ColorID::MediumSeaGreen, td::ColorID::GoldenRod, td::ColorID::Crimson};
        const char* keys[3] = {"diffEasy", "diffNormal", "diffHard"};
        for (int i = 0; i < 3; ++i)
        {
            gui::Rect b(cx - bw / 2 + i * (dw + gap), y, cx - bw / 2 + i * (dw + gap) + dw, y + mp(42));
            bool sel = (int)_difficulty == i, hover = hovered(b);
            gui::Shape::drawRect(b, sel ? accent[i] : (hover ? td::ColorID::SlateGray : td::ColorID::DimGray),
                                 sel ? td::ColorID::White : td::ColorID::Black, sel ? 2.5f : 1.0f);
            textPx(tr(keys[i]), b, 18 * K, true, td::ColorID::White, td::TextAlignment::Center);
            _buttons.push_back({b, BtnDiffEasy + i});
        }
    }
    y += mp(62);

    struct B { int id; const char* key; bool primary; };
    const B btns[] = {{BtnNew, "newGame", true}, {BtnHowTo, "howToPlay", false}, {BtnBoard, "showBoard", false}, {BtnExit, "exit", false}};
    for (const B& bt : btns)
    {
        double bh = bt.primary ? mp(64) : mp(48);
        gui::Rect b(cx - bw / 2, y, cx + bw / 2, y + bh);
        bool hover = hovered(b);
        td::ColorID fill = bt.primary ? (hover ? td::ColorID::Gold : td::ColorID::GoldenRod) : (hover ? td::ColorID::SlateGray : td::ColorID::DimGray);
        gui::Shape::drawRect(b, fill, hover ? td::ColorID::White : td::ColorID::Black, hover ? 2.5f : 1.0f);
        textPx(tr(bt.key), b, (bt.primary ? 27 : 19) * K, true, bt.primary ? td::ColorID::Black : td::ColorID::White, td::TextAlignment::Center);
        _buttons.push_back({b, bt.id});
        y += bh + mp(12);
    }
}

// "How to play": the whole manual in two columns
void GameCanvas::drawManual()
{
    gui::Rect vis;
    visibleRect(vis);
    gui::Shape::drawRect(vis, 0.6f, td::ColorID::Black);
    const double cx = (vis.left + vis.right) / 2;
    const double W = std::min(px(1000), vis.width() - px(30)), H = std::min(px(680), vis.height() - px(30));
    const double top = vis.top + std::max(px(15), (vis.height() - H) / 2);
    gui::Rect panel(cx - W / 2, top, cx + W / 2, top + H);
    gui::Shape::drawRect(panel, 0.96f, td::ColorID::DarkSlateGray);
    gui::Shape::drawRect(panel, td::ColorID::Gold, 2.0f);
    textPx(tr("howToPlay"), gui::Rect(panel.left, panel.top + px(12), panel.right, panel.top + px(56)), 32, true, td::ColorID::Gold, td::TextAlignment::Center);

    const int N = 8;
    const double colW = (W - px(60)) / 2, top2 = panel.top + px(70), rowH = (H - px(150)) / 4;
    for (int i = 0; i < N; ++i)
    {
        double x = panel.left + px(20) + (i % 2) * (colW + px(20)), y = top2 + (i / 2) * rowH;
        td::String id;
        id.format("man%dT", i + 1);
        textPx(tr(id.c_str()), gui::Rect(x, y, x + colW, y + px(24)), 18, true, td::ColorID::Gold);
        id.format("man%dB", i + 1);
        // body: one drawn line per '|'
        std::string body = tr(id.c_str()).c_str();
        double ly = y + px(26);
        size_t pos = 0;
        while (pos <= body.size())
        {
            size_t nl = body.find('|', pos);
            std::string line = body.substr(pos, nl == std::string::npos ? std::string::npos : nl - pos);
            textPx(td::String(line.c_str()), gui::Rect(x, ly, x + colW, ly + px(19)), 14, false, td::ColorID::White);
            ly += px(19);
            if (nl == std::string::npos) break;
            pos = nl + 1;
        }
    }
    gui::Rect b(cx - px(150), panel.bottom - px(64), cx + px(150), panel.bottom - px(16));
    bool hover = hovered(b);
    gui::Shape::drawRect(b, hover ? td::ColorID::Gold : td::ColorID::GoldenRod, hover ? td::ColorID::White : td::ColorID::Black, hover ? 2.5f : 1.0f);
    textPx(tr("close"), b, 21, true, td::ColorID::Black, td::TextAlignment::Center);
    _buttons.push_back({b, BtnCloseManual});
}

// Map overlays while playing: my attacks (with cancel buttons) above the bottom bar,
// leaderboard and the event feed at the top right.
void GameCanvas::drawHud()
{
    gui::Rect vis;
    visibleRect(vis);
    const int me = _game->humanId();
    if (me < 0) return;
    td::String s;

    // ---- attacks: bottom left
    std::vector<const Attack*> mine, incoming;
    for (const Attack& a : _game->attacks())
    {
        if (!a.active) continue;
        if (a.attacker == me) mine.push_back(&a);
        else if (a.target == me) incoming.push_back(&a);
    }
    if (!mine.empty() || !incoming.empty())
    {
        const double W = px(360), rowH = px(30);
        int rows = (int)mine.size() + (int)incoming.size();
        double H = px(34) + rows * rowH + px(6);
        gui::Rect panel(vis.left + px(12), vis.bottom - px(12) - H, vis.left + px(12) + W, vis.bottom - px(12));
        panelPx(panel);
        textPx(tr("myAttacks"), gui::Rect(panel.left + px(12), panel.top + px(6), panel.right, panel.top + px(30)), 14, true, td::ColorID::Gold);
        double y = panel.top + px(34);
        for (const Attack* a : mine)
        {
            gui::Rect row(panel.left + px(8), y, panel.right - px(8), y + rowH - px(4));
            gui::Shape::drawRect(row, 0.12f, td::ColorID::White);
            gui::Shape::drawRect(gui::Rect(row.left, row.top, row.left + px(6), row.bottom), a->target < 0 ? pal::Neutral : pal::fill(a->target));
            td::String who = a->target < 0 ? tr("expansion") : displayName(a->target);
            s.format(a->delayTicks > 0 ? tr("attackRowMarch").c_str() : tr("attackRow").c_str(), who.c_str(), a->troops, a->tilesTaken);
            textPx(s, gui::Rect(row.left + px(14), row.top, row.right - px(36), row.bottom), 14, true, td::ColorID::White);
            gui::Rect x(row.right - px(28), row.top + px(2), row.right - px(2), row.bottom - px(2));
            bool hv = hovered(x);
            gui::Shape::drawRect(x, hv ? td::ColorID::Red : td::ColorID::Firebrick, td::ColorID::White, hv ? 1.5f : 0.5f);
            textPx("X", x, 14, true, td::ColorID::White, td::TextAlignment::Center);
            _buttons.push_back({x, BtnCancelAttack + a->id});
            y += rowH;
        }
        for (const Attack* a : incoming)
        {
            gui::Rect row(panel.left + px(8), y, panel.right - px(8), y + rowH - px(4));
            gui::Shape::drawRect(row, 0.25f, td::ColorID::Red);
            s.format(tr("incomingRow").c_str(), displayName(a->attacker).c_str(), a->troops, a->tilesTaken);
            textPx(s, gui::Rect(row.left + px(10), row.top, row.right - px(6), row.bottom), 14, true, td::ColorID::White);
            y += rowH;
        }
    }
    if (_debug) return;     // F1 panel takes the right side

    // ---- leaderboard: top right (5 largest nations + me)
    std::vector<const Nation*> order;
    int tribesAlive = 0, alive = 0;
    for (const Nation& n : _game->nations())
    {
        if (n.isTribe) { tribesAlive += n.alive; continue; }
        alive += n.alive;
        if (n.alive) order.push_back(&n);
    }
    std::sort(order.begin(), order.end(), [](const Nation* a, const Nation* b) { return a->tiles > b->tiles || (a->tiles == b->tiles && a->id < b->id); });
    const double LW = px(270), lineH = px(22);
    int shown = 0;
    bool meShown = false;
    for (size_t k = 0; k < order.size() && k < 5; ++k) { ++shown; meShown = meShown || order[k]->id == me; }
    int lines = shown + (meShown || !_game->nation(me).alive ? 0 : 1);
    gui::Rect lb(vis.right - px(12) - LW, vis.top + px(12), vis.right - px(12), vis.top + px(12) + px(58) + lines * lineH);
    panelPx(lb);
    s.format(tr("leaderTitle").c_str(), alive, _game->numNations(), tribesAlive);
    textPx(s, gui::Rect(lb.left + px(12), lb.top + px(6), lb.right - px(8), lb.top + px(28)), 13, true, td::ColorID::Gold);
    double y = lb.top + px(32);
    auto row = [&](const Nation& n, int rank)
    {
        gui::Shape::drawRect(gui::Rect(lb.left + px(12), y + px(5), lb.left + px(24), y + px(17)), pal::fill(n.id));
        s.format("%d. %s", rank, displayName(n.id).c_str());
        td::ColorID c = n.id == me ? td::ColorID::Gold : td::ColorID::White;
        textPx(s, gui::Rect(lb.left + px(32), y, lb.right - px(76), y + lineH), 13, n.id == me, c);
        s.format("%.1f%%", 100 * _game->landShare(n.id));
        textPx(s, gui::Rect(lb.right - px(76), y, lb.right - px(12), y + lineH), 13, true, c, td::TextAlignment::Right);
        y += lineH;
    };
    for (size_t k = 0; k < order.size() && k < 5; ++k) row(*order[k], (int)k + 1);
    if (!meShown && _game->nation(me).alive)
        for (size_t k = 5; k < order.size(); ++k)
            if (order[k]->id == me) row(*order[k], (int)k + 1);

    // ---- event feed under the leaderboard (recent messages only)
    double fy = lb.bottom + px(8);
    for (const auto& f : _feed)
    {
        if (now() - f.t0 > 12.0) continue;
        gui::Rect r(vis.right - px(12) - LW, fy, vis.right - px(12), fy + px(26));
        gui::Shape::drawRect(r, 0.7f, td::ColorID::Black);
        td::ColorID c = f.color == td::ColorID::DarkGreen ? td::ColorID::LimeGreen : f.color == td::ColorID::Gray ? td::ColorID::Silver : f.color;
        gui::Shape::drawRect(gui::Rect(r.left, r.top, r.left + px(4), r.bottom), c);
        textPx(f.text, gui::Rect(r.left + px(10), r.top, r.right - px(6), r.bottom), 12, true, c);
        fy += px(30);
    }
}

// F1: AI debug panel (A* vs BFS, Monte Carlo, goal tree) as an overlay on the right
void GameCanvas::drawDebugHud()
{
    gui::Rect vis;
    visibleRect(vis);
    const double W = px(420);
    gui::Rect panel(vis.right - px(12) - W, vis.top + px(12), vis.right - px(12), vis.bottom - px(12));
    panelPx(panel, td::ColorID::DodgerBlue);
    double y = panel.top + px(8);
    const double L = panel.left + px(12), R = panel.right - px(10);
    auto line = [&](const td::String& t, td::ColorID c = td::ColorID::White, double size = 12, bool bold = false, double h = 17)
    {
        textPx(t, gui::Rect(L, y, R, y + px(h)), size, bold, c);
        y += px(h);
    };
    td::String s;
    line(tr("dbgTitle"), td::ColorID::LightSkyBlue, 15, true, 22);
    s.format(tr("dbgFrame").c_str(), _frameMs, _game->lastTickMicros() / 1000.0, _rowsRebuilt);
    line(s, td::ColorID::Silver);
    s.format(tr("dbgCostsOf").c_str(), displayName(_debugBot).c_str());
    line(s, td::ColorID::Silver);
    y += px(4);
    for (const Nation& n : _game->nations())
    {
        const BotAgent* b = _game->bot(n.id);
        if (!b || n.isHuman) continue;
        const BotDebug& d = b->debug();
        if (n.id != _debugBot)
        {
            s.format("%s (%s): %s  %.2f ms", n.name.c_str(), b->personality().name, n.alive ? goalName(d.goal) : "-", d.decisionMs);
            line(s, n.alive ? td::ColorID::White : td::ColorID::Gray, 11, false, 15);
            continue;
        }
        y += px(4);
        gui::Shape::drawRect(gui::Rect(L, y, R, y + px(2)), pal::fill(n.id));
        y += px(5);
        s.format("%s  (%s)", n.name.c_str(), b->personality().name);
        line(s, td::ColorID::Gold, 14, true, 20);
        if (!n.alive) continue;
        s.format(tr("dbgGoal").c_str(), goalName(d.goal), d.tick, d.decisionMs);
        line(s);
        std::string path;
        for (size_t i = 0; i < d.goalPath.size(); ++i) { if (i) path += " -> "; path += d.goalPath[i]; }
        size_t pos = 0;
        for (int k = 0; k < 3 && pos < path.size(); ++k)
        {
            size_t take = std::min<size_t>(60, path.size() - pos);
            if (pos + take < path.size())
                for (size_t j = take; j > 20; --j) if (path[pos + j] == ' ') { take = j; break; }
            line(td::String(path.substr(pos, take).c_str()), td::ColorID::LightSkyBlue);
            pos += take;
            while (pos < path.size() && path[pos] == ' ') ++pos;
        }
        if (d.goal == Goal::Attack || d.goal == Goal::Expand)
        {
            s.format(tr("dbgEU").c_str(), d.pSuccess, d.eu, d.share * 100, d.candidates);
            line(s);
            s.format(tr("dbgSearch").c_str(), d.aStar.nodesExpanded, (long)d.aStar.micros, d.bfs.nodesExpanded, (long)d.bfs.micros);
            line(s, td::ColorID::LightSkyBlue);
            s.format(tr("dbgCost").c_str(), d.aStarCost, d.aStarLen, d.bfsCost, d.bfsLen);
            line(s, td::ColorID::LightSkyBlue);
        }
        s.format(tr("dbgMC").c_str(), d.mcRuns, d.mcWork, (int)d.dangerTiles.size());
        line(s, td::ColorID::Silver);
        y += px(6);
    }
}

void GameCanvas::drawOverOverlay()
{
    gui::Rect vis;
    visibleRect(vis);
    gui::Shape::drawRect(vis, 0.45f, td::ColorID::Black);
    double cx = (vis.left + vis.right) / 2, top = vis.top + std::max(px(20), vis.height() / 2 - px(170));
    gui::Rect panel(cx - px(260), top, cx + px(260), top + px(330));
    gui::Shape::drawRect(gui::Rect(panel.left + px(8), panel.top + px(8), panel.right + px(8), panel.bottom + px(8)), 0.45f, td::ColorID::Black);
    gui::Shape::drawRect(panel, 0.94f, td::ColorID::DarkSlateGray);
    bool won = _game->playerWon();
    gui::Shape::drawRect(panel, won ? td::ColorID::Gold : td::ColorID::Crimson, 2.0f);
    auto text = [&](const td::String& t, double y, double h, double size, bool bold, td::ColorID c)
    {
        gui::Rect r(panel.left, y, panel.right, y + h);
        if (const gui::Font* f = uiFont(size, bold)) gui::DrawableString::draw(t, r, f, c, td::TextAlignment::Center, td::VAlignment::Center);
        else gui::DrawableString::draw(t, r, kFontTitle, c, td::TextAlignment::Center, td::VAlignment::Center);
    };
    text(won ? tr("youWon") : tr("youLost"), panel.top + px(18), px(64), 50, true, won ? td::ColorID::Gold : td::ColorID::Tomato);
    int me = _game->humanId();
    long secs = _game->tickCount() * cfg::TICK_MS / 1000;
    td::String l1, l2, l3, l4;
    l1.format("%s: %ld:%02ld", tr("gameTime").c_str(), secs / 60, secs % 60);
    l2.format("%s: %u", tr("seed").c_str(), _game->seed());
    l3.format("%s: %d (%.1f%%)", tr("tilesOwned").c_str(), _game->nation(me).tiles, 100.0 * _game->landShare(me));
    int w = _game->winner();
    if (w >= 0 && w != me) l4.format("%s: %s", tr("winner").c_str(), _game->nation(w).name.c_str());
    const td::String* lines[] = {&l1, &l2, &l3, &l4};
    for (int i = 0; i < 4; ++i) text(*lines[i], panel.top + px(96) + i * px(32), px(30), 19, false, td::ColorID::White);
    gui::Rect b(cx - px(170), panel.bottom - px(70), cx + px(170), panel.bottom - px(18));
    bool hover = _hoverPt.x >= b.left && _hoverPt.x <= b.right && _hoverPt.y >= b.top && _hoverPt.y <= b.bottom;
    gui::Shape::drawRect(b, hover ? td::ColorID::Gold : td::ColorID::GoldenRod, hover ? td::ColorID::White : td::ColorID::Black, hover ? 2.5f : 1.0f);
    if (const gui::Font* f = uiFont(22, true)) gui::DrawableString::draw(tr("backToMenu"), b, f, td::ColorID::Black, td::TextAlignment::Center, td::VAlignment::Center);
    _buttons.push_back({b, BtnBackToMenu});
}

// ------------------------------------------------------------------ input

void GameCanvas::onPrimaryButtonPressed(const gui::InputDevice& inputDevice)
{
    // remember the press; the click is handled on release unless the mouse was dragged
    _pressed = true;
    _dragging = false;
    _pressFrame = inputDevice.getFramePoint();
    _pressModel = inputDevice.getModelPoint();
    if (auto* sc = getScroller()) sc->getVisibleOrigin(_pressOrigin);
}

void GameCanvas::onCursorDragged(const gui::InputDevice& inputDevice)
{
    if (!_pressed) return;
    const gui::Point& f = inputDevice.getFramePoint();
    double dx = f.x - _pressFrame.x, dy = f.y - _pressFrame.y;
    if (!_dragging && dx * dx + dy * dy < 25) return;       // < 5 px: still a click
    _dragging = true;
    auto* sc = getScroller();
    if (!sc) return;
    double s = getScale() > 0 ? getScale() : 1.0;
    sc->scrollVisibleOriginTo(gui::Point(_pressOrigin.x - dx / s, _pressOrigin.y - dy / s));
}

void GameCanvas::onPrimaryButtonReleased(const gui::InputDevice&)
{
    if (!_pressed) return;
    _pressed = false;
    if (_dragging) { _dragging = false; return; }
    handleClick(_pressModel);
}

void GameCanvas::handleClick(const gui::Point& p)
{
    for (auto& [r, id] : _buttons)
        if (p.x >= r.left && p.x <= r.right && p.y >= r.top && p.y <= r.bottom)
        {
            if (id == BtnBackToMenu) showMenu();
            else if (id >= BtnDiffEasy && id <= BtnDiffHard)
            {
                _difficulty = (cfg::Difficulty)(id - BtnDiffEasy);
                if (onDifficulty) onDifficulty((int)_difficulty);
                reDraw();
            }
            else if (id == BtnNameBox) { _nameFocus = true; _caretT0 = now(); reDraw(); }
            else if (id == BtnHowTo) showManual();
            else if (id == BtnCloseManual)
            {
                _screen = _beforeManual;
                _paused = _pausedBeforeManual;
                reDraw();
            }
            else if (id >= BtnCancelAttack) cancelAttack(id - BtnCancelAttack);
            else if (onMenuButton) onMenuButton(id);
            return;
        }
    if (_screen == Screen::Menu && _nameFocus) { _nameFocus = false; reDraw(); }
    if (_screen != Screen::Playing) return;
    for (const gui::Rect& r : _overlayRects)          // HUD panel, not the map
        if (p.x >= r.left && p.x <= r.right && p.y >= r.top && p.y <= r.bottom) return;

    gui::Point o = mapOffset();
    int t = tileAt(gui::Point(p.x - o.x, p.y - o.y));
    if (t < 0) return;
    if (_game->awaitingSpawn())           // first click of a game = start position
    {
        if (_game->placeHuman(t))
        {
            refreshRows(false);
            _flashes.clear();
            addFeed(tr("feedStart"), td::ColorID::DarkGreen);
            if (onUpdate) onUpdate();
        }
        else if (onMessage) onMessage(tr("msgBadSpawn"));
        reDraw();
        return;
    }
    if (_placing != Building::None)       // shop placement: this click builds, never attacks
    {
        if (tryBuild(t, _placing))
        {
            _placing = Building::None;
            if (onUpdate) onUpdate();
        }
        return;
    }
    const Map& m = _game->map();
    int me = _game->humanId();
    if (!m.isLand(t) || m.owner(t) == me) return;
    // Clicking ANY tile of a neutral area / enemy nation that borders me attacks along the
    // whole shared border (the clicked tile is only shown as the attack marker).
    if (_game->issueAttack(me, t, _attackShare) < 0 && onMessage)
    {
        int o = m.owner(t);
        bool borders = false;
        for (int i = 0; i < m.size() && !borders; ++i)
            borders = m.owner(i) == o && m.isLand(i) && m.touchesOwner(i, me);
        if (!borders) onMessage(tr("msgNotAdjacent"));
        else if (o >= 0 && _game->tickCount() < cfg::PEACE_TICKS) onMessage(tr("msgPeace"));
        else onMessage(tr("msgNoTroops"));
    }
}

void GameCanvas::onSecondaryButtonPressed(const gui::InputDevice&)
{
    // right click cancels shop placement
    if (_placing != Building::None)
    {
        _placing = Building::None;
        if (onUpdate) onUpdate();
        reDraw();
    }
}

// Cursor shape over overlays: finger over buttons, a drawn I-beam over the name box.
void GameCanvas::updateCursor()
{
    bool beam = false, finger = false;
    for (auto& [r, id] : _buttons)
        if (hovered(r))
        {
            if (id == BtnNameBox) beam = true;
            else finger = true;
        }
    gui::Cursor::Type want = beam ? gui::Cursor::Type::Invisible : finger ? gui::Cursor::Type::Finger : gui::Cursor::Type::Default;
    if (want != _cursor)
    {
        _cursor = want;
        setCursor(want, true);
    }
    if (beam != _iBeam || beam) { _iBeam = beam; reDraw(); }
}

void GameCanvas::onCursorMoved(const gui::InputDevice& inputDevice)
{
    _hoverPt = inputDevice.getModelPoint();
    updateCursor();
    gui::Point o = mapOffset();
    int t = tileAt(gui::Point(_hoverPt.x - o.x, _hoverPt.y - o.y));
    if (t != _hoverTile)
    {
        _hoverTile = t;
        if (_screen == Screen::Playing && (_paused || _placing != Building::None || _game->awaitingSpawn())) reDraw();
    }
}

bool GameCanvas::onZoom(const gui::InputDevice& inputDevice)
{
    _userZoomed = true;
    double s = std::clamp(getScale() * inputDevice.getScale(), 0.2, 8.0);
    scaleToPoint(s, inputDevice.getModelPoint());
    handleModelSizeChanged();
    return true;
}

bool GameCanvas::onScroll(const gui::InputDevice& inputDevice)
{
    // Mouse wheel zooms around the cursor. Trackpad two-finger scrolling still pans the map
    // (returning false lets the ViewScroller handle it); trackpad pinch zooms via onZoom.
    if (inputDevice.getType() == gui::InputDevice::Type::TrackPad) return false;
    double dy = inputDevice.getScrollDelta().y;
    if (dy == 0) return false;
    _userZoomed = true;
    double s = std::clamp(getScale() * std::pow(1.1, dy > 0 ? 1.0 : -1.0), 0.2, 8.0);
    scaleToPoint(s, inputDevice.getModelPoint());
    handleModelSizeChanged();
    return true;
}

bool GameCanvas::onKeyPressed(const gui::Key& key)
{
    if (_screen == Screen::Manual)
    {
        if (key.isVirtual() && (key.getVirtual() == gui::Key::Virtual::Esc || key.getVirtual() == gui::Key::Virtual::Enter))
        {
            _screen = _beforeManual;
            _paused = _pausedBeforeManual;
            reDraw();
        }
        return true;
    }
    if (_screen == Screen::Menu)    // start screen: keys type the player's name, Enter starts
    {
        const td::UINT4 code = key.getCode();
        const bool enter = key.isEnter() || (key.isVirtual() && key.getVirtual() == gui::Key::Virtual::NumEnter);
        if (enter) { if (onMenuButton) onMenuButton(BtnNew); return true; }
        if (!_nameFocus) return gui::Canvas::onKeyPressed(key);
        // Backspace / Delete: natID may report them as virtual keys or as codes 8 / 127
        if (key.isBackSpace() || key.isDelete() || code == 8 || code == 127 ||
            (key.isVirtual() && (key.getVirtual() == gui::Key::Virtual::BackSpace || key.getVirtual() == gui::Key::Virtual::Delete ||
                                 key.getVirtual() == gui::Key::Virtual::NumDelete)))
        {
            if (!_playerName.empty())
            {
                size_t i = _playerName.size() - 1;      // remove one UTF-8 character
                while (i > 0 && (static_cast<unsigned char>(_playerName[i]) & 0xC0) == 0x80) --i;
                _playerName.erase(i);
            }
            _caretT0 = now();
            reDraw();
            return true;
        }
        if (key.isVirtual() && key.getVirtual() == gui::Key::Virtual::Esc) { _nameFocus = false; reDraw(); return true; }
        // characters: top-row digits arrive as virtual keys, letters (also č ć š ž đ) as UTF-32 codes
        td::UINT4 ch = 0;
        if (key.isVirtual())
        {
            int d = (int)key.getVirtual() - (int)gui::Key::Virtual::Num0;
            if (d >= 0 && d <= 9) ch = '0' + d;
        }
        else if (code >= 32 && code != 127) ch = code;
        else if (key.getChar() >= 32 && key.getChar() < 127) ch = (td::UINT4)key.getChar();
        if (ch && !key.isAltCtrlOrCmdPressed())
        {
            size_t chars = 0;
            for (unsigned char b : _playerName) chars += (b & 0xC0) != 0x80;
            if (chars < 20)
            {
                if (ch < 0x80) _playerName += char(ch);
                else if (ch < 0x800) { _playerName += char(0xC0 | (ch >> 6)); _playerName += char(0x80 | (ch & 0x3F)); }
                else if (ch < 0x10000) { _playerName += char(0xE0 | (ch >> 12)); _playerName += char(0x80 | ((ch >> 6) & 0x3F)); _playerName += char(0x80 | (ch & 0x3F)); }
            }
            _caretT0 = now();
            reDraw();
            return true;
        }
        return gui::Canvas::onKeyPressed(key);
    }
    if (key.isVirtual())
    {
        switch (key.getVirtual())
        {
        case gui::Key::Virtual::Esc:
            if (_placing != Building::None) { _placing = Building::None; if (onUpdate) onUpdate(); reDraw(); }
            else togglePause();
            return true;
        case gui::Key::Virtual::F1: toggleDebug(); return true;
        case gui::Key::Virtual::F2: toggleRegions(); return true;
        case gui::Key::Virtual::F3: nextDebugBot(); return true;
        case gui::Key::Virtual::Enter:
            if (_screen == Screen::Over) { showMenu(); return true; }
            break;
        // natID reports the top-row digits as Num0..Num9 virtual keys
        case gui::Key::Virtual::Num1: startPlacing(Building::City); return true;     // 1 = City
        case gui::Key::Virtual::Num2: startPlacing(Building::Factory); return true;  // 2 = Factory
        case gui::Key::Virtual::Num3: startPlacing(Building::Shield); return true;   // 3 = Shield
        case gui::Key::Virtual::NumPlus: zoom(1.25); return true;
        case gui::Key::Virtual::NumMinus: zoom(0.8); return true;
        default: break;
        }
    }
    else
    {
        char c = key.getChar();     // digits/letters (isASCII() is not reliable for all keys)
        switch (c)
        {
        case 'r': restart(false); return true;
        case 'R': restart(key.isShiftPressed()); return true;     // Shift+R: same seed
        case 'c': case 'C': cancelAttacks(); return true;
        case 'b': case 'B': startPlacing(Building::City); return true;      // shop shortcuts
        case 'f': case 'F': startPlacing(Building::Factory); return true;
        case '1': startPlacing(Building::City); return true;
        case '2': startPlacing(Building::Factory); return true;
        case '3': startPlacing(Building::Shield); return true;
        case 's': case 'S': cycleSpeed(); return true;          // speed x1 -> x2 -> x4
        case '+': case '=': zoom(1.25); return true;
        case '-': case '_': zoom(0.8); return true;
        default: break;
        }
    }
    return gui::Canvas::onKeyPressed(key);
}

// ------------------------------------------------------------------ text

td::String GameCanvas::eventText() const
{
    const GameEvent& e = _game->lastEvent();
    if (e.type == EventType::None) return td::String();
    if ((_game->tickCount() - e.tick) * cfg::TICK_MS > cfg::EVENT_SHOW_MS) return td::String();
    const Nation& n = _game->nation(e.nation);
    td::String name = n.isHuman ? tr("you") : td::String(n.name.c_str());
    td::String s;
    switch (e.type)
    {
    case EventType::Revolt: s.format(tr("evRevolt").c_str(), name.c_str(), e.region, e.amount); break;
    case EventType::Plague: s.format(tr("evPlague").c_str(), name.c_str(), e.amount); break;
    case EventType::Harvest: s.format(tr("evHarvest").c_str(), name.c_str(), e.amount); break;
    default: break;
    }
    return s;
}
