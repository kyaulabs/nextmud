#include "sources.hpp"

#include <cstddef>
#include <exception>
#include <iostream>
#include <string_view>

int main(int argc, char** argv) {
    if (argc != 4 || std::string_view(argv[1]) != "--import" ||
        std::string_view(argv[3]) != "--check-archives") {
        std::cerr << "Usage: nextmud --import <ZIP or directory> --check-archives\n";
        return 2;
    }
    try {
        const auto files = nextmud::read_sources(argv[2]);
        std::size_t bytes = 0;
        for (const auto& [name, content] : files) {
            bytes += content.size();
        }
        std::cout << "Archive check passed: " << files.size() << " source files, " << bytes
                  << " bytes. Database records not checked. No pack written.\n";
    } catch (const std::exception& error) {
        std::cerr << "Archive check failed: " << error.what() << '\n';
        return 1;
    }
}
