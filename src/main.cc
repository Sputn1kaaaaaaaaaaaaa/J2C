#include <iostream>
#include "include/utils.hpp"
#include <unistd.h>

/* utils.cc does most of the work */
int main(int argc, char* argv[]) {
    /* exit if sudo is not used */
    if (getuid() != 0) {
        std::cerr << "Error: This program must be run with sudo privileges" << std::endl;
        return 1;
    }

    std::cout << "Sudo privileges confirmed. Continuing..." << std::endl;
    if (j_utils::parseargs(argc, argv) != 0) {
        std::cerr << "Error: Failed to parse arguments" << std::endl;
        return 1;
    }
    return 0;
}

