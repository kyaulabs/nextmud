#include "btrieve.hpp"
#include "sources.hpp"

#include <cstddef>
#include <exception>
#include <iostream>
#include <sstream>
#include <string_view>

int main(int argc, char** argv) {
    const std::string_view mode = argc == 4 ? argv[3] : "";
    if (argc != 4 || std::string_view(argv[1]) != "--import" ||
        (mode != "--check-archives" && mode != "--check-records")) {
        std::cerr << "Usage: nextmud --import <ZIP or directory> --check-archives|--check-records\n";
        return 2;
    }
    try {
        const auto files = nextmud::read_sources(argv[2]);
        if (mode == "--check-records") {
            std::ostringstream report;
            for (const auto& layout : nextmud::databases) {
                const auto records = nextmud::read_records(layout.name, files.at(layout.name));
                report << layout.name << ": " << records.size() << " records\n";
            }
            std::cout << report.str() << "Record check passed. Updates not applied. No pack written.\n";
            return 0;
        }
        std::size_t bytes = 0;
        for (const auto& [name, content] : files) {
            bytes += content.size();
        }
        std::cout << "Archive check passed: " << files.size() << " source files, " << bytes
                  << " bytes. Database records not checked. No pack written.\n";
    } catch (const std::exception& error) {
        std::cerr << (mode == "--check-records" ? "Record" : "Archive")
                  << " check failed: " << error.what() << '\n';
        return 1;
    }
}
