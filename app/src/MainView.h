#pragma once
// Central view: the map canvas inside a ViewScroller (scroll + zoom by natID) and the
// bottom bar. Attack list, leaderboard and the F1 AI debug panel are overlays on the map.
#include <gui/HorizontalLayout.h>
#include <gui/VerticalLayout.h>
#include "BuildBar.h"
#include <gui/View.h>
#include <gui/ViewScroller.h>
#include "GameCanvas.h"

class MainView : public gui::View
{
    GameCanvas _canvas;
    gui::ViewScroller _scroller;
    BuildBar _bar;
    gui::VerticalLayout _vl;
public:
    MainView()
    : _scroller(gui::ViewScroller::Type::ScrollAndAutoHide, gui::ViewScroller::Type::ScrollAndAutoHide)
    , _bar(&_canvas)
    , _vl(2)
    {
        setMargins(0, 0, 0, 0);
        _vl.setMargins(0, 0);
        _scroller.setContentView(&_canvas);
        _vl << _scroller;      // the map fills the window; HUD panels are drawn on it
        _vl << _bar;            // money + shop under the map
        setLayout(&_vl);
    }
    GameCanvas& canvas() { return _canvas; }
    BuildBar& bar() { return _bar; }
};
