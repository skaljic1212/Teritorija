#include "LeaderboardView.h"

LeaderboardView::LeaderboardView(Leaderboard& lb)
: _vl(2)
{
    dp::IDataSet* pDS = lb.createSortedDataSet();
    if (pDS)
    {
        gui::Columns cols(_table.allocBindColumns(7));
        cols << gui::ThSep::DoNotShowThSep
             << gui::Header(0, tr("colName"), "", 140)
             << gui::Header(1, tr("colDifficulty"), "", 85)
             << gui::Header(2, tr("colWon"), "", 60, td::HAlignment::Center)
             << gui::Header(3, tr("colSeconds"), "", 70, td::HAlignment::Right)
             << gui::Header(4, tr("colLand"), "", 75, td::HAlignment::Right)
             << gui::Header(5, tr("colSeed"), "", 100, td::HAlignment::Right)
             << gui::Header(6, tr("colPlayed"), "", 130);
        _table.init(pDS);
        _lblInfo.setTitle(tr("boardInfo"));
    }
    else
        _lblInfo.setTitle(tr("boardError"));
    _vl << _lblInfo << _table;
    setLayout(&_vl);
}

LeaderboardDialog::LeaderboardDialog(gui::Frame* parent, Leaderboard& lb, td::UINT4 dlgID)
: gui::Dialog(parent, {{gui::Dialog::Button::ID::OK, tr("Ok"), gui::Button::Type::Default}}, gui::Size(740, 380), dlgID)
, _view(lb)
{
    setTitle(tr("showBoard"));
    setCentralView(&_view);
}
