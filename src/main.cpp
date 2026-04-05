#include "app.h"

int APIENTRY wWinMain(HINSTANCE instance, HINSTANCE, PWSTR commandLine, int) {
    App app;
    return app.Run(instance, commandLine ? commandLine : L"");
}
