#include "btrieve.hpp"
#include "console.hpp"
#include "pack.hpp"
#include "sources.hpp"
#include "world.hpp"

#include <array>
#include <cstddef>
#include <cstdlib>
#include <exception>
#include <iostream>
#include <optional>
#include <sstream>
#include <string_view>
#include <unistd.h>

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
              << world.maps.size() << " ANSI map, " << world.descriptions.size() << " descriptions\n";
}

void report_references(const nextmud::ReferenceReport& refs) {
    std::cout << refs.exits << " exits resolved\n";
    if (refs.missing_maps || !refs.unresolved_links.empty()) {
        std::cerr << "Warnings: " << refs.unresolved_links.size() << " unresolved text links, "
                  << refs.missing_maps << " rooms with unavailable maps\n";
    }
    for (const auto& link : refs.unresolved_links) {
        std::cerr << "Warning: text " << link.number << " part " << link.part
                  << " links to missing text " << link.target << '\n';
    }
}

} // namespace

int main(int argc, char** argv) {
    const std::string_view mode = argc == 4 ? argv[3] : "";
    const std::string_view command = argc > 1 ? argv[1] : "";
    const bool verify = command == "--pack" && mode == "--verify";
    const std::string_view option = argc == 8 ? argv[7] : "";
    std::optional<nextmud::Practice> practice;
    if (argc == 7) {
        practice = nextmud::Practice::doors;
    } else if (option == "--practice-search") {
        practice = nextmud::Practice::search;
    } else if (option == "--practice-gate") {
        practice = nextmud::Practice::gate;
    } else if (option == "--practice-house") {
        practice = nextmud::Practice::house;
    } else if (option == "--practice-class") {
        practice = nextmud::Practice::class_exit;
    } else if (option == "--practice-race") {
        practice = nextmud::Practice::race_exit;
    } else if (option == "--practice-level") {
        practice = nextmud::Practice::level_exit;
    } else if (option == "--practice-arena") {
        practice = nextmud::Practice::arena;
    }
    const bool character = practice && command == "--pack" &&
                           std::string_view(argv[3]) == "--console" && std::string_view(argv[4]) == "--character";
    const bool console = character || (command == "--pack" && mode == "--console");
    const bool check = command == "--import" && (mode == "--check-archives" ||
                       mode == "--check-records" || mode == "--check-world");
    const bool output = argc == 5 && command == "--import" && std::string_view(argv[3]) == "--output";
    if (!verify && !console && !check && !output) {
        std::cerr << "Usage: nextmud --import <ZIP or directory> "
                     "--check-archives|--check-records|--check-world\n"
                     "       nextmud --import <ZIP or directory> --output <world.pack>\n"
                     "       nextmud --pack <world.pack> --verify\n"
                     "       nextmud --pack <world.pack> --console [--character <race> <class> "
                     "[--practice-search|--practice-gate|--practice-house|"
                     "--practice-class|--practice-race|--practice-level|--practice-arena]]\n";
        return 2;
    }
    try {
        if (verify || console) {
            const auto pack = nextmud::read_pack(argv[2]);
            if (console) {
                auto player = character ? nextmud::Explorer(pack, {argv[5], argv[6]}, *practice)
                                        : nextmud::Explorer(pack);
                const bool color = isatty(STDOUT_FILENO) && !std::getenv("NO_COLOR");
                nextmud::run_console(player, std::cin, std::cout, color);
                return 0;
            }
            std::cout << pack.count("ROOM") << " rooms, " << pack.count("TEXT") << " texts\n";
            report_references(pack.references());
            std::cout << "Pack verified. Content SHA-256: " << pack.identity() << '\n';
            return 0;
        }
        if (mode == "--check-world" || output) {
            const auto world = nextmud::read_world(nextmud::read_sources(argv[2]));
            if (output) {
                const auto pack = nextmud::publish_pack(argv[4], nextmud::encode_pack(world));
                report_world(world);
                report_references(pack.references());
                std::cout << "Pack published. Content SHA-256: " << pack.identity() << '\n';
            } else {
                report_world(world);
                report_references(world.references);
                std::cout << "World check passed. No pack written.\n";
            }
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
        if (output || console) {
            std::cerr << (console ? "Console" : "Import") << " failed: " << error.what() << '\n';
            return 1;
        }
        const auto label = verify ? "Pack" : mode == "--check-world" ? "World" :
                           mode == "--check-records" ? "Record" : "Archive";
        std::cerr << label << " check failed: " << error.what() << '\n';
        return 1;
    }
}
