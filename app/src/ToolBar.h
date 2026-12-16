#pragma once
#include <gui/ToolBar.h>
#include <gui/Image.h>
#include <gui/Slider.h>
#include <gui/View.h>
#include <gui/HorizontalLayout.h>
#include "MenuBar.h"

// Attack-share slider (10..100 %), wrapped in a View so it can sit in the toolbar
// (same pattern as natID.Examples/A_Selected/TestGLAnimation/TBSliderView.h).
class AttackSlider : public gui::Slider
{
protected:
    void getMinSize(gui::Size& minSize) const override
    {
        minSize.height = 22;
        minSize.width = 160;
    }
public:
    AttackSlider()
    : gui::Slider(tr("attackShareTT"))
    {
        setRange(10.0, 100.0);
        setValue(25.0, false); // default 25 %
    }
};

class SliderView : public gui::View
{
    AttackSlider _slider;
    gui::HorizontalLayout _hl;
public:
    SliderView()
    : _hl(1)
    {
        setMargins(0, 0, 0, 0);
        _hl.setMargins(0, 0);
        _hl << _slider;
        setLayout(&_hl);
    }
    gui::Slider* getSlider() { return &_slider; }
};

class ToolBar : public gui::ToolBar
{
    using Base = gui::ToolBar;
    gui::Image _imgPause;
    gui::Image _imgRestart;
    gui::Image _imgDebug;
    SliderView _sliderView;
public:
    ToolBar()
    : gui::ToolBar("teritorijaTB", 4, 4)
    , _imgPause(":imgPause")
    , _imgRestart(":imgRestart")
    , _imgDebug(":imgDebug")
    {
        // initItem() used in older examples is no longer in gui/ToolBar.h -> addItem()
        addItem(tr("attackShare"), tr("attackShareTT"), &_sliderView);
        addItem(tr("pause"), &_imgPause, tr("pauseTT"), menu::Game, 0, 0, menu::Pause);
        addItem(tr("restart"), &_imgRestart, tr("restartTT"), menu::Game, 0, 0, menu::Restart);
        addItem(tr("debug"), &_imgDebug, tr("debugTT"), menu::View, 0, 0, menu::Debug);
    }

    gui::Slider* getAttackSlider() { return _sliderView.getSlider(); }

    void forwardMessagesTo(gui::IMessageConsumer* pConsumer)
    {
        Base::forwardMessagesTo(pConsumer);
        _sliderView.forwardMessagesTo(pConsumer);
    }
};
