#pragma once
#include <gui/MenuBar.h>

// Menu / action IDs, shared by MenuBar, ToolBar and MainWindow::onActionItem
namespace menu
{
enum : td::BYTE { Game = 10, View = 20, Help = 30, Board = 40 };
enum : td::BYTE {
    NewGame = 10, NewGameSeed = 11, Pause = 12, Restart = 13,   // Game
    CancelAttacks = 14, BackToMenu = 15,
    Debug = 20, ZoomIn = 21, ZoomOut = 22, Regions = 23,        // View
    Controls = 30,                                              // Help
    ShowBoard = 40                                              // Leaderboard
};
}

class MenuBar : public gui::MenuBar
{
    gui::SubMenu _subGame;
    gui::SubMenu _subView;
    gui::SubMenu _subHelp;
    gui::SubMenu _subBoard;

    void populateGame()
    {
        auto& items = _subGame.getItems();
        items[0].initAsActionItem(tr("newGame"), menu::NewGame, "n");
        items[1].initAsActionItem(tr("newGameSeed"), menu::NewGameSeed);
        items[2].initAsSeparator();
        items[3].initAsActionItem(tr("pause"), menu::Pause);
        items[4].initAsActionItem(tr("restart"), menu::Restart);
        items[5].initAsActionItem(tr("cancelAttacks"), menu::CancelAttacks);
        items[6].initAsActionItem(tr("backToMenu"), menu::BackToMenu);
        items[7].initAsSeparator();
        items[8].initAsQuitAppActionItem(tr("Quit"), "q");
    }

    void populateView()
    {
        auto& items = _subView.getItems();
        items[0].initAsActionItem(tr("aiDebug"), menu::Debug);
        items[0].setAsCheckable();
        items[1].initAsActionItem(tr("regionGrid"), menu::Regions);
        items[2].initAsActionItem(tr("zoomIn"), menu::ZoomIn, "+");
        items[3].initAsActionItem(tr("zoomOut"), menu::ZoomOut, "-");
    }

public:
    MenuBar()
    : gui::MenuBar(4)
    , _subGame(menu::Game, tr("mGame"), 9)
    , _subView(menu::View, tr("mView"), 4)
    , _subHelp(menu::Help, tr("mHelp"), 1)
    , _subBoard(menu::Board, tr("mBoard"), 1)
    {
        populateGame();
        populateView();
        _subHelp.getItems()[0].initAsActionItem(tr("controls"), menu::Controls);
        _subBoard.getItems()[0].initAsActionItem(tr("showBoard"), menu::ShowBoard);
        _menus[0] = &_subGame;
        _menus[1] = &_subView;
        _menus[2] = &_subHelp;
        _menus[3] = &_subBoard;
    }
};
