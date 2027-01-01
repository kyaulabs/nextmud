#include "btrieve.hpp"
#include "sources.hpp"
#include "world.hpp"

#include <array>
#include <cstddef>
#include <exception>
#include <iostream>
#include <sstream>
#include <string_view>

namespace {

void report_world(const nextmud::World& world) {
    std::array<std::size_t, std::size(nextmud::databases) - 1> counts{};
    for (const auto& [key, record] : world.definitions) {
        ++counts.at(static_cast<unsigned>(key.kind) - 1);
    }
    for (std::size_t i = 0; i < counts.size(); ++i) {
        std::cout << nextmud::databases[i].name << ": " << counts[i] << " definitions\n";
    }
    std::cout << world.updates << " updates applied in memory; " << world.short_texts
              << " short text updates preserved\n"
              << world.help.size() << " help bodies, " << world.ui.size() << " UI bodies, "
              << world.maps.size() << " ANSI map, " << world.descriptions.size() << " descriptions\n"
              << world.exits << " exits resolved\n";
    if (world.missing_maps || !world.unresolved_links.empty()) {
        std::cerr << "Warnings: " << world.unresolved_links.size() << " unresolved text links, "
                  << world.missing_maps << " rooms with unavailable maps\n";
    }
    for (const auto& link : world.unresolved_links) {
        std::cerr << "Warning: text " << link.number << " part " << link.part
                  << " links to missing text " << link.target << '\n';
    }
    std::cout << "World check passed. No pack written.\n";
}

} // namespace

int main(int argc, char** argv) {
    const std::string_view mode = argc == 4 ? argv[3] : "";
    if (argc != 4 || std::string_view(argv[1]) != "--import" ||
        (mode != "--check-archives" && mode != "--check-records" && mode != "--check-world")) {
        std::cerr << "Usage: nextmud --import <ZIP or directory> "
                     "--check-archives|--check-records|--check-world\n";
        return 2;
    }
    try {
        if (mode == "--check-world") {
            report_world(nextmud::read_world(nextmud::read_sources(argv[2])));
            return 0;
        }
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
        const auto label = mode == "--check-world" ? "World" :
                           mode == "--check-records" ? "Record" : "Archive";
        std::cerr << label << " check failed: " << error.what() << '\n';
        return 1;
    }
}
