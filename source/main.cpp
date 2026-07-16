#include <exception>
#include <iostream>

#include "App.hpp"

int main(int argc, char* argv[])
{
    fontaine::App app;
    bool success = app.init();
    if (!success)
        return EXIT_FAILURE;

    try {
        success = app.run(argc, argv);
    }
    catch (const std::exception& e) {
        std::cout << e.what() << '\n';
        return EXIT_FAILURE;
    }

    return success ? EXIT_SUCCESS : EXIT_FAILURE;
}
