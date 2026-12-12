#pragma once
// HUD in the window's status bar: troops, gold, land %, attack %, seed, time, speed, last event.
#include <gui/StatusBar.h>
#include <gui/Label.h>

class StatusBar : public gui::StatusBar
{
    gui::Label _hud;
    gui::Label _msg;
public:
    StatusBar()
    : gui::StatusBar(3)
    , _hud("Troops 00000 / 00000 | Gold 000000 | Land 00.0% | Attack 100% | Seed 4294967295 | 00:00 x4")
    , _msg("")
    {
        _hud.setResizable();
        _msg.setResizable();
        _msg.setFont(gui::Font::ID::SystemBoldItalic);
        setMargins(4, 2, 4, 2);
        _layout << _hud;
        _layout.appendSpace(16);
        _layout << _msg;
        setLayout(&_layout);
    }
    void setHud(const td::String& s) { _hud.setTitle(s); }
    void setMessage(const td::String& s) { _msg.setTitle(s); }
};
