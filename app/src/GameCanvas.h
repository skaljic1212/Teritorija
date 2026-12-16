#pragma once
// The map view: draws the game (run-length rows, buildings, labels, AI debug overlay),
// runs the tick loop (gui::Timer on the GUI thread) and turns mouse/keys into Game commands.
// Lives inside a gui::ViewScroller, so scrolling and zoom come from natID and
// InputDevice::getModelPoint() already includes scroll and scale.
#include <gui/Canvas.h>
#include <gui/DrawableString.h>
#include <gui/Key.h>
#include <gui/Shape.h>
#include <gui/Timer.h>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <vector>
#include <gui/Image.h>
#include "Game.h"
#include "Ui.h"

class GameCanvas : public gui::Canvas
{
public:
    enum class Screen { Menu, Playing, Over, Manual };
    enum MenuButton { BtnNone = 0, BtnNew, BtnSeed, BtnControls, BtnBoard, BtnExit, BtnBackToMenu, BtnHowTo, BtnCloseManual, BtnNameBox, BtnDiffEasy, BtnDiffNormal, BtnDiffHard, BtnResume, BtnLangBA, BtnLangEN,
                      BtnAcceptOffer = 300, BtnRefuseOffer = 600,     // + nation id
                      BtnCancelAttack = 1000 };   // BtnCancelAttack + attack id
    static constexpr double TILE_PX = 8.0;      // model units per tile

    // Callbacks to the main window (set by MainWindow)
    std::function<void()> onUpdate;             // after each timer step: HUD, debug panel
    std::function<void(int)> onMenuButton;      // a button of the start screen was clicked
    std::function<void(const char*)> onLanguage;    // "BA" / "EN" chosen on the start screen
    std::function<void(int)> onDifficulty;      // difficulty chosen on the start screen (saved by the window)
    std::function<void()> onGameOver;           // game just ended (leaderboard entry)
    std::function<void(const td::String&)> onMessage;   // short status message

private:
    // style of a tile in the render cache: 0 water, 1 neutral, 2 + 2*owner + (border ? 1 : 0)
    struct Flash { int tile; double t0; bool good; };              // conquered / lost tile blink
    struct Floater { gui::Point p; td::String text; td::ColorID color; double t0; int font; };
public:
private:

    gui::Timer _timer;
    std::unique_ptr<Game> _game;
    Screen _screen = Screen::Menu;
    bool _paused = false;
    bool _escMenu = false;          // Esc in a game: pause menu (resume / main menu)
    int _speed = 1;                 // ticks per timer step: 1, 2, 4
    bool _debug = false;            // F1 overlay
    bool _regions = false;          // F2 region grid + costs
    int _debugBot = 1;              // F3 cycles; bot whose region costs are shown
    double _attackShare = 0.25;
    int _hoverTile = -1;
    Building _placing = Building::None;   // shop: building chosen in the BuildBar, waiting for a tile
    std::vector<std::pair<gui::Rect, int>> _buttons;  // clickable boxes of menu / overlay
    bool _overReported = false;
    bool _userZoomed = false;
    // left-button drag pans the map; a press without movement is a normal click
    bool _pressed = false, _dragging = false;
    gui::Point _pressFrame, _pressOrigin, _pressModel;       // until the user zooms, the map is fitted to the window

    // render cache: one prepared shape (path of many rectangles) per tile style, rebuilt only when
    // the tiles of that style change -> a frame fills ~150 paths instead of ~20 000 rectangles
    static constexpr float FRAME_S = 1.0f / 60.0f;      // timer period; game ticks stay at TICK_MS
    struct StyleShape { gui::Shape shape; bool used = false; gui::Rect box; };
    std::vector<std::unique_ptr<StyleShape>> _shapes;   // index = style + 2
    std::vector<char> _dirty;           // styles whose shape must be rebuilt
    std::vector<int> _tileStyle;
    std::vector<int> _prevOwner;        // owner SHOWN on screen (follows the game within one tick)
    std::vector<int> _reveal;           // tiles conquered in the last tick, shown gradually until the next
    size_t _revealed = 0;
    double _lastStep = 0, _acc = 0, _lastUpdate = 0;    // frame clock, time since the last tick, last HUD update
    std::vector<Flash> _flashes;
    std::vector<Floater> _floaters;     // rising "+300" texts
    std::map<int, int> _goldShown;      // attack id -> gold already shown as floater
    size_t _noticesSeen = 0;
    std::map<int, int> _frontTile;      // attack id -> tile in the middle of its front (troop label)
    static constexpr int N_FONTS = 10;     // the two largest only for troop numbers
    static constexpr int N_NAME_FONTS = 8;
    gui::Font _fonts[N_FONTS];          // label fonts, model units -> they scale with zoom
    bool _fontsOk = false;
    // UI fonts in a size ladder: overlays (menu, game over) pick the font whose model size gives a
    // constant size on screen at the current zoom
    static constexpr int N_UI = 48;
    gui::Font _ui[2][N_UI];         // [0] normal, [1] bold; size 3 * 1.15^i
    gui::Point _hoverPt;            // cursor in model coordinates (menu button hover)
    double _viewPxW = 0, _viewPxH = 0;      // viewport size in screen units: the canvas always fills it
    void updateViewport();
    // When the window is larger than the zoomed map, the map is drawn centred: map space =
    // model space shifted by this offset. Overlays (menu, HUD) stay in model space.
    gui::Point mapOffset() const;
    bool _mapSpace = false;         // true while drawing the map (visibleRect then returns map space)
    std::string _playerName;        // typed on the start screen (UTF-8)
    cfg::Difficulty _difficulty = cfg::Difficulty::Normal;
    bool _nameFocus = true;
    double _caretT0 = 0;
    gui::Cursor::Type _cursor = gui::Cursor::Type::Default;
    bool _iBeam = false;            // natID has no text cursor: over the name box we hide it and draw one
    void updateCursor();         // the name box takes the keys (click it to focus, elsewhere to leave)
    Screen _beforeManual = Screen::Menu;
    bool _pausedBeforeManual = false;
    std::vector<gui::Rect> _overlayRects;   // HUD panels on the map: clicks there do not attack
    std::vector<gui::Point> _centroid;  // per nation, model coordinates (glides to the target)
    std::vector<gui::Point> _centroidTarget;
    double _frameMs = 0;            // smoothed onDraw time
    int _rowsRebuilt = 0;           // style shapes rebuilt in the last refresh

