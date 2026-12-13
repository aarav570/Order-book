#include <iostream>

// Usage: orderbook <command_file>. Events go to stdout, diagnostics to stderr.
int main(int argc, char**) {
    if (argc != 2) {
        std::cerr << "usage: orderbook <command_file>\n";
        return 2;
    }
    // TODO: parse commands, drive the engine, print events.
    return 0;
}
