#pragma once
// Small modal dialog with one text field: used for "New game with seed…" and the
// leaderboard name after a win.
#include <gui/Dialog.h>
#include <gui/HorizontalLayout.h>
#include <gui/Label.h>
#include <gui/LineEdit.h>
#include <gui/View.h>

class TextInputView : public gui::View
{
    gui::Label _lbl;
    gui::LineEdit _edit;
    gui::HorizontalLayout _hl;
public:
    TextInputView(const td::String& label, const td::String& initial)
    : _lbl(label)
    , _hl(2)
    {
        _edit.setText(initial);
        _hl << _lbl << _edit;
        setLayout(&_hl);
    }
    td::String text() const { return _edit.getText(); }
    void focusEdit() { _edit.setFocus(); }
};

class TextInputDialog : public gui::Dialog
{
    TextInputView _view;
public:
    TextInputDialog(gui::Frame* parent, const td::String& title, const td::String& label,
                    const td::String& initial, td::UINT4 dlgID)
    : gui::Dialog(parent, {{gui::Dialog::Button::ID::OK, tr("Ok"), gui::Button::Type::Default},
                           {gui::Dialog::Button::ID::Cancel, tr("Cancel")}}, gui::Size(380, 70), dlgID)
    , _view(label, initial)
    {
        setTitle(title);
        setCentralView(&_view);
    }
    td::String text() const { return _view.text(); }
};
