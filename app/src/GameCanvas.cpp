#include "GameCanvas.h"
#include "Icons.h"
#include "Format.h"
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
, _timer(this, FRAME_S, false)
, _strTitle(tr("appTitle"))
, _strPaused(tr("paused"))
{
    // building icons (house / factory / shield), radius 1, scaled when drawn
    icons::createHouse(_star, 0.12f);
    icons::createFactory(_factory, 0.12f);
    icons::createShield(_shield, 0.12f);
    _ring.createCircle(gui::Circle(gui::Point(0, 0), 1.0), 0.03f);
    _badge.createCircle(gui::Circle(gui::Point(0, 0), 1.0), 0.12f);
    constexpr double PI = 3.14159265358979;
    for (int i = 0; i < 4; ++i) icons::createWedge(_wedge[i], -PI / 2 + i * PI / 2, RING_IN, 0.02);      // top, right, bottom, left
    icons::createSword(_swordR, 0.06f, PI / 4);
    icons::createSword(_swordL, 0.06f, -PI / 4);
    // label fonts (bold), sizes in model units: the label grows with the territory
    const float sizes[N_FONTS] = {7, 9, 12, 16, 21, 28, 37, 49, 65, 86};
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
    _escMenu = false;
    _placing = Building::None;
    _flashes.clear();
    _floaters.clear();
    _goldShown.clear();
    _noticesSeen = 0;
    closeRing();
    _dipMsgs.clear();
    _alertT0 = -100;
    _alertSeen = 0;
    _frontTile.clear();
    _frontPos.clear();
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

void GameCanvas::setEscMenu(bool open)
{
    if (_screen != Screen::Playing) return;
    _escMenu = _paused = open;
    if (onUpdate) onUpdate();
    reDraw();
}

void GameCanvas::showMenu()
{
    _escMenu = _paused = false;
    _screen = Screen::Menu;
    _placing = Building::None;
    _menuT0 = now();
    startDemo();
    fitToWindow();
    reDraw();
}

void GameCanvas::togglePause()
{
    if (_screen != Screen::Playing) return;
    _paused = !_paused;
    _escMenu = false;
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
    _zoomT0 = 0;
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

// After the start position is chosen: glide to it until the start area is START_VIEW of the window width.
void GameCanvas::zoomToStart()
{
    gui::Rect vis;
    visibleRect(vis);
    const int cap = _game->nation(_game->humanId()).capitalTile;
    if (vis.width() <= 0 || cap < 0) return;
    const double viewW = vis.width() * getScale();
    const double startW = 2 * std::sqrt(cfg::START_TILES / 3.14159) * TILE_PX;     // diameter of the start circle
    _zoomFrom = gui::Point((vis.left + vis.right) / 2, (vis.top + vis.bottom) / 2);
    _zoomTo = tileCenter(cap);
    _zoomS0 = getScale();
    _zoomS1 = std::clamp(START_VIEW * viewW / startW, _zoomS0, 8.0);
    _zoomT0 = now();
    _userZoomed = true;
}

void GameCanvas::stepZoom()
{
    if (_zoomT0 <= 0) return;
    const double f = std::min(1.0, (now() - _zoomT0) / ZOOM_S), e = f * f * (3 - 2 * f);       // slow start and end
    const double s = _zoomS0 * std::pow(_zoomS1 / _zoomS0, e);
    // the point in the middle moves so that the start position drifts evenly to the centre of the screen
    const double k = _zoomS1 > _zoomS0 * 1.001 ? (1 / _zoomS0 - 1 / s) / (1 / _zoomS0 - 1 / _zoomS1) : e;
    const gui::Point c(_zoomFrom.x + (_zoomTo.x - _zoomFrom.x) * k, _zoomFrom.y + (_zoomTo.y - _zoomFrom.y) * k);
    scale(s);
    handleModelSizeChanged();
    if (gui::ViewScroller* sc = getScroller())
    {
        const gui::Point o = mapOffset();
        sc->scrollVisibleOriginTo(gui::Point(c.x + o.x - _viewPxW / s / 2, c.y + o.y - _viewPxH / s / 2));
    }
    if (f >= 1.0) _zoomT0 = 0;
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
    _zoomT0 = 0;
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
        s = compact(-(double)cost, true);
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

// Called ~60 times per second. The game itself still runs in fixed ticks of TICK_MS; the frames in
// between show the last tick's conquests bit by bit, so borders flow instead of jumping.
void GameCanvas::step()
{
    const double t = now();
    const double dt = std::clamp(t - _lastStep, 0.0, 0.25);     // after a stall do not try to catch up
    _lastStep = t;
    stepZoom();
    const bool playing = _screen == Screen::Playing && !_paused;
    // at speed x2 / x4 the ticks come more often (not several at once), so every frame has the same work
    const double tickS = cfg::TICK_MS / 1000.0 / (playing ? std::max(1, _speed) : 1);
    if (playing || _screen == Screen::Menu)
    {
        _acc += dt;
        bool ticked = false;
        while (_acc >= tickS)
        {
            _acc -= tickS;
            ticked = true;
            if (playing)
            {
                if (_game->state() == Game::State::Running) _game->tick();
            }
            else                            // demo game behind the start screen
            {
                _game->tick();
                if (_game->state() != Game::State::Running) startDemo();
            }
        }
        if (ticked)
        {
            collectChanges();
            computeCentroids(false);
            if (playing)
            {
                processEffects();
                updateFrontTiles();
            }
        }
        const bool over = _game->state() == Game::State::Over;
        revealChanges(over ? 1.0 : _acc / tickS + FRAME_S / tickS);
        const double glide = 1 - std::exp(-5.0 * dt);       // the same speed at any frame rate
        for (size_t i = 0; i < _centroid.size(); ++i)       // labels glide to their new place
        {
            _centroid[i].x += (_centroidTarget[i].x - _centroid[i].x) * glide;
            _centroid[i].y += (_centroidTarget[i].y - _centroid[i].y) * glide;
        }
        if (playing && over && !_overReported)
        {
            _overReported = true;
            _screen = Screen::Over;
            if (onGameOver) onGameOver();
        }
        reDraw();
    }
    if (onUpdate && t - _lastUpdate >= cfg::TICK_MS / 1000.0 * 0.9)     // HUD and bottom bar: 10 times per second is enough
    {
        _lastUpdate = t;
        onUpdate();
    }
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
    const int o = _prevOwner[t];        // the owner shown on screen
    if (o < 0) return 1;
    int nb[4];
    const int n = m.neighbors(t, nb);
    for (int k = 0; k < n; ++k)
        if (m.isLand(nb[k]) && _prevOwner[nb[k]] != o) return 3 + 2 * o + 1;
    return 3 + 2 * o;
}

// Shows the current state of the game at once (new game, start position chosen, ...).
void GameCanvas::refreshRows(bool force)
{
    const Map& m = _game->map();
    if (force || (int)_tileStyle.size() != m.size() || (int)_prevOwner.size() != m.size())
    {
        _prevOwner.resize(m.size());
        for (int i = 0; i < m.size(); ++i) _prevOwner[i] = m.owner(i);
        _reveal.clear();
        _revealed = 0;
        _tileStyle.resize(m.size());
        for (int i = 0; i < m.size(); ++i) _tileStyle[i] = styleOf(i);
        _shapes.resize(5 + 2 * _game->nations().size());
        for (auto& p : _shapes) if (!p) p = std::make_unique<StyleShape>();
        _dirty.assign(_shapes.size(), 1);
        rebuildShapes();
        computeCentroids(true);
        return;
    }
    collectChanges();
    revealChanges(1.0);
    computeCentroids(true);
}

void GameCanvas::collectChanges()
{
    revealChanges(1.0);             // finish the previous tick first
    const Map& m = _game->map();
    _reveal.clear();
    _revealed = 0;
    for (int i = 0; i < m.size(); ++i)
        if (m.owner(i) != _prevOwner[i]) _reveal.push_back(i);
    // scattered order (hash of the tile): the whole front moves, not a sweep from top to bottom
    auto h = [](int t) { return (std::uint32_t)t * 2654435761u; };
    std::sort(_reveal.begin(), _reveal.end(), [h](int a, int b) { return h(a) < h(b); });
}

void GameCanvas::revealChanges(double fraction)
{
    const size_t end = std::min(_reveal.size(), (size_t)std::ceil(std::clamp(fraction, 0.0, 1.0) * _reveal.size()));
    if (_revealed >= end) return;
    const Map& m = _game->map();
    const int me = _game->humanId();
    const double t = now();
    const size_t begin = _revealed;
    for (; _revealed < end; ++_revealed)
    {
        const int i = _reveal[_revealed], o = m.owner(i);
        // conquered / lost tiles of the player blink (satisfying feedback)
        if (me >= 0 && (o == me || _prevOwner[i] == me) && _flashes.size() < 3000)
            _flashes.push_back({i, t, o == me});
        _prevOwner[i] = o;
    }
    for (size_t k = begin; k < end; ++k)    // the tile and its neighbours may change style (outline)
    {
        int nb[4];
        const int n = m.neighbors(_reveal[k], nb);
        restyle(_reveal[k]);
        for (int j = 0; j < n; ++j) restyle(nb[j]);
    }
    rebuildShapes();
}

void GameCanvas::restyle(int tile)
{
    const int s = styleOf(tile);
    int& old = _tileStyle[tile];
    if (s == old) return;
    _dirty[old + 2] = _dirty[s + 2] = 1;
    old = s;
}

// Rebuilds the shapes of the changed styles. Each row is run-length encoded and equal runs of
// consecutive rows are merged into one rectangle; all rectangles of a style form one path.
void GameCanvas::rebuildShapes()
{
    const Map& m = _game->map();
    const int W = m.width(), H = m.height();
    struct Box { int x0, x1, y0, y1; };
    std::vector<std::vector<Box>> boxes(_shapes.size());
    std::vector<std::vector<size_t>> open(_shapes.size());      // boxes that end in the previous row
    std::vector<std::vector<size_t>> next(_shapes.size());
    _dirty[1 + 2] = 0;              // neutral land is the background: no shape needed
    for (int y = 0; y < H; ++y)
    {
        const int* row = &_tileStyle[m.idx(0, y)];
        for (int x = 0; x < W;)
        {
            int e = x + 1;
            while (e < W && row[e] == row[x]) ++e;
            const int k = row[x] + 2;
            if (_dirty[k])
            {
                bool merged = false;
                for (size_t b : open[k])
                    if (boxes[k][b].x0 == x && boxes[k][b].x1 == e)
                    {
                        boxes[k][b].y1 = y + 1;
                        next[k].push_back(b);
                        merged = true;
                        break;
                    }
                if (!merged)
                {
                    boxes[k].push_back({x, e, y, y + 1});
                    next[k].push_back(boxes[k].size() - 1);
                }
            }
            x = e;
        }
        for (size_t k = 0; k < open.size(); ++k)
            if (_dirty[k]) { open[k].swap(next[k]); next[k].clear(); }
    }
    _rowsRebuilt = 0;
    for (size_t k = 0; k < _shapes.size(); ++k)
    {
        if (!_dirty[k]) continue;
        _dirty[k] = 0;
        ++_rowsRebuilt;
        StyleShape& s = *_shapes[k];
        s.shape = gui::Shape();
        s.used = !boxes[k].empty();
        if (!s.used) continue;
        int x0 = W, x1 = 0, y0 = H, y1 = 0;
        gui::Shape::Bezier path = s.shape.createBezier(1);
        for (const Box& b : boxes[k])
        {
            path.moveTo(gui::Point(b.x0 * TILE_PX, b.y0 * TILE_PX));
            path.lineTo(gui::Point(b.x1 * TILE_PX, b.y0 * TILE_PX));
            path.lineTo(gui::Point(b.x1 * TILE_PX, b.y1 * TILE_PX));
            path.lineTo(gui::Point(b.x0 * TILE_PX, b.y1 * TILE_PX), true);
            x0 = std::min(x0, b.x0); x1 = std::max(x1, b.x1);
            y0 = std::min(y0, b.y0); y1 = std::max(y1, b.y1);
        }
        path.end();
        s.box = gui::Rect(x0 * TILE_PX, y0 * TILE_PX, x1 * TILE_PX, y1 * TILE_PX);
    }
}

// nation label positions = centroid of owned tiles
void GameCanvas::computeCentroids(bool snap)
{
    const Map& m = _game->map();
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
    _centroidTarget.assign(nN, gui::Point(-1, -1));
    for (int n = 0; n < nN; ++n)
        if (cnt[n]) _centroidTarget[n] = gui::Point((sx[n] / cnt[n] + 0.5) * TILE_PX, (sy[n] / cnt[n] + 0.5) * TILE_PX);
    if (snap || (int)_centroid.size() != nN) _centroid = _centroidTarget;
    for (int n = 0; n < nN; ++n)        // appeared or gone: no gliding
        if (_centroid[n].x < 0 || _centroidTarget[n].x < 0) _centroid[n] = _centroidTarget[n];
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
        if (_screen == Screen::Playing) drawAlert();
        drawHud();
        if (_debug) drawDebugHud();
    }
    if (_screen == Screen::Menu) drawMenu();
    else if (_screen == Screen::Manual) drawManual();
    else if (_screen == Screen::Over) drawOverOverlay();
    else if (_escMenu) drawEscMenu();
    else if (_paused)
    {
        gui::Rect vis;
        visibleRect(vis);
        const gui::Point c((vis.left + vis.right) / 2, vis.top + px(92));
        const gui::Rect box(c.x - px(90), c.y - px(22), c.x + px(90), c.y + px(22));
        ui::Round::shadow(box, 8, px(1));
        _round.fill(box, 22, ui::Accent, px(1));
        textPx(tr("paused"), box, 20, true, td::ColorID::Black, td::TextAlignment::Center);
    }
    if (_screen == Screen::Playing && !_escMenu) drawRing();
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
    const gui::Rect all(0, 0, m.width() * TILE_PX, m.height() * TILE_PX);
    auto fill = [&](int style, td::ColorID c)
    {
        const StyleShape& s = *_shapes[style + 2];
        if (!s.used || s.box.right < rect.left || s.box.left > rect.right || s.box.bottom < rect.top || s.box.top > rect.bottom) return;
        s.shape.drawFill(c);
    };
    const int nN = (int)_game->nations().size();
    // A path has no alpha in natID, so the light tint is made the other way round: full colour first,
    // then a transparent layer of the neutral colour over it. Nations get two layers, tribes only the
    // second: (1 - a1) * (1 - a2) = NationTint and 1 - a2 = TribeTint.
    gui::Shape::drawRect(all, pal::Neutral);
    for (int o = 0; o < nN; ++o) if (!pal::isTribe(o)) fill(3 + 2 * o, pal::fill(o));
    gui::Shape::drawRect(all, 1.0f - pal::NationTint / pal::TribeTint, pal::Neutral);
    for (int o = 0; o < nN; ++o) if (pal::isTribe(o)) fill(3 + 2 * o, pal::fill(o));
    gui::Shape::drawRect(all, 1.0f - pal::TribeTint, pal::Neutral);
    fill(0, pal::Water);
    fill(2, pal::Abroad);
    gui::Shape::drawRect(all, pal::Abroad, (float)px(3));      // hides the anti-aliased edge of the map rectangle
    for (int o = 0; o < nN; ++o) fill(3 + 2 * o + 1, pal::outline(o));
    fill(-2, td::ColorID::Gray);            // outline of Bosnia
}

void GameCanvas::drawBuildingBadge(const gui::Point& c, Building b, int owner, int level, bool capital, bool pending)
{
    const double R = badgeR(capital);
    const td::ColorID col = pending ? td::ColorID::Silver : owner >= 0 ? pal::fill(owner) : td::ColorID::White;
    const td::ColorID ring = pending ? td::ColorID::Gray : capital ? td::ColorID::Gold : b == Building::Shield ? td::ColorID::DeepSkyBlue : td::ColorID::White;
    // dark disc with a ring, the icon inside in the owner's colour
    _badge.drawFillAndWireAtPointWithScale(td::ColorID::Black, ring, c, R);
    const double r = R * 0.62;
    const bool details = r > px(4.5);      // windows are invisible on tiny badges: skip them
    if (b == Building::City)
    {
        _star.drawFillAndWireAtPointWithScale(col, td::ColorID::White, c, r);
        if (details) icons::drawHouseWindows(c, r, td::ColorID::Black);
    }
    else if (b == Building::Factory)
    {
        _factory.drawFillAndWireAtPointWithScale(col, td::ColorID::White, c, r);
        if (details) icons::drawFactoryWindows(c, r, td::ColorID::Black);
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
    _badgePts.clear();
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
        _badgePts.push_back(c);
    }
    if (const int me = _game->humanId(); me >= 0 && _screen == Screen::Playing)     // the name keeps clear of the expansion label
        for (const Attack& a : _game->attacks())
            if (a.active && a.attacker == me && a.target < 0) { _badgePts.push_back(expansionPoint()); break; }
    // under construction (2.5 s): gray badge and a progress bar under it
    for (const Game::PendingView& p : _game->pendingBuilds())
    {
        gui::Rect tRect = tileRect(p.tile);
        if (tRect.right < rect.left || tRect.left > rect.right || tRect.bottom < rect.top || tRect.top > rect.bottom) continue;
        gui::Point c((tRect.left + tRect.right) / 2, (tRect.top + tRect.bottom) / 2);
        const double r = badgeR(false);
        int lvl = m.tile(p.tile).building == p.b ? m.tile(p.tile).level + 1 : 1;     // stacking: the next number
        drawBuildingBadge(c, p.b, p.nation, lvl, false, true);
        double f = std::clamp(p.progress, 0.0, 1.0);
        gui::Rect bar(c.x - r, c.y + r * 1.15, c.x + r, c.y + r * 1.45);
        gui::Shape::drawRect(bar, td::ColorID::Black);
        gui::Shape::drawRect(gui::Rect(bar.left, bar.top, bar.left + f * bar.width(), bar.bottom), td::ColorID::Gold);
    }
}

// Name in big letters with the troops below; the size follows the territory size.
void GameCanvas::drawLabels()
{
    static const double fontSize[N_FONTS] = {7, 9, 12, 16, 21, 28, 37, 49, 65, 86};
    gui::Rect vis;
    visibleRect(vis);
    // zoomed out (up to 3 times the size of the whole-map view) the troop numbers are twice as big
    const double fit = std::min(_viewPxW / (_game->map().width() * TILE_PX), _viewPxH / (_game->map().height() * TILE_PX));
    const double zoomed = fit > 0 ? getScale() / fit : 1.0;
    const double troopMul = zoomed <= 3.0 ? 2.0 : zoomed <= 4.5 ? 1.4 : 1.0;
    for (const Nation& n : _game->nations())
    {
        if (!n.alive || _centroid[n.id].x < 0) continue;
        td::String name = displayName(n.id);
        double target = std::sqrt((double)n.tiles) * 1.0;    // ~ territory width / 7
        int k = 0;
        while (k + 1 < N_NAME_FONTS && fontSize[k + 1] <= target) ++k;
        double fs = fontSize[k];
        gui::Point p = _centroid[n.id];
        if (p.x + fs * 6 < vis.left || p.x - fs * 6 > vis.right || p.y + fs * 2 < vis.top || p.y - fs * 2 > vis.bottom) continue;
        int kt = std::max(0, k - 1);
        const double wanted = fontSize[kt] * troopMul;
        while (kt + 1 < N_FONTS && fontSize[kt + 1] <= wanted * 1.1) ++kt;
        const double fsTroops = fontSize[kt];
        // Black text on a dark building badge is unreadable: move the label just below or above the badge,
        // but only if it stays on the nation's own land (the smallest move wins).
        auto covered = [&](double y)
        {
            const double R = badgeR(false);
            for (const gui::Point& b : _badgePts)
                if (std::abs(b.x - p.x) < fs * 2.5 + R && b.y + R > y - fs && b.y - R < y + fs * 0.3 + fsTroops) return true;
            return false;
        };
        if (covered(p.y))
        {
            const double R = badgeR(true);
            double bestY = p.y, bestMove = fs * 5;
            for (const gui::Point& b : _badgePts)
                for (double y : {b.y + R + fs, b.y - R - fs * 0.3 - fsTroops})
                {
                    if (std::abs(y - p.y) >= bestMove || covered(y)) continue;
                    const int t = tileAt(gui::Point(p.x, y));
                    if (t < 0 || _game->map().owner(t) != n.id) continue;
                    bestMove = std::abs(y - p.y);
                    bestY = y;
                }
            p.y = bestY;
        }
        gui::Rect rName(p.x - fs * 12, p.y - fs * 1.0, p.x + fs * 12, p.y + fs * 0.25);
        gui::Rect rTroops(p.x - fs * 12, p.y + fs * 0.2, p.x + fs * 12, p.y + fs * 0.2 + fsTroops * 1.3);
        const bool ally = !n.isTribe && !n.isHuman && _game->allied(_game->humanId(), n.id);
        const td::ColorID c = ally ? td::ColorID::DarkGreen : td::ColorID::Black;
        td::String troops = compact(n.troops);
        if (_fontsOk)
        {
            gui::DrawableString::draw(name, rName, font(k), c, td::TextAlignment::Center, td::VAlignment::Center);
            if (fsTroops >= px(4))      // smaller text is unreadable: do not draw it
                gui::DrawableString::draw(troops, rTroops, font(kt), c, td::TextAlignment::Center, td::VAlignment::Center);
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
    const double tw = textW(tr("pickSpawn"), 18, true), cx = (vis.left + vis.right) / 2;
    const gui::Rect band(cx - tw / 2 - px(52), vis.top + px(14), cx + tw / 2 + px(28), vis.top + px(58));
    ui::Round::shadow(band, 8, px(1));
    _round.fill(band, 22, ui::Panel, px(1));
    _round.wire(band, 22, ui::AccentHot, 2, px(1));
    const gui::Point ic(band.left + px(28), (band.top + band.bottom) / 2);
    _star.drawFillAtPointWithScale(ui::AccentHot, ic, px(10));
    textPx(tr("pickSpawn"), gui::Rect(band.left + px(46), band.top, band.right, band.bottom), 18, true, ui::Text);
    if (_hoverTile < 0) return;
    bool ok = _game->canPlaceHuman(_hoverTile);
    gui::Point c = tileCenter(_hoverTile);
    gui::Point o = mapOffset();         // drawn after the map transform is restored
    c.x += o.x; c.y += o.y;
    // exactly the tiles the start would take (an uneven circle)
    const td::ColorID col = ok ? pal::fill(_game->humanId()) : td::ColorID::Red;
    for (int t : _game->startArea(_game->humanId(), _hoverTile, cfg::START_TILES))
    {
        gui::Rect tr0 = tileRect(t);
        gui::Shape::drawRect(gui::Rect(tr0.left + o.x, tr0.top + o.y, tr0.right + o.x, tr0.bottom + o.y), 0.6f, col);
    }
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

void GameCanvas::processEffects()
{
    const int me = _game->humanId();
    const auto& ns = _game->notices();
    for (; _noticesSeen < ns.size(); ++_noticesSeen)    // numbers that rise from the map, only for my own actions
    {
        const Notice& n = ns[_noticesSeen];
        const int other = n.actor == me ? n.victim : n.actor;
        if (n.actor == me || n.victim == me)
        {
            if (n.type == Notice::Type::AllianceMade) addDipMsg("dipMade", other, td::ColorID::LimeGreen);
            else if (n.type == Notice::Type::AllianceRefused && n.actor != me) addDipMsg("dipRefused", other, td::ColorID::LightCoral);
            else if (n.type == Notice::Type::AllianceEnded) addDipMsg("dipEnded", other, td::ColorID::Silver);
            else if (n.type == Notice::Type::AllianceBroken) addDipMsg("dipBroken", other, td::ColorID::LightCoral);
        }
        if (n.actor != me) continue;
        td::String f;
        switch (n.type)
        {
        case Notice::Type::AttackLaunched:
        case Notice::Type::AllianceMade:
        case Notice::Type::AllianceRefused:
        case Notice::Type::AllianceEnded:
        case Notice::Type::AllianceBroken:
            break;
        case Notice::Type::TribeDestroyed:
        case Notice::Type::CapitalCaptured:
        case Notice::Type::NationEliminated:
            f.format("+%d", n.amount);
            addFloater(n.tile, f, td::ColorID::Gold, 5);
            break;
        case Notice::Type::AttackRepelled:
            f.format("-%d", n.amount);
            addFloater(n.tile, f, td::ColorID::OrangeRed, 4);
            break;
        }
    }
    for (const Attack& a : _game->attacks())
        if (a.active && a.target == me && a.id > _alertSeen)
        {
            _alertSeen = a.id;
            if (now() - _alertT0 > ALERT_S) _alertT0 = now();       // several at once: one warning
        }
    // gold from enemy tiles: one "+N" per attack every half second
    bool any = false;
    for (const Attack& a : _game->attacks())
    {
        if (a.attacker != me) continue;
        any = true;
        int& shown = _goldShown[a.id];
        if (a.goldGained - shown >= cfg::ENEMY_TILE_GOLD && _game->tickCount() % 5 == 0)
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
    const double t = now(), FLASH = 1.0, FLOAT = 1.6;
    _flashes.erase(std::remove_if(_flashes.begin(), _flashes.end(), [t, FLASH](const Flash& f) { return t - f.t0 > FLASH; }),
                   _flashes.end());
    // The front is a glowing wave: a new tile pops up (grows from its middle) in white, turns into the
    // full colour of the nation and then fades slowly into the normal light area behind the front.
    const int me = _game->humanId();
    gui::Rect vis;
    visibleRect(vis);
    for (const Flash& f : _flashes)
    {
        gui::Rect r = tileRect(f.tile);
        if (r.right < vis.left || r.left > vis.right || r.bottom < vis.top || r.top > vis.bottom) continue;
        const double age = (t - f.t0) / FLASH;
        const double HEAD = 0.18;                       // share of the time the tile is white
        if (age < HEAD)
        {
            const double h = age / HEAD, in = (1 - h) * (1 - h) * 0.35 * TILE_PX;
            r = gui::Rect(r.left + in, r.top + in, r.right - in, r.bottom - in);
            gui::Shape::drawRect(r, (float)(0.95 - 0.35 * h), f.good ? td::ColorID::White : td::ColorID::Yellow);
        }
        else
        {
            const double h = 1 - (age - HEAD) / (1 - HEAD);
            gui::Shape::drawRect(r, (float)(0.75 * h * h), f.good ? pal::fill(me) : td::ColorID::Red);
        }
    }
    _floaters.erase(std::remove_if(_floaters.begin(), _floaters.end(), [t, FLOAT](const Floater& f) { return t - f.t0 > FLOAT; }),
                    _floaters.end());
    static const double fontSize[N_FONTS] = {7, 9, 12, 16, 21, 28, 37, 49, 65, 86};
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
        if (!a.active || (a.attacker != me && a.target != me) || a.target < 0) continue;    // expansion has a fixed place
        if (a.delayTicks > 0) { next[a.id] = a.focusTile; continue; }   // troops still marching
        battle::frontier(m, a.attacker, a.target, front);
        if (front.empty()) continue;
        // start where the attack was aimed, then follow the border from there: the label never jumps along the front
        const auto prev = _frontTile.find(a.id);
        const int from = prev != _frontTile.end() && prev->second >= 0 ? prev->second : a.focusTile;
        int best = front[0];
        double bestD = 1e18;
        for (int t : front)
        {
            const double dx = m.xOf(t) - m.xOf(from), dy = m.yOf(t) - m.yOf(from), d = dx * dx + dy * dy;
            if (d < bestD) { bestD = d; best = t; }
        }
        next[a.id] = best;
    }
    _frontTile.swap(next);
    for (auto it = _frontPos.begin(); it != _frontPos.end();)
        it = _frontTile.count(it->first) ? std::next(it) : _frontPos.erase(it);
}

// Troop label on the front: blue box = my attack, red box = an attack on me.
// Troops on neutral land: always just above my capital (the middle of my land without a capital)
gui::Point GameCanvas::expansionPoint() const
{
    const int me = _game->humanId();
    const int cap = _game->nation(me).capitalTile;
    if (cap < 0) return me < (int)_centroid.size() ? _centroid[me] : gui::Point(0, 0);
    const gui::Point c = tileCenter(cap);
    return gui::Point(c.x, c.y - badgeR(true) - px(9));
}

void GameCanvas::drawFrontLabels()
{
    if (_screen == Screen::Menu) return;
    const int me = _game->humanId();
    std::vector<gui::Rect> placed;
    // size in screen pixels, so it is readable at every zoom; attacks on me are drawn last (on top)
    for (int pass = 0; pass < 2; ++pass)
        for (const Attack& a : _game->attacks())
        {
            const bool mine = a.attacker == me;
            if (!a.active || mine != (pass == 0) || (!mine && a.target != me)) continue;
            gui::Point c;
            if (a.target < 0) c = expansionPoint();
            else
            {
                auto it = _frontTile.find(a.id);
                if (it == _frontTile.end() || it->second < 0) continue;
                const gui::Point to = tileCenter(it->second);
                auto pos = _frontPos.emplace(a.id, to).first;       // glides after the border
                pos->second.x += (to.x - pos->second.x) * 0.08;
                pos->second.y += (to.y - pos->second.y) * 0.08;
                c = pos->second;
            }
            const td::String num = compact(a.troops), who = mine ? td::String() : displayName(a.attacker);
            const double numPx = mine ? 9.5 : 10, h = px(mine ? 13 : 23), icon = px(5);
            const double w = std::max(px(9) + 2 * icon + px(0.62 * numPx) * num.length(), mine ? 0.0 : px(8) + px(5) * who.length());
            gui::Rect box(c.x - w / 2, c.y - h / 2, c.x + w / 2, c.y + h / 2);
            for (int tries = 0; tries < 8; ++tries)         // two fronts close together: one label below the other
            {
                const gui::Rect* hit = nullptr;
                for (const gui::Rect& q : placed)
                    if (box.left < q.right && box.right > q.left && box.top < q.bottom && box.bottom > q.top) { hit = &q; break; }
                if (!hit) break;
                box.top = hit->bottom + px(3);
                box.bottom = box.top + h;
            }
            placed.push_back(box);
            gui::Shape::drawRect(gui::Rect(box.left + px(2), box.top + px(2), box.right + px(2), box.bottom + px(2)), 0.4f, td::ColorID::Black);
            gui::Shape::drawRect(box, !mine ? td::ColorID::Red : a.target < 0 ? td::ColorID::MidnightBlue : pal::border(a.target), td::ColorID::White, (float)px(1.2));
            gui::Rect line(box.left, mine ? box.top : box.top + px(10), box.right, box.bottom);
            if (!mine) textPx(who, gui::Rect(box.left, box.top + px(1), box.right, box.top + px(11)), 8.5, true, td::ColorID::White, td::TextAlignment::Center);
            _swordR.drawFillAtPointWithScale(td::ColorID::White, gui::Point(line.left + px(4) + icon * 0.8, (line.top + line.bottom) / 2), icon * 0.8);
            textPx(num, gui::Rect(line.left + px(4) + 1.8 * icon, line.top, line.right - px(3), line.bottom), numPx, true, td::ColorID::White, td::TextAlignment::Center);
        }
}

// Transparent red along the window edge, strongest at the very edge, two blinks.
void GameCanvas::drawAlert()
{
    const double t = (now() - _alertT0) / ALERT_S;
    if (t < 0 || t >= 1) return;
    const double s = std::sin(t * 2 * 3.14159265358979), blink = s * s;     // 0 -> 1 -> 0 -> 1 -> 0
    gui::Rect v;
    visibleRect(v);
    constexpr int N = 16;
    const double d = px(5);
    for (int i = 0; i < N; ++i)
    {
        const float alpha = (float)(0.5 * blink * (1.0 - double(i) / N) * (1.0 - double(i) / N));
        const gui::Rect o(v.left + i * d, v.top + i * d, v.right - i * d, v.bottom - i * d);
        gui::Shape::drawRect(gui::Rect(o.left, o.top, o.right, o.top + d), alpha, td::ColorID::Red);
        gui::Shape::drawRect(gui::Rect(o.left, o.bottom - d, o.right, o.bottom), alpha, td::ColorID::Red);
        gui::Shape::drawRect(gui::Rect(o.left, o.top + d, o.left + d, o.bottom - d), alpha, td::ColorID::Red);
        gui::Shape::drawRect(gui::Rect(o.right - d, o.top + d, o.right, o.bottom - d), alpha, td::ColorID::Red);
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
    ui::Round::shadow(r, 6, px(1));
    _round.fill(r, 9, ui::Panel, px(1));
    _round.wire(r, 9, ui::FieldHot, 1, px(1));
    _round.fill(gui::Rect(r.left + px(8), r.top + px(8), r.left + px(11), r.top + px(20)), 1.5, accent, px(1));     // coloured mark beside the title
    _overlayRects.push_back(r);
}

double GameCanvas::textW(const td::String& t, double size, bool bold) const
{
    gui::Size sz(0, 0);
    if (const gui::Font* f = uiFont(size, bold)) f->measureString(t, sz);
    return sz.width;
}

// 0..1: how far a button is lit up. On the start screen (redrawn all the time) it fades, elsewhere it switches at once.
double GameCanvas::hot(const gui::Rect& r, int id)
{
    const double want = hovered(r) ? 1 : 0;
    double& v = _hot[id];
    if (_screen != Screen::Menu) return v = want;
    v += (want - v) * 0.22;
    return v = std::abs(want - v) < 0.02 ? want : v;
}

// Big box in the middle of the window (pause, end of the game, manual)
void GameCanvas::dialog(const gui::Rect& panel, td::ColorID edge)
{
    gui::Rect vis;
    visibleRect(vis);
    gui::Shape::drawRect(vis, 0.6f, td::ColorID::Black);
    ui::Round::shadow(panel, 18, px(1));
    _round.fill(panel, 18, ui::Panel, px(1));
    _round.wire(panel, 18, edge, 2, px(1));
}

// Rounded button; primary = gold. Grows a little under the cursor.
void GameCanvas::button(const gui::Rect& b, int id, const td::String& txt, bool primary, double size)
{
    const double h = hot(b, id), g = px(2.5) * h;
    const gui::Rect r(b.left - g, b.top - g * 0.6, b.right + g, b.bottom + g * 0.6);
    const double rad = std::min(12.0, (b.bottom - b.top) / px(1) * 0.28);
    if (primary) ui::Round::shadow(r, 5 + 5 * h, px(1));
    _round.fill(r, rad, primary ? (h > 0.5 ? ui::AccentHot : ui::Accent) : (h > 0.5 ? ui::FieldHot : ui::Field), px(1));
    if (!primary && h > 0.02)       // gold mark slides in from the left
        _round.fill(gui::Rect(r.left + px(8), (r.top + r.bottom) / 2 - h * (r.bottom - r.top) * 0.25, r.left + px(12), (r.top + r.bottom) / 2 + h * (r.bottom - r.top) * 0.25), 2, ui::AccentHot, px(1));
    if (txt.length() > 0) textPx(txt, r, size, true, primary ? td::ColorID::Black : ui::Text, td::TextAlignment::Center);
    _buttons.push_back({b, id});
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
    gui::Rect vis;
    visibleRect(vis);
    const double t = now() - _menuT0;
    const double K = std::clamp(vis.height() / px(1) / 680.0, 0.62, 1.1);       // fits small windows too
    auto mp = [&](double v) { return px(v * K); };
    // the game behind the menu: darker, and darkest at the edges
    gui::Shape::drawRect(vis, 0.5f, td::ColorID::Black);
    for (int i = 0; i < 10; ++i)
    {
        const double d = mp(22);
        const float a = 0.05f * (10 - i);
        gui::Shape::drawRect(gui::Rect(vis.left + i * d, vis.top, vis.left + (i + 1) * d, vis.bottom), a, td::ColorID::Black);
        gui::Shape::drawRect(gui::Rect(vis.right - (i + 1) * d, vis.top, vis.right - i * d, vis.bottom), a, td::ColorID::Black);
    }

    const double in = 1 - std::pow(1 - std::clamp(t / 0.6, 0.0, 1.0), 3);       // everything slides into place
    const double cx = (vis.left + vis.right) / 2, W = mp(460), LW = mp(560), LH = LW * 214 / 1480;
    const double panelH = mp(404), total = LH + mp(54) + panelH;
    double y = (vis.top + vis.bottom) / 2 - total / 2 - mp(10);

    // word mark
    const double ly = y - (1 - in) * mp(60);
    ui::Round::shadow(gui::Rect(cx - LW / 2 + mp(10), ly + mp(8), cx + LW / 2 - mp(10), ly + LH - mp(8)), 26 * K, px(1));
    _logo.draw(gui::Rect(cx - LW / 2, ly, cx + LW / 2, ly + LH));
    y += LH + mp(12);
    const double sw0 = textW(tr("menuStats"), 13 * K, true) / 2 + mp(18);
    _round.fill(gui::Rect(cx - sw0, y - mp(2), cx + sw0, y + mp(24)), 13 * K, ui::Panel, px(1));
    textPx(tr("menuStats"), gui::Rect(cx - sw0, y - mp(2), cx + sw0, y + mp(24)), 13 * K, true, ui::Text, td::TextAlignment::Center);
    y += mp(42) + (1 - in) * mp(50);

    const gui::Rect panel(cx - W / 2, y, cx + W / 2, y + panelH);
    ui::Round::shadow(panel, 20, px(1));
    _round.fill(panel, 18, ui::Panel, px(1));
    _round.wire(panel, 18, ui::FieldHot, 1.5, px(1));
    const double L = panel.left + mp(28), R = panel.right - mp(28), bw = R - L;
    y = panel.top + mp(20);

    // player name
    textPx(tr("yourName"), gui::Rect(L, y, R, y + mp(18)), 12 * K, true, ui::Muted);
    y += mp(22);
    const gui::Rect input(L, y, R, y + mp(46));
    _round.fill(input, 10, ui::Field, px(1));
    _round.wire(input, 10, _nameFocus ? ui::AccentHot : ui::FieldHot, _nameFocus ? 2 : 1, px(1));
    _buttons.push_back({input, BtnNameBox});
    const gui::Rect inner(input.left + mp(16), input.top, input.right - mp(12), input.bottom);
    if (_playerName.empty())
        textPx(_nameFocus ? tr("namePlaceholder") : tr("nameClick"), gui::Rect(inner.left + mp(6), inner.top, inner.right, inner.bottom), 17 * K, false, ui::Muted);
    else
        textPx(td::String(_playerName.c_str()), inner, 21 * K, true, ui::Text);
    // blinking caret after the text (solid for 0.6 s after each key)
    if (_nameFocus && (now() - _caretT0 < 0.6 || std::fmod(now() - _caretT0, 1.0) < 0.55))
    {
        const double tw = _playerName.empty() ? 0 : textW(td::String(_playerName.c_str()), 21 * K, true);
        const double xc = std::min(inner.left + tw + mp(2), inner.right - mp(2));
        gui::Shape::drawRect(gui::Rect(xc, input.top + mp(11), xc + mp(2.5), input.bottom - mp(11)), ui::AccentHot);
    }
    y += mp(62);

    // difficulty: one switch with three parts, the marker slides to the chosen one
    textPx(tr("difficulty"), gui::Rect(L, y, R, y + mp(18)), 12 * K, true, ui::Muted);
    y += mp(22);
    {
        const td::ColorID accent[3] = {td::ColorID::DarkSeaGreen, ui::Accent, td::ColorID::IndianRed};
        const char* keys[3] = {"diffEasy", "diffNormal", "diffHard"};
        const char* info[3] = {"diffEasyD", "diffNormalD", "diffHardD"};
        const double dw = bw / 3, h = mp(42);
        _round.fill(gui::Rect(L, y, R, y + h), 10, ui::Field, px(1));
        _diffPos += ((int)_difficulty - _diffPos) * 0.2;
        _round.fill(gui::Rect(L + _diffPos * dw + mp(3), y + mp(3), L + (_diffPos + 1) * dw - mp(3), y + h - mp(3)), 8, accent[(int)_difficulty], px(1));
        for (int i = 0; i < 3; ++i)
        {
            const gui::Rect b(L + i * dw, y, L + (i + 1) * dw, y + h);
            const bool sel = (int)_difficulty == i;
            textPx(tr(keys[i]), b, 16 * K, true, sel ? td::ColorID::Black : hovered(b) ? ui::AccentHot : ui::Text, td::TextAlignment::Center);
            _buttons.push_back({b, BtnDiffEasy + i});
        }
        y += h + mp(5);
        textPx(tr(info[(int)_difficulty]), gui::Rect(L, y, R, y + mp(18)), 12 * K, false, ui::Muted, td::TextAlignment::Center);
    }
    y += mp(30);

    // play: gold, crossed swords, a light runs over it every few seconds
    {
        const gui::Rect b(L, y, R, y + mp(62));
        button(b, BtnNew, td::String(), true, 0);
        const double ph = std::fmod(t, 3.2) / 0.7;
        if (ph < 1)
        {
            const double x0 = b.left + mp(14), x1 = b.right - mp(14), x = x0 + ph * (x1 - x0);
            for (int i = -3; i <= 3; ++i)
            {
                const double a = std::max(x0, x + i * mp(7)), e = std::min(x1, x + (i + 1) * mp(7));
                if (e > a) gui::Shape::drawRect(gui::Rect(a, b.top + px(1), e, b.bottom - px(1)), 0.11f * (4 - std::abs(i)), td::ColorID::White);
            }
        }
        const double tw = textW(tr("newGame"), 25 * K, true), ic = mp(17), x = cx - (tw + mp(48)) / 2, cyb = (b.top + b.bottom) / 2;
        _swordR.drawFillAtPointWithScale(td::ColorID::Black, gui::Point(x + ic, cyb), ic);
        _swordL.drawFillAtPointWithScale(td::ColorID::Black, gui::Point(x + ic, cyb), ic);
        textPx(tr("newGame"), gui::Rect(x + mp(48), b.top, b.right, b.bottom), 25 * K, true, td::ColorID::Black);
    }
    y += mp(76);

    // three small buttons with icons
    struct B { int id; const char* key; };
    const B bs[3] = {{BtnHowTo, "howToPlay"}, {BtnBoard, "boardShort"}, {BtnExit, "exit"}};
    const double gap = mp(10), sw = (bw - 2 * gap) / 3;
    for (int i = 0; i < 3; ++i)
    {
        const gui::Rect b(L + i * (sw + gap), y, L + i * (sw + gap) + sw, y + mp(62));
        const double h = hot(b, bs[i].id);
        _round.fill(b, 10, h > 0.5 ? ui::FieldHot : ui::Field, px(1));
        if (h > 0.02) _round.wire(b, 10, ui::Accent, 1.5 * h, px(1));
        const gui::Point c((b.left + b.right) / 2, b.top + mp(22) - h * mp(2));
        const td::ColorID ink = h > 0.5 ? ui::AccentHot : ui::Text;
        if (i == 0) textPx("?", gui::Rect(c.x - mp(20), c.y - mp(14), c.x + mp(20), c.y + mp(14)), 23 * K, true, ink, td::TextAlignment::Center);
        else if (i == 1)            // podium
        {
            const double hs[3] = {9, 16, 6};
            for (int k = 0; k < 3; ++k)
                gui::Shape::drawRect(gui::Rect(c.x + mp(-13 + 9 * k), c.y + mp(8 - hs[k]), c.x + mp(-5 + 9 * k), c.y + mp(8)), ink);
        }
        else icons::drawCross(c, mp(7), ink, (float)mp(3));
        textPx(tr(bs[i].key), gui::Rect(b.left, b.bottom - mp(24), b.right, b.bottom - mp(6)), 12.5 * K, true, ink, td::TextAlignment::Center);
        _buttons.push_back({b, bs[i].id});
    }
    y += mp(74);
    // language (each one written in itself); choosing the other one restarts the game
    {
        const bool en = std::string(getTranslationLang().getExtension().c_str()) == "EN";
        const double h = mp(32), w = bw / 2;
        _round.fill(gui::Rect(L, y, R, y + h), 9, ui::Field, px(1));
        _round.fill(gui::Rect(L + en * w + mp(3), y + mp(3), L + (en + 1) * w - mp(3), y + h - mp(3)), 7, ui::Text, px(1));
        const char* names[2] = {"Bosanski", "English"};
        for (int i = 0; i < 2; ++i)
        {
            const gui::Rect b(L + i * w, y, L + (i + 1) * w, y + h);
            textPx(names[i], b, 13 * K, true, (i == 1) == en ? td::ColorID::Black : hovered(b) ? ui::AccentHot : ui::Text, td::TextAlignment::Center);
            _buttons.push_back({b, i == 0 ? BtnLangBA : BtnLangEN});
        }
    }
    textPx(tr("menuFooter"), gui::Rect(vis.left, vis.bottom - mp(28), vis.right, vis.bottom - mp(8)), 11 * K, false, ui::Muted, td::TextAlignment::Center);
}

// "How to play": the whole manual in two columns
void GameCanvas::drawManual()
{
    gui::Rect vis;
    visibleRect(vis);
    _buttons.clear();
    const double cx = (vis.left + vis.right) / 2;
    const double W = std::min(px(1040), vis.width() - px(30)), H = std::min(px(680), vis.height() - px(30));
    const double top = vis.top + std::max(px(15), (vis.height() - H) / 2);
    gui::Rect panel(cx - W / 2, top, cx + W / 2, top + H);
    dialog(panel, ui::FieldHot);
    textPx(tr("howToPlay"), gui::Rect(panel.left, panel.top + px(12), panel.right, panel.top + px(56)), 28, true, ui::AccentHot, td::TextAlignment::Center);

    const int N = 8;
    const double colW = (W - px(60)) / 2, top2 = panel.top + px(70), rowH = (H - px(150)) / 4;
    for (int i = 0; i < N; ++i)
    {
        double x = panel.left + px(20) + (i % 2) * (colW + px(20)), y = top2 + (i / 2) * rowH;
        td::String id;
        id.format("man%dT", i + 1);
        _round.fill(gui::Rect(x, y, x + colW, y + rowH - px(8)), 10, ui::Field, px(1));
        x += px(14);
        y += px(7);
        textPx(tr(id.c_str()), gui::Rect(x, y, x + colW - px(20), y + px(22)), 16, true, ui::AccentHot);
        id.format("man%dB", i + 1);
        // body: one drawn line per '|'
        std::string body = tr(id.c_str()).c_str();
        double ly = y + px(24);
        size_t pos = 0;
        while (pos <= body.size())
        {
            size_t nl = body.find('|', pos);
            std::string line = body.substr(pos, nl == std::string::npos ? std::string::npos : nl - pos);
            textPx(td::String(line.c_str()), gui::Rect(x, ly, x + colW - px(20), ly + px(18)), 12.5, false, ui::Text);
            ly += px(18);
            if (nl == std::string::npos) break;
            pos = nl + 1;
        }
    }
    gui::Rect b(cx - px(150), panel.bottom - px(64), cx + px(150), panel.bottom - px(16));
    button(b, BtnCloseManual, tr("close"), true, 20);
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
    double attacksTop = vis.bottom - px(12);
    if (!mine.empty() || !incoming.empty())
    {
        const double W = px(270), rowH = px(23);
        int rows = (int)mine.size() + (int)incoming.size();
        double H = px(26) + rows * rowH + px(6);
        gui::Rect panel(vis.left + px(12), vis.bottom - px(12) - H, vis.left + px(12) + W, vis.bottom - px(12));
        panelPx(panel);
        attacksTop = panel.top - px(8);
        textPx(tr("myAttacks"), gui::Rect(panel.left + px(17), panel.top + px(5), panel.right, panel.top + px(23)), 11, true, ui::Text);
        double y = panel.top + px(26);
        for (const Attack* a : mine)
        {
            gui::Rect row(panel.left + px(8), y, panel.right - px(8), y + rowH - px(3));
            _round.fill(row, 5, ui::Field, px(1));
            _round.fill(gui::Rect(row.left + px(5), row.top + px(5), row.left + px(9), row.bottom - px(5)), 2, a->target < 0 ? pal::Neutral : pal::fill(a->target), px(1));
            // thin line: how much of the sent army is still alive
            gui::Shape::drawRect(gui::Rect(row.left + px(14), row.bottom - px(2.5), row.left + px(14) + std::clamp(a->troops / std::max(1.0, a->committed), 0.0, 1.0) * (row.width() - px(46)), row.bottom - px(1)), ui::Accent);
            td::String who = a->target < 0 ? tr("expansion") : displayName(a->target);
            s.format(a->delayTicks > 0 ? tr("attackRowMarch").c_str() : tr("attackRow").c_str(), who.c_str(), compact(a->troops).c_str(), a->tilesTaken);
            textPx(s, gui::Rect(row.left + px(14), row.top, row.right - px(28), row.bottom - px(1)), 11, true, ui::Text);
            gui::Rect x(row.right - px(22), row.top + px(2), row.right - px(2), row.bottom - px(2));
            bool hv = hovered(x);
            _round.fill(x, 5, hv ? td::ColorID::Red : ui::Danger, px(1));
            icons::drawCross(gui::Point((x.left + x.right) / 2, (x.top + x.bottom) / 2), px(3.5), td::ColorID::White, (float)px(1.6));
            _buttons.push_back({x, BtnCancelAttack + a->id});
            y += rowH;
        }
        for (const Attack* a : incoming)
        {
            gui::Rect row(panel.left + px(8), y, panel.right - px(8), y + rowH - px(3));
            _round.fill(row, 5, td::ColorID::Maroon, px(1));
            s.format(tr("incomingRow").c_str(), displayName(a->attacker).c_str(), compact(a->troops).c_str(), a->tilesTaken);
            textPx(s, gui::Rect(row.left + px(10), row.top, row.right - px(6), row.bottom), 11, true, td::ColorID::White);
            y += rowH;
        }
    }
    drawDiplomacy(attacksTop);

    // ---- top centre: time, speed and the way to victory
    if (_screen == Screen::Playing && !_game->awaitingSpawn())
    {
        const double cx = (vis.left + vis.right) / 2, W = px(330), share = _game->landShare(me);
        const gui::Rect pill(cx - W / 2, vis.top + px(12), cx + W / 2, vis.top + px(46));
        ui::Round::shadow(pill, 6, px(1));
        _round.fill(pill, 17, ui::Panel, px(1));
        _round.wire(pill, 17, ui::FieldHot, 1, px(1));
        _overlayRects.push_back(pill);
        const long secs = _game->tickCount() * cfg::TICK_MS / 1000;
        s.format("%ld:%02ld", secs / 60, secs % 60);
        textPx(s, gui::Rect(pill.left + px(16), pill.top, pill.left + px(66), pill.bottom), 15, true, ui::Text);
        s.format("x%d", _speed);
        const gui::Rect sp(pill.left + px(66), pill.top + px(8), pill.left + px(94), pill.bottom - px(8));
        _round.fill(sp, 6, _speed > 1 ? ui::Accent : ui::Field, px(1));
        textPx(s, sp, 11, true, _speed > 1 ? td::ColorID::Black : ui::Text, td::TextAlignment::Center);
        const gui::Rect bar(pill.left + px(106), pill.top + px(12), pill.right - px(100), pill.bottom - px(12));
        _round.fill(bar, 5, ui::Field, px(1));
        const double f = std::clamp(share / cfg::WIN_LAND_SHARE, 0.0, 1.0);
        _round.fill(gui::Rect(bar.left, bar.top, bar.left + std::max(px(10), f * bar.width()), bar.bottom), 5, ui::AccentHot, px(1));
        s.format(tr("goalPill").c_str(), 100 * share, (int)std::lround(100 * cfg::WIN_LAND_SHARE));
        textPx(s, gui::Rect(bar.right + px(8), pill.top, pill.right - px(10), pill.bottom), 12, true, ui::Text, td::TextAlignment::Right);
    }

    // ---- leaderboard: top left (5 largest nations + me)
    std::vector<const Nation*> order;
    int tribesAlive = 0, alive = 0;
    for (const Nation& n : _game->nations())
    {
        if (n.isTribe) { tribesAlive += n.alive; continue; }
        alive += n.alive;
        if (n.alive) order.push_back(&n);
    }
    std::sort(order.begin(), order.end(), [](const Nation* a, const Nation* b) { return a->tiles > b->tiles || (a->tiles == b->tiles && a->id < b->id); });
    const double LW = px(200), lineH = px(16);
    int shown = 0;
    bool meShown = false;
    for (size_t k = 0; k < order.size() && k < 5; ++k) { ++shown; meShown = meShown || order[k]->id == me; }
    int lines = shown + (meShown || !_game->nation(me).alive ? 0 : 1);
    gui::Rect lb(vis.left + px(12), vis.top + px(12), vis.left + px(12) + LW, vis.top + px(12) + px(32) + lines * lineH);
    panelPx(lb);
    s.format(tr("leaderTitle").c_str(), alive, _game->numNations(), tribesAlive);
    textPx(s, gui::Rect(lb.left + px(17), lb.top + px(6), lb.right - px(6), lb.top + px(22)), 10, true, ui::Text);
    double y = lb.top + px(26);
    auto row = [&](const Nation& n, int rank)
    {
        // bar behind the name: land compared with the largest nation
        const double part = order.empty() ? 0 : double(n.tiles) / std::max(1, order[0]->tiles);
        _round.fill(gui::Rect(lb.left + px(7), y + px(1), lb.left + px(7) + std::max(px(14), part * (LW - px(14))), y + lineH - px(1)), 4, n.id == me ? ui::FieldHot : ui::Field, px(1));
        _badge.drawFillAtPointWithScale(pal::fill(n.id), gui::Point(lb.left + px(15), y + lineH / 2), px(4.5));
        s.format("%d. %s", rank, displayName(n.id).c_str());
        td::ColorID c = n.id == me ? ui::AccentHot : ui::Text;
        textPx(s, gui::Rect(lb.left + px(25), y, lb.right - px(54), y + lineH), 10, n.id == me, c);
        s.format("%.1f%%", 100 * _game->landShare(n.id));
        textPx(s, gui::Rect(lb.right - px(54), y, lb.right - px(10), y + lineH), 10, true, c, td::TextAlignment::Right);
        y += lineH;
    };
    for (size_t k = 0; k < order.size() && k < 5; ++k) row(*order[k], (int)k + 1);
    if (!meShown && _game->nation(me).alive)
        for (size_t k = 5; k < order.size(); ++k)
            if (order[k]->id == me) row(*order[k], (int)k + 1);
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

void GameCanvas::drawEscMenu()
{
    gui::Rect vis;
    visibleRect(vis);
    _buttons.clear();               // the HUD behind the menu is not clickable
    const double cx = (vis.left + vis.right) / 2, cy = (vis.top + vis.bottom) / 2;
    const gui::Rect panel(cx - px(185), cy - px(127), cx + px(185), cy + px(127));
    dialog(panel, ui::FieldHot);
    _logo.draw(gui::Rect(cx - px(100), panel.top + px(22), cx + px(100), panel.top + px(51)));
    textPx(tr("paused"), gui::Rect(panel.left, panel.top + px(58), panel.right, panel.top + px(96)), 26, true, ui::AccentHot, td::TextAlignment::Center);
    button(gui::Rect(cx - px(150), panel.top + px(108), cx + px(150), panel.top + px(164)), BtnResume, tr("resume"), true, 21);
    button(gui::Rect(cx - px(150), panel.top + px(180), cx + px(150), panel.top + px(230)), BtnBackToMenu, tr("backToMenu"), false, 18);
}

// ------------------------------------------------------------------ round menu of a nation (right click)

void GameCanvas::openRing(int nation, const gui::Point& mapPt)
{
    _ringNation = nation;
    _ringPt = mapPt;
    _ringInfo = false;
    _ringT0 = now();
}

gui::Point GameCanvas::ringCenter() const
{
    gui::Rect vis;
    visibleRect(vis);
    const gui::Point o = mapOffset();
    const double m = px(RING_R + 10), top = px(RING_R + 40);     // the name stands above the menu
    auto keep = [](double v, double lo, double hi) { return hi < lo ? (lo + hi) / 2 : std::clamp(v, lo, hi); };
    return gui::Point(keep(_ringPt.x + o.x, vis.left + m, vis.right - m), keep(_ringPt.y + o.y, vis.top + top, vis.bottom - m));
}

int GameCanvas::ringHit(const gui::Point& p) const
{
    if (_ringNation < 0) return RingNone;
    const gui::Point c = ringCenter();
    const double dx = p.x - c.x, dy = p.y - c.y, d = std::sqrt(dx * dx + dy * dy) / px(RING_R);
    if (d > 1.0) return RingNone;
    if (d < RING_IN) return RingClose;
    if (std::abs(dy) >= std::abs(dx)) return dy < 0 ? RingInfo : RingLetter;
    return dx > 0 ? RingAttackR : RingAttackL;
}

void GameCanvas::ringAction(int part)
{
    const int me = _game->humanId(), n = _ringNation;
    if (part == RingClose) { closeRing(); return; }
    if (part == RingInfo) { _ringInfo = !_ringInfo; return; }
    if (n == me) return;                            // own nation: only info
    if (part == RingLetter)
    {
        if (_game->nation(n).isTribe) { if (onMessage) onMessage(tr("msgTribeLetter")); return; }
        if (_game->allied(me, n)) _game->breakAlliance(me, n);
        else if (_game->offerAlliance(me, n) == Game::OfferResult::TooSoon && onMessage) onMessage(tr("msgAskLater"));
        processEffects();
        closeRing();
        return;
    }
    // sword: the clicked tile, or the nearest tile the nation still has
    const Map& m = _game->map();
    const double x = _ringPt.x / TILE_PX, y = _ringPt.y / TILE_PX;
    int best = -1;
    double bestD = 1e18;
    for (int i = 0; i < m.size(); ++i)
    {
        if (m.owner(i) != n) continue;
        const double dx = m.xOf(i) + 0.5 - x, dy = m.yOf(i) + 0.5 - y, d = dx * dx + dy * dy;
        if (d < bestD) { bestD = d; best = i; }
    }
    attackTile(best);
    closeRing();
}

void GameCanvas::drawRing()
{
    if (_ringNation < 0) return;
    const Nation& n = _game->nation(_ringNation);
    if (!n.alive) { closeRing(); return; }
    const int me = _game->humanId();
    const bool own = n.id == me, allied = !own && _game->allied(me, n.id);
    const double in = std::min(1.0, (now() - _ringT0) / 0.12), R = px(RING_R) * (0.6 + 0.4 * in);      // pops open
    const gui::Point c = ringCenter();
    const int hit = ringHit(_hoverPt);

    _badge.drawFillAtPointWithScale(ui::Panel, c, R * 1.05);
    const bool active[4] = {true, !own && !allied, !own && !n.isTribe, !own && !allied};
    const td::ColorID hot[4] = {td::ColorID::LightSkyBlue, td::ColorID::LightCoral, allied ? td::ColorID::LightCoral : td::ColorID::LightGreen, td::ColorID::LightCoral};
    for (int i = 0; i < 4; ++i)
        _wedge[i].drawFillAtPointWithScale(!active[i] ? td::ColorID::DarkGray : hit == i || (i == RingInfo && _ringInfo) ? hot[i] : td::ColorID::WhiteSmoke, c, R);
    const double d = R * 0.68, ic = R * 0.17;
    auto ink = [&](int i) { return active[i] ? td::ColorID::DarkSlateGray : td::ColorID::Gray; };
    // info: circle with an i
    const gui::Point pi(c.x, c.y - d);
    _badge.drawWireAtPointWithScale(ink(0), pi, ic);
    gui::Shape::drawRect(gui::Rect(pi.x - ic * 0.12, pi.y - ic * 0.15, pi.x + ic * 0.12, pi.y + ic * 0.6), ink(0));
    gui::Shape::drawRect(gui::Rect(pi.x - ic * 0.13, pi.y - ic * 0.58, pi.x + ic * 0.13, pi.y - ic * 0.32), ink(0));
    _swordR.drawFillAtPointWithScale(ink(1), gui::Point(c.x + d, c.y), R * 0.2);
    _swordL.drawFillAtPointWithScale(ink(3), gui::Point(c.x - d, c.y), R * 0.2);
    const gui::Point pl(c.x, c.y + d);
    icons::drawLetter(pl, R * 0.18, td::ColorID::White, ink(2), (float)px(1.6));
    if (allied) icons::drawCross(pl, R * 0.15, td::ColorID::Red, (float)px(2.5));      // breaks the alliance
    // close
    _badge.drawFillAtPointWithScale(hit == RingClose ? td::ColorID::White : td::ColorID::Silver, c, R * 0.29);
    icons::drawCross(c, R * 0.09, td::ColorID::DimGray, (float)px(1.8));

    // name, and what the slice under the cursor does
    td::String s;
    if (hit == RingInfo) s = tr("ringInfo");
    else if ((hit == RingAttackL || hit == RingAttackR) && active[1]) s.format(tr("ringAttack").c_str(), (int)std::lround(_attackShare * 100));
    else if (hit == RingLetter && active[2]) s = allied ? tr("ringBreak") : tr("ringAlly");
    else s = displayName(n.id);
    const gui::Rect cap(c.x - px(85), c.y - px(RING_R + 32), c.x + px(85), c.y - px(RING_R + 10));
    _round.fill(cap, 11, ui::Panel, px(1));
    textPx(s, cap, 12, true, allied ? td::ColorID::LightGreen : td::ColorID::White, td::TextAlignment::Center);

    if (!_ringInfo) return;
    // info card beside the menu
    gui::Rect vis;
    visibleRect(vis);
    struct Row { td::String name, value; };
    std::vector<Row> rows = {{tr("infoTroops"), compact(n.troops)}, {tr("infoCap"), compact(_game->troopCap(n.id))}};
    td::String v;
    v.format("%d", n.cities);
    rows.push_back({tr("infoCities"), v});
    v.format("%d", n.factories);
    rows.push_back({tr("infoFactories"), v});
    const double W = px(190), rowH = px(20), H = px(34) + rows.size() * rowH + px(6);
    // menu in the right half of the window: card on its left side, otherwise on its right side
    double left = c.x > (vis.left + vis.right) / 2 ? c.x - px(RING_R + 12) - W : c.x + px(RING_R + 12);
    left = std::clamp(left, vis.left + px(6), std::max(vis.left + px(6), vis.right - W - px(6)));
    const double top = std::clamp(c.y - H / 2, vis.top + px(6), std::max(vis.top + px(6), vis.bottom - H - px(6)));
    const gui::Rect card(left, top, left + W, top + H);
    ui::Round::shadow(card, 6, px(1));
    _round.fill(card, 10, ui::Panel, px(1));
    _round.wire(card, 10, pal::fill(n.id), 1.5, px(1));
    textPx(displayName(n.id), gui::Rect(card.left + px(10), card.top + px(7), card.right - px(10), card.top + px(29)), 14, true, td::ColorID::Gold);
    double y = card.top + px(32);
    for (const Row& w : rows)
    {
        textPx(w.name, gui::Rect(card.left + px(10), y, card.right - px(60), y + rowH), 12, false, td::ColorID::Silver);
        textPx(w.value, gui::Rect(card.right - px(80), y, card.right - px(10), y + rowH), 12, true, td::ColorID::White, td::TextAlignment::Right);
        y += rowH;
    }
}

// ------------------------------------------------------------------ letters and alliances (bottom left, above the attacks)

void GameCanvas::addDipMsg(const char* trId, int nation, td::ColorID c)
{
    td::String s;
    s.format(tr(trId).c_str(), displayName(nation).c_str());
    _dipMsgs.push_back({s, c, now()});
    if (_dipMsgs.size() > 4) _dipMsgs.erase(_dipMsgs.begin());
}

void GameCanvas::drawDiplomacy(double bottom)
{
    const int me = _game->humanId();
    const double perSec = 1000.0 / cfg::TICK_MS;
    const double t = now();
    _dipMsgs.erase(std::remove_if(_dipMsgs.begin(), _dipMsgs.end(), [t](const DipMsg& m) { return t - m.t0 > 5.0; }), _dipMsgs.end());
    std::vector<Game::Offer> in, out;
    for (const Game::Offer& o : _game->offers())
        if (o.to == me) in.push_back(o);
        else if (o.from == me) out.push_back(o);
    std::vector<Game::Alliance> al;
    for (const Game::Alliance& a : _game->alliances())
        if (a.a == me || a.b == me) al.push_back(a);
    if (in.empty() && out.empty() && al.empty() && _dipMsgs.empty()) return;

    gui::Rect vis;
    visibleRect(vis);
    const double W = px(270), inH = px(32), rowH = px(21);
    const double H = px(26) + in.size() * inH + (out.size() + al.size() + _dipMsgs.size()) * rowH + px(5);
    const gui::Rect panel(vis.left + px(12), bottom - H, vis.left + px(12) + W, bottom);
    panelPx(panel, in.empty() ? td::ColorID::SeaGreen : td::ColorID::LimeGreen);
    textPx(tr("dipTitle"), gui::Rect(panel.left + px(17), panel.top + px(5), panel.right, panel.top + px(23)), 11, true, td::ColorID::LightGreen);
    double y = panel.top + px(26);
    td::String s;
    for (const Game::Offer& o : in)         // a letter for me: accept or refuse
    {
        const gui::Rect row(panel.left + px(8), y, panel.right - px(8), y + inH - px(3));
        _round.fill(row, 6, ui::Field, px(1));
        _round.fill(gui::Rect(row.left + px(4), row.top + px(5), row.left + px(8), row.bottom - px(6)), 2, pal::fill(o.from), px(1));
        const double cy = (row.top + row.bottom) / 2;
        icons::drawLetter(gui::Point(row.left + px(21), cy), px(9), td::ColorID::White, td::ColorID::DarkSlateGray, (float)px(1.2));
        s.format(tr("dipAsks").c_str(), displayName(o.from).c_str());
        textPx(s, gui::Rect(row.left + px(37), row.top, row.right - px(62), row.bottom), 11, true, td::ColorID::White);
        // time left for the answer
        const double f = std::clamp(double(o.expires - _game->tickCount()) / cfg::OFFER_TICKS, 0.0, 1.0);
        gui::Shape::drawRect(gui::Rect(row.left + px(6), row.bottom - px(2), row.left + px(6) + f * (row.width() - px(12)), row.bottom - px(0.5)), td::ColorID::LimeGreen);
        const gui::Rect yes(row.right - px(56), row.top + px(3), row.right - px(31), row.bottom - px(4));
        const gui::Rect no(row.right - px(27), row.top + px(3), row.right - px(2), row.bottom - px(4));
        _round.fill(yes, 5, hovered(yes) ? td::ColorID::LimeGreen : td::ColorID::SeaGreen, px(1));
        _round.fill(no, 5, hovered(no) ? td::ColorID::Red : ui::Danger, px(1));
        icons::drawCheck(gui::Point((yes.left + yes.right) / 2, (yes.top + yes.bottom) / 2), px(6), td::ColorID::White, (float)px(2));
        icons::drawCross(gui::Point((no.left + no.right) / 2, (no.top + no.bottom) / 2), px(5), td::ColorID::White, (float)px(2));
        _buttons.push_back({yes, BtnAcceptOffer + o.from});
        _buttons.push_back({no, BtnRefuseOffer + o.from});
        y += inH;
    }
    auto line = [&](const td::String& txt, td::ColorID c)
    {
        textPx(txt, gui::Rect(panel.left + px(14), y, panel.right - px(10), y + rowH), 11, true, c);
        y += rowH;
    };
    for (const Game::Offer& o : out) { s.format(tr("dipWaiting").c_str(), displayName(o.to).c_str()); line(s, td::ColorID::Silver); }
    for (const Game::Alliance& a : al)
    {
        const int sec = (int)std::ceil(std::max(0L, a.until - _game->tickCount()) / perSec);
        s.format(tr("dipAlly").c_str(), displayName(a.a == me ? a.b : a.a).c_str(), sec / 60, sec % 60);
        line(s, td::ColorID::White);
    }
    for (const DipMsg& m : _dipMsgs) line(m.text, m.color);
}

void GameCanvas::drawOverOverlay()
{
    gui::Rect vis;
    visibleRect(vis);
    const bool won = _game->playerWon();
    const double cx = (vis.left + vis.right) / 2, cy = (vis.top + vis.bottom) / 2;
    const gui::Rect panel(cx - px(270), cy - px(165), cx + px(270), cy + px(165));
    _buttons.clear();
    dialog(panel, won ? ui::AccentHot : ui::Danger);
    const gui::Point e(cx, panel.top + px(4));          // emblem on the top edge
    _badge.drawFillAndWireAtPointWithScale(ui::Panel, won ? ui::AccentHot : ui::Danger, e, px(34));
    _swordR.drawFillAtPointWithScale(won ? ui::AccentHot : ui::Text, e, px(19));
    _swordL.drawFillAtPointWithScale(won ? ui::AccentHot : ui::Text, e, px(19));
    textPx(won ? tr("youWon") : tr("youLost"), gui::Rect(panel.left, panel.top + px(44), panel.right, panel.top + px(104)), 44, true,
           won ? ui::AccentHot : td::ColorID::IndianRed, td::TextAlignment::Center);
    const int me = _game->humanId(), w = _game->winner();
    const long secs = _game->tickCount() * cfg::TICK_MS / 1000;
    td::String v[3];
    v[0].format("%ld:%02ld", secs / 60, secs % 60);
    v[1].format("%.1f%%", 100.0 * _game->landShare(me));
    if (w >= 0) v[2] = displayName(w); else v[2] = "-";
    const td::String names[3] = {tr("gameTime"), tr("colLand"), tr("winner")};
    const double gap = px(10), tw = (px(540) - px(48) - 2 * gap) / 3;
    for (int i = 0; i < 3; ++i)
    {
        const double x = panel.left + px(24) + i * (tw + gap), y = panel.top + px(120);
        _round.fill(gui::Rect(x, y, x + tw, y + px(76)), 10, ui::Field, px(1));
        textPx(names[i], gui::Rect(x + px(6), y + px(8), x + tw - px(6), y + px(26)), 12, true, ui::Muted, td::TextAlignment::Center);
        textPx(v[i], gui::Rect(x + px(6), y + px(28), x + tw - px(6), y + px(66)), i == 2 ? 18 : 25, true, ui::Text, td::TextAlignment::Center);
    }
    td::String s;
    s.format("%s: %u", tr("seed").c_str(), _game->seed());
    textPx(s, gui::Rect(panel.left, panel.top + px(202), panel.right, panel.top + px(222)), 12, false, ui::Muted, td::TextAlignment::Center);
    button(gui::Rect(cx - px(160), panel.bottom - px(84), cx + px(160), panel.bottom - px(28)), BtnBackToMenu, tr("backToMenu"), true, 20);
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
    if (_ringNation >= 0 && _screen == Screen::Playing && !_escMenu)    // the round menu is on top of everything
    {
        const int part = ringHit(p);
        if (part == RingNone) closeRing();      // a click beside it only closes it
        else ringAction(part);
        reDraw();
        return;
    }
    for (auto& [r, id] : _buttons)
        if (p.x >= r.left && p.x <= r.right && p.y >= r.top && p.y <= r.bottom)
        {
            if (id == BtnBackToMenu) showMenu();
            else if (id == BtnResume) setEscMenu(false);
            else if (id >= BtnDiffEasy && id <= BtnDiffHard)
            {
                _difficulty = (cfg::Difficulty)(id - BtnDiffEasy);
                if (onDifficulty) onDifficulty((int)_difficulty);
                reDraw();
            }
            else if (id == BtnNameBox) { _nameFocus = true; _caretT0 = now(); reDraw(); }
            else if (id == BtnLangBA || id == BtnLangEN) { if (onLanguage) onLanguage(id == BtnLangBA ? "BA" : "EN"); }
            else if (id == BtnHowTo) showManual();
            else if (id == BtnCloseManual)
            {
                _screen = _beforeManual;
                _paused = _pausedBeforeManual;
                reDraw();
            }
            else if (id >= BtnCancelAttack) cancelAttack(id - BtnCancelAttack);
            else if (id >= BtnRefuseOffer) { _game->answerOffer(id - BtnRefuseOffer, _game->humanId(), false); reDraw(); }
            else if (id >= BtnAcceptOffer) { _game->answerOffer(id - BtnAcceptOffer, _game->humanId(), true); processEffects(); reDraw(); }
            else if (onMenuButton) onMenuButton(id);
            return;
        }
    if (_screen == Screen::Menu && _nameFocus) { _nameFocus = false; reDraw(); }
    if (_screen != Screen::Playing || _escMenu) return;     // Esc menu: only its buttons react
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
            zoomToStart();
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
    attackTile(t);
}

void GameCanvas::attackTile(int t)
{
    const Map& m = _game->map();
    int me = _game->humanId();
    if (t < 0 || !m.isLand(t) || m.owner(t) == me) return;
    if (m.owner(t) >= 0 && _game->allied(me, m.owner(t)))
    {
        if (onMessage) onMessage(tr("msgAlly"));
        return;
    }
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

void GameCanvas::onSecondaryButtonPressed(const gui::InputDevice& inputDevice)
{
    // right click cancels shop placement ...
    if (_placing != Building::None)
    {
        _placing = Building::None;
        if (onUpdate) onUpdate();
        reDraw();
        return;
    }
    // ... otherwise it opens the round menu of the nation under the cursor
    if (_screen != Screen::Playing || _escMenu || _game->awaitingSpawn()) return;
    closeRing();
    reDraw();
    const gui::Point p = inputDevice.getModelPoint();
    for (const gui::Rect& r : _overlayRects)
        if (p.x >= r.left && p.x <= r.right && p.y >= r.top && p.y <= r.bottom) return;
    const gui::Point o = mapOffset(), mp(p.x - o.x, p.y - o.y);
    const int t = tileAt(mp);
    if (t >= 0 && _game->map().isLand(t) && _game->map().owner(t) >= 0) openRing(_game->map().owner(t), mp);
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
    if (_ringNation >= 0 && ringHit(_hoverPt) != RingNone) finger = true;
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
    if (_escMenu || (_ringNation >= 0 && _paused)) reDraw();         // button highlight (the game does not redraw while paused)
    if (t != _hoverTile)
    {
        _hoverTile = t;
        if (_screen == Screen::Playing && (_paused || _placing != Building::None || _game->awaitingSpawn())) reDraw();
    }
}

bool GameCanvas::onZoom(const gui::InputDevice& inputDevice)
{
    _userZoomed = true;
    _zoomT0 = 0;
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
    _zoomT0 = 0;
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
    if (_escMenu)       // Esc or Enter: back to the game; other keys do nothing
    {
        if (key.isEnter() || (key.isVirtual() && key.getVirtual() == gui::Key::Virtual::Esc)) setEscMenu(false);
        return true;
    }
    if (key.isVirtual())
    {
        switch (key.getVirtual())
        {
        case gui::Key::Virtual::Esc:
            if (_ringNation >= 0) { closeRing(); reDraw(); }
            else if (_placing != Building::None) { _placing = Building::None; if (onUpdate) onUpdate(); reDraw(); }
            else setEscMenu(true);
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
