/// @file main.cpp
/// Точка входа StockKeeper — системы управления складом.

#include "stockkeeper/cli_controller.h"
#include "stockkeeper/console.h"

#include <iostream>

int main(int argc, char** argv) {
    sk::console::init();
    sk::CliController cli(std::cout, std::cerr);
    return cli.run(argc, argv);
}