    // shapes prepared once (natID rule: create outside onDraw)
    gui::Shape _star;               // city (house icon)
    gui::Shape _factory;
    gui::Shape _shield;
    gui::Shape _ring;               // unit circle: shield radius preview
    gui::Shape _badge;              // unit circle: round badge behind building icons
    gui::DrawableString _strTitle;
    gui::DrawableString _strPaused;

    void refreshRows(bool force);   // show the current state at once
    // zoom onto the chosen start position (map coordinates, _zoomT0 = 0: not running)
    static constexpr double START_VIEW = 0.03;  // the start area takes this share of the window width
    static constexpr double ZOOM_S = 0.8;       // duration in seconds
    gui::Point _zoomFrom, _zoomTo;
    double _zoomS0 = 1, _zoomS1 = 1, _zoomT0 = 0;
    void zoomToStart();
    void stepZoom();
    void collectChanges();          // after a tick: which tiles changed owner
    void revealChanges(double fraction);    // show this share of them (0..1)
    void restyle(int tile);
    void rebuildShapes();
    void computeCentroids(bool snap);
    int styleOf(int tile) const;
    gui::Point tileCenter(int tile) const;
    static double now();
    void addFloater(int tile, const td::String& s, td::ColorID c, int font = 3);
    void processEffects();          // notices -> feed + floaters, attack gold -> floaters
    void drawEffects();
    void drawUnderAttack(const gui::Rect& rect);
    void updateFrontTiles();
    void drawFrontLabels();
    gui::Point expansionPoint() const;
    std::map<int, gui::Point> _frontPos;    // attack id -> where its label is now
    // new attack on me: the window edge blinks red twice
    static constexpr double ALERT_S = 1.2;
    double _alertT0 = -100;
    int _alertSeen = 0;             // newest attack on me that was already shown
    void drawAlert();
    const gui::Font* font(int i) const { return _fontsOk ? &_fonts[std::clamp(i, 0, N_FONTS - 1)] : nullptr; }
    int tileAt(const gui::Point& modelPt) const;
    gui::Rect tileRect(int tile) const;
    gui::Point regionCenter(int region) const;
    void visibleRect(gui::Rect& r) const;

