// Usage: sim <data folder> <output folder> < script
// Script lines:  key <name> | type <text> | wait <ms> | epoch <utc> | shot <file> | wifi off|on|none
#include <iostream>
#include <sstream>
#include "../src/core/boot.h"
#include "../src/core/shell.h"
#include "../src/core/storage.h"
#include "fakes.h"

static void run(uint32_t ms) { for (uint32_t t = 0; t < ms || sim::pending(); t += 20) shell::loop(); }
int main(int argc, char** argv) {
    storage::setRoot(argc > 1 ? argv[1] : "sim/data", true);
    storage::setStatus("microSD (SDHC, 29 GB)");
    std::string out = argc > 2 ? argv[2] : ".", line;
    bool booted = false;
    auto boot = [&] { if (!booted) { booted = true; shell::splash(); bootApps(); run(60); } };
    while (std::getline(std::cin, line)) {
        std::istringstream in(line);
        std::string cmd, a;
        in >> cmd;
        std::getline(in >> std::ws, a);
        if (cmd == "epoch") { sim::setEpoch(atoll(a.c_str())); continue; }
        if (cmd == "wifi") { sim::wifiSaved = a != "none"; sim::wifiState = a == "on" ? 2 : 0; continue; }
        boot();
        if (cmd == "key") {
            static const struct { const char* n; K k; } kN[] = {{"up", K::Up}, {"down", K::Down}, {"left", K::Left}, {"right", K::Right}, {"enter", K::Enter}, {"back", K::Back}, {"esc", K::Esc}, {"tab", K::Tab}, {"side", K::Side}};
            Key k;
            k.code = K::Char; k.ch = a.empty() ? ' ' : a[0];
            for (auto& n : kN) if (a == n.n) k.code = n.k;
            sim::press(k); run(40);
        } else if (cmd == "type") { for (char c : a) { Key k; k.code = K::Char; k.ch = c; sim::press(k); } run(40); }
        else if (cmd == "wait") run(atoi(a.c_str()));
        else if (cmd == "shot") { shell::dirty(); run(20); sim::savePng(out + "/" + a + ".png"); }
        else if (!cmd.empty()) std::cerr << "unknown: " << line << "\n";
    }
    shell::home();
    _Exit(0);   // the font objects expect to live forever
}
