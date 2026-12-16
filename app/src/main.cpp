#include "Application.h"
#include "AppArgs.h"
#include <gui/WinMain.h>

int main(int argc, const char* argv[])
{
    AppArgs::get().parse(argc, argv);       // -seed=N, -map=WxH
    Application app(argc, argv);
    // English on the first run; Bosnian can be chosen on the start screen (the choice is kept in app properties).
    auto appProperties = app.getProperties();
    td::String trLang = appProperties->getValue("translation", "EN");
    app.init(trLang);
    return app.run();
}