    void drawMap(const gui::Rect& rect);
    void drawBuildings(const gui::Rect& rect);
    void drawLabels();
    void drawDebugOverlay();
    void drawRegionGrid();
    void drawPlacement();
    void drawSpawnChoice();
    void drawMenu();
    void drawOverOverlay();
    void drawEscMenu();
    // round menu of a nation (right click): info on top, attack left and right, letter (alliance) at the bottom
    static constexpr double RING_R = 66, RING_IN = 0.36;    // radius in screen pixels, hole
    enum RingPart { RingNone = -1, RingInfo = 0, RingAttackR = 1, RingLetter = 2, RingAttackL = 3, RingClose = 4 };
    gui::Shape _wedge[4], _swordR, _swordL;
    int _ringNation = -1;           // -1 = closed
    gui::Point _ringPt;             // clicked point in map space: the menu stays on the nation when the map moves
    bool _ringInfo = false;         // info card open
    double _ringT0 = 0;
    void openRing(int nation, const gui::Point& mapPt);
    void closeRing() { _ringNation = -1; }
    gui::Point ringCenter() const;  // model space, kept inside the window
    int ringHit(const gui::Point& p) const;
    void ringAction(int part);
    void drawRing();
    void attackTile(int tile);      // left click on foreign land / sword
    // letters and alliances above the attack list
    struct DipMsg { td::String text; td::ColorID color; double t0; };
    std::vector<DipMsg> _dipMsgs;   // answers, shown for a few seconds
    void addDipMsg(const char* trId, int nation, td::ColorID c);
    void drawDiplomacy(double bottom);
    void setEscMenu(bool open);     // opening pauses the game, closing resumes it
    void addButton(const gui::Rect& r, int id, const td::String& txt);
    const gui::Font* uiFont(double screenPx, bool bold) const;
    // icon radius: grows with zoom like the map, but stays between 7 and 16 screen pixels
    // (x mul for the capital) so buildings are visible when zoomed out and not huge when zoomed in
    // radius of a building badge: grows with the zoom, but is at least 6 (whole map on screen) and at most 18 screen pixels
    double badgeR(bool capital) const { return std::clamp(TILE_PX * 1.3, px(6), px(18)) * (capital ? 1.2 : 1.0); }
    std::vector<gui::Point> _badgePts;      // badges drawn in this frame (labels keep clear of them)
    // round badge with a building icon in the owner's colour; level > 1 shows the stack count above it
    void drawBuildingBadge(const gui::Point& c, Building b, int owner, int level, bool capital, bool pending);
    double px(double screenPx) const { return screenPx / (getScale() > 0 ? getScale() : 1.0); }   // screen px -> model
    void startDemo();               // bots play behind the start screen
    void textPx(const td::String& s, const gui::Rect& r, double size, bool bold, td::ColorID c,
                td::TextAlignment a = td::TextAlignment::Left, td::VAlignment v = td::VAlignment::Center);
    void panelPx(const gui::Rect& r, td::ColorID accent = ui::Accent);
    // ---- look (see Ui.h)
    ui::Round _round;
    gui::Image _logo{":logo"};
    std::map<int, double> _hot;     // button id -> how far it is lit up
    double _diffPos = 1;            // difficulty switch: where the sliding marker is
    double _menuT0 = now();         // start screen opened (slides in)
    double hot(const gui::Rect& r, int id);
    double textW(const td::String& t, double size, bool bold) const;
    void dialog(const gui::Rect& panel, td::ColorID edge);
    void button(const gui::Rect& b, int id, const td::String& txt, bool primary, double size);
    bool hovered(const gui::Rect& r) const { return _hoverPt.x >= r.left && _hoverPt.x <= r.right && _hoverPt.y >= r.top && _hoverPt.y <= r.bottom; }
    void drawManual();
    void drawHud();                 // attack list, leaderboard, feed (map overlays)
    void drawDebugHud();            // F1: AI debug panel as a map overlay
    td::String displayName(int nation) const;
    void step();                    // timer callback

protected:
    void onDraw(const gui::Rect& rect) override;
    bool getModelSize(gui::Size& modelSize) const override;
    void onPrimaryButtonPressed(const gui::InputDevice& inputDevice) override;
    void onPrimaryButtonReleased(const gui::InputDevice& inputDevice) override;
    void onCursorDragged(const gui::InputDevice& inputDevice) override;
    void handleClick(const gui::Point& p);
    void onSecondaryButtonPressed(const gui::InputDevice& inputDevice) override;
    void onCursorMoved(const gui::InputDevice& inputDevice) override;
    bool onZoom(const gui::InputDevice& inputDevice) override;
    bool onScroll(const gui::InputDevice& inputDevice) override;   // mouse wheel = zoom at cursor
    bool onKeyPressed(const gui::Key& key) override;
    void onResize(const gui::Size& newSize) override;

public:
    GameCanvas();

    void newGame(std::uint32_t seed);
    void restart(bool sameSeed);
    void showMenu();
    void togglePause();
    void setSpeed(int s);
    void showManual();
    void setDifficulty(cfg::Difficulty d) { _difficulty = d; }
    cfg::Difficulty difficulty() const { return _difficulty; }
    td::String difficultyName() const;
    bool menuLike() const { return _screen == Screen::Menu || (_screen == Screen::Manual && _beforeManual == Screen::Menu); }
    void setPlayerName(const std::string& n) { _playerName = n; }
    const std::string& playerName() const { return _playerName; }
    void cycleSpeed() { setSpeed(_speed == 1 ? 2 : _speed == 2 ? 4 : 1); }
    void toggleDebug();
    void toggleRegions();
    void nextDebugBot();
    void zoom(double factor);
    void fitToWindow();             // whole map visible
    void cancelAttacks();
    void cancelAttack(int attackId);
    void setAttackShare(double s) { _attackShare = s; if (onUpdate) onUpdate(); }
    bool tryBuild(int tile, Building b);
    // Shop: choose a building to place (same building again = cancel). The next left click builds it.
    void startPlacing(Building b);
    Building placing() const { return _placing; }

    const Game* game() const { return _game.get(); }
    Screen screen() const { return _screen; }
    bool isPaused() const { return _paused; }
    int speed() const { return _speed; }
    bool isDebug() const { return _debug; }
    int debugBot() const { return _debugBot; }
    double attackShare() const { return _attackShare; }
    double frameMs() const { return _frameMs; }
    int rowsRebuilt() const { return _rowsRebuilt; }
    td::String eventText() const;
};
