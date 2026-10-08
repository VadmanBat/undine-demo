#include "app/main-window.hpp"
#include "undine/steam-tables.hpp"

#include <iostream>
#include <QApplication>
#include <string>

int main(int argc, char* argv[]) {
    const bool self_check = argc > 1 && std::string(argv[1]) == "--self-check";
    if (self_check) {
        qputenv("QT_QPA_PLATFORM", QByteArray("offscreen"));
    }
    std::cout << "Building steam tables...\n" << std::flush;
    const undine::SteamTables tables;
    std::cout << "Built in " << tables.buildSeconds() << " s, invalid nodes " << tables.invalidNodeCount() << "\n";

    QApplication application(argc, argv);
    QApplication::setStyle("Fusion");
    MainWindow window(tables);
    if (self_check) {
        const bool ok = window.selfCheck();
        std::cout << (ok ? "self-check ok\n" : "self-check failed\n");
        return ok ? 0 : 1;
    }
    window.show();
    return application.exec();
}
