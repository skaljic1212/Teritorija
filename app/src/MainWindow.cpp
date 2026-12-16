#include "MainWindow.h"
#include "Format.h"
#include "AppArgs.h"
#include "LeaderboardView.h"
#include "TextInputDialog.h"
#include <gui/Application.h>
#include <cstdio>
#include <cmath>
#include <cstdlib>

MainWindow::MainWindow()
: gui::Window(gui::Size(1400, 860))
{
    setTitle(tr("appTitle"));
    _menuBar.setAsMain(this);
    _toolBar.forwardMessagesTo(this);
    setToolBar(_toolBar);
    setCentralView(&_view);
    setStatusBar(_statusBar);

    GameCanvas& c = canvas();
    c.onUpdate = [this]() { updateHud(); };
    c.onMenuButton = [this](int id) { handleMenuButton(id); };
    {
        td::String saved = getAppProperties()->getValue("playerName", td::String());
        c.setPlayerName(saved.c_str());     // name typed last time
        int d = getAppProperties()->getValue("difficulty", 1);
        c.setDifficulty((cfg::Difficulty)std::clamp(d, 0, 2));
        c.onDifficulty = [this](int v) { getAppProperties()->setValue("difficulty", v); };
    }
    c.onLanguage = [this](const char* lang) { setLanguage(lang); };
    c.onGameOver = [this]() { gameOver(); };
    c.onMessage = [this](const td::String& s) { showMessage(s); };
    c.setAttackShare(_toolBar.getAttackSlider()->getValue() / 100.0);

    if (AppArgs::get().hasSeed)             // -seed=N on the command line: start right away
        c.newGame(AppArgs::get().seed);
    updateHud();
}

void MainWindow::updateHud()
{
    GameCanvas& c = canvas();
    const Game* g = c.game();
    if (!g) return;
    // The panel always stays in the layout (hiding it broke the layout); F1 switches its content.
    if (c.isDebug() != _panelShown)
    {
        _panelShown = c.isDebug();
        if (auto* item = _menuBar.getItem(menu::View, 0, 0, menu::Debug)) item->setChecked(_panelShown);
    }
    if (c.menuLike() == _barShown)      // start screen: no bottom bar, the map gets the space
    {
        _barShown = !c.menuLike();
        gui::Geometry geo;          // the layout pass would shrink the window: keep its size
        getGeometry(geo);
        _view.bar().setVisible(_barShown, true);
        setGeometry(geo, true, gui::Frame::Animation::No);
    }
    _view.bar().reDraw();
    // keep the toolbar slider in step with the attack buttons of the bottom bar
    double pct = c.attackShare() * 100;
    if (std::abs(_toolBar.getAttackSlider()->getValue() - pct) > 0.5) _toolBar.getAttackSlider()->setValue(pct, false);

    int me = g->humanId();
    const Nation& n = g->nation(me);
    long secs = g->tickCount() * cfg::TICK_MS / 1000;
    td::String hud;
    hud.format(tr("hudFmt").c_str(), g->seed());      // the numbers are on the map and in the bottom bar
    if (c.isPaused())
    {
        td::String h;
        h.format("%s | %s", hud.c_str(), tr("paused").c_str());
        hud = h;
    }
    if (g->tickCount() < cfg::PEACE_TICKS && c.screen() == GameCanvas::Screen::Playing)
    {
        td::String p, h;
        p.format(tr("hudPeace").c_str(), (cfg::PEACE_TICKS - g->tickCount()) * cfg::TICK_MS / 1000);
        h.format("%s%s", hud.c_str(), p.c_str());
        hud = h;
    }
    _statusBar.setHud(c.menuLike() ? td::String() : hud);   // the demo game behind the menu is not yours

    td::String ev = c.eventText();
    if (ev.length() > 0)
        _statusBar.setMessage(ev);
    else if (_msgActive && std::chrono::steady_clock::now() - _msgTime > std::chrono::milliseconds(cfg::EVENT_SHOW_MS))
    {
        _msgActive = false;
        _statusBar.setMessage("");
    }
    else if (!_msgActive)
        _statusBar.setMessage("");
}

void MainWindow::showMessage(const td::String& s)
{
    _statusBar.setMessage(s);
    _msgActive = true;
    _msgTime = std::chrono::steady_clock::now();
}

void MainWindow::handleMenuButton(int id)
{
    switch (id)
    {
    case GameCanvas::BtnNew: canvas().newGame(Rng::randomSeed()); break;
    case GameCanvas::BtnSeed: askSeed(); break;
    case GameCanvas::BtnControls: showControls(); break;
    case GameCanvas::BtnHowTo: canvas().showManual(); break;
    case GameCanvas::BtnBoard: showBoard(); break;
    case GameCanvas::BtnExit: close(); break;
    default: break;
    }
}

// natID loads the translation when the application starts: keep the choice and start again.
void MainWindow::setLanguage(const char* lang)
{
    if (std::string(getTranslationLang().getExtension().c_str()) == lang) return;
    auto props = getAppProperties();
    props->setValue("translation", td::String(lang));
    props->setValue("playerName", td::String(canvas().playerName().c_str()));   // the typed name stays
    getApplication()->restart();
}

void MainWindow::askSeed()
{
    td::String initial;
    initial.format("%u", canvas().game()->seed());
    auto* dlg = new TextInputDialog(this, tr("newGameSeed"), tr("seed"), initial, DlgSeed);
    dlg->keepOnTopOfParent();
    dlg->openModal([this](gui::Dialog::Button::ID btn, gui::Dialog* d)
    {
        if (btn != gui::Dialog::Button::ID::OK) return;
        td::String txt = static_cast<TextInputDialog*>(d)->text();
        char* end = nullptr;
        unsigned long v = std::strtoul(txt.c_str(), &end, 10);
        if (end == txt.c_str())
        {
            showMessage(tr("msgBadSeed"));
            return;
        }
        canvas().newGame((std::uint32_t)v);
    });
}

void MainWindow::showBoard()
{
    auto* dlg = new LeaderboardDialog(this, _board, DlgBoard);
    dlg->keepOnTopOfParent();
    dlg->openModal();
}

void MainWindow::showControls()
{
    // split in three resources: natID's translation parser rejects very long strings
    td::String txt;
    txt.format("%s\n%s\n%s", tr("controlsText1").c_str(), tr("controlsText2").c_str(), tr("controlsText3").c_str());
    showInfo(tr("controls"), txt);
}

void MainWindow::gameOver()
{
    const Game* g = canvas().game();
    int me = g->humanId();
    bool won = g->playerWon();
    int secs = (int)(g->tickCount() * cfg::TICK_MS / 1000);
    unsigned seed = g->seed();
    double land = 100.0 * g->landShare(me);
    td::String lastName = canvas().playerName().empty() ? getAppProperties()->getValue("playerName", tr("player"))
                                                         : td::String(canvas().playerName().c_str());
    getAppProperties()->setValue("playerName", lastName);
    if (!won || !canvas().playerName().empty())
    {
        if (_board.insert(lastName, won, secs, seed, land, canvas().difficultyName()) && won) showMessage(tr("msgSaved"));
        return;
    }
    auto* dlg = new TextInputDialog(this, tr("youWon"), tr("enterName"), lastName, DlgName);
    dlg->keepOnTopOfParent();
    dlg->openModal([this, secs, seed, land](gui::Dialog::Button::ID btn, gui::Dialog* d)
    {
        td::String name = static_cast<TextInputDialog*>(d)->text();
        if (btn != gui::Dialog::Button::ID::OK || name.length() == 0) name = tr("player");
        getAppProperties()->setValue("playerName", name);
        if (_board.insert(name, true, secs, seed, land, canvas().difficultyName())) showMessage(tr("msgSaved"));
        else showMessage(tr("boardError"));
    });
}

bool MainWindow::onActionItem(gui::ActionItemDescriptor& aiDesc)
{
    auto [menuID, firstSubMenuID, lastSubMenuID, actionID] = aiDesc.getIDs();
    GameCanvas& c = canvas();
    switch (actionID)
    {
    case menu::NewGame: c.newGame(Rng::randomSeed()); return true;
    case menu::NewGameSeed: askSeed(); return true;
    case menu::Pause: c.togglePause(); return true;
    case menu::Restart: c.restart(false); return true;
    case menu::CancelAttacks: c.cancelAttacks(); return true;
    case menu::BackToMenu: c.showMenu(); return true;
    case menu::Debug: c.toggleDebug(); return true;
    case menu::Regions: c.toggleRegions(); return true;
    case menu::ZoomIn: c.zoom(1.25); return true;
    case menu::ZoomOut: c.zoom(0.8); return true;
    case menu::Controls: c.showManual(); return true;
    case menu::ShowBoard: showBoard(); return true;
    default: break;
    }
    return false;
}

bool MainWindow::onChangedValue(gui::Slider* pSlider)
{
    if (pSlider == _toolBar.getAttackSlider())
    {
        canvas().setAttackShare(pSlider->getValue() / 100.0);
        updateHud();
        return true;
    }
    return false;
}
