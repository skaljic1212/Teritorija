#pragma once
#include <gui/Application.h>
#include "MainWindow.h"

class Application : public gui::Application
{
protected:
    gui::Window* createInitialWindow() override
    {
        return new MainWindow(); // natID owns and deletes the window
    }

public:
    Application(int argc, const char** argv)
    : gui::Application(argc, argv)
    {
    }
};
