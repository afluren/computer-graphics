extern "C" {
    __declspec(dllexport) unsigned long NvOptimusEnablement = 0x00000001;
    __declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}
// add by qian
#include <iostream>

#include "ui/UI.hpp"

using namespace std;

#ifdef _WIN32
    #ifndef _DEBUG
        // #pragma comment( linker, "/subsystem:windows /entry:mainCRTStartup")
    #endif
#endif

int main() {
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
    NRenderer::UI ui{1600, 900, reinterpret_cast < const char*>(u8"服务于本科教学的三维渲染系统")};
    try {
        ui.init();
    }
    catch (const exception& e) {
        cerr<<e.what()<<endl;
    }

    ui.run();
    
    return 0;
}