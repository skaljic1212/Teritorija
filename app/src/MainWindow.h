#pragma once
#include <gui/Window.h>
#include <gui/Slider.h>
#include <chrono>
#include "Leaderboard.h"
#include "MainView.h"
#include "MenuBar.h"
#include "StatusBar.h"
#include "ToolBar.h"

class MainWindow : public gui::Window
{
    MenuBar _menuBar;
    ToolBar _toolBar;
    StatusBar _statusBar;
    MainView _view;
    Leaderboard _board;
    bool _panelShown = false;
    bool _barShown = true;          // bottom bar is hidden on the start screen (bigger map)
    std::chrono::steady_clock::time_point _msgTime;
    bool _msgActive = false;

    enum : td::UINT4 { DlgSeed = 100, DlgName = 101, DlgBoard = 102 };

    GameCanvas& canvas() { return _view.canvas(); }
    void updateHud();
    void showMessage(const td::String& s);
    void handleMenuButton(int id);
    void askSeed();
    void setLanguage(const char* lang);
    void showBoard();
    void showControls();
    void gameOver();

protected:
    bool onActionItem(gui::ActionItemDescriptor& aiDesc) override;
    bool onChangedValue(gui::Slider* pSlider) override;

public:
    MainWindow();
};
