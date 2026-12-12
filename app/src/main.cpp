#include "Application.h"
#include "AppArgs.h"
#include <gui/WinMain.h>

int main(int argc, const char* argv[])
{
    AppArgs::get().parse(argc, argv);       // -seed=N, -map=WxH
    Application app(argc, argv);
    // Spec: Bosnian is the default UI language (EN also provided; the choice is kept in app properties).
    auto appProperties = app.getProperties();
    td::String trLang = appProperties->getValue("translation", "BA");
    app.init(trLang);
    return app.run();
}
