#pragma once
// Leaderboard window: a natID TableEdit filled from the SQLite data set, sorted by fastest win.
#include <gui/Dialog.h>
#include <gui/TableEdit.h>
#include <gui/VerticalLayout.h>
#include <gui/Label.h>
#include <gui/View.h>
#include "Leaderboard.h"

class LeaderboardView : public gui::View
{
    gui::Label _lblInfo;
    gui::TableEdit _table;
    gui::VerticalLayout _vl;
public:
    LeaderboardView(Leaderboard& lb);
};

class LeaderboardDialog : public gui::Dialog
{
    LeaderboardView _view;
public:
    LeaderboardDialog(gui::Frame* parent, Leaderboard& lb, td::UINT4 dlgID);
};
