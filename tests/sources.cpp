#include "sources.hpp"
#include "installshield_fixture.hpp"
#include "zip_fixture.hpp"

#include <zlib.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <sys/wait.h>
#include <unistd.h>

namespace {

namespace fs = std::filesystem;
using test_data::Bytes;
using test_data::Member;
using test_data::zip;

struct TempDirectory {
    fs::path path;
    TempDirectory() {
        char name[] = "nextmud-test-XXXXXX";
        if (!mkdtemp(name)) {
            throw std::runtime_error("cannot create temporary test directory");
        }
        path = name;
    }
    ~TempDirectory() {
        std::error_code ec;
        fs::remove_all(path, ec);
    }
};

void save(const fs::path& path, const Bytes& bytes) {
    std::ofstream file(path, std::ios::binary);
    file.exceptions(std::ios::badbit | std::ios::failbit);
    file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    file.close();
}

std::vector<Member> fixture() {
    std::vector<Member> members{{"WCCITEM2.VIR", {}, true}, {"unrelated.exe", {9}}};
    for (auto name : {"wccitem2.vir", "WCCCLAS2.VIR", "WCCKNMS2.VIR", "WCCSPEL2.VIR",
                      "WCCRACE2.VIR", "WCCACTS2.VIR", "WCCMP002.VIR", "WCCSHOP2.VIR",
                      "WCCMSG2.VIR", "WCCTEXT2.VIR", "WCCUPDA2.DAT", "WCCMMHLP.MSG",
                      "WCCTEXT.MSG", "WCCMAP01.ANS"}) {
        members.push_back({name, {42}});
    }
    for (std::string type : {"BAN", "EMB", "HSE", "STA", "STO"}) {
        members.push_back({"WCC" + type + ".ZIP",
                           zip({{"test." + type, {'a', 'l', 'p', 'h', 'a'}, 5, 0xd0e0396a}})});
    }
    return members;
}

int run(const fs::path& source, const char* option = "--import") {
    const auto child = fork();
    if (child == 0) {
        execl(NEXTMUD_EXE, "nextmud", option, source.c_str(), "--check-archives", nullptr);
        _exit(127);
    }
    int status = 0;
    if (child < 0 || waitpid(child, &status, 0) != child || !WIFEXITED(status)) {
        throw std::runtime_error("failed to run nextmud");
    }
    return WEXITSTATUS(status);
}

void reads_outer_zip(const fs::path& root) {
    const auto inner = test_data::installshield(fixture());
    const auto size = static_cast<std::uint32_t>(inner.size());
    const auto crc = static_cast<std::uint32_t>(crc32(0, inner.data(), size));
    const auto source = root / "outer.zip";
    save(source, zip({{"Wccmmud.Z", inner, size, crc}}));
    const auto files = nextmud::read_sources(source);
    if (files.size() != 19 || files.at("WCCITEM2.VIR") != Bytes{42} ||
        files.at("WCCHSE.ZIP/TEST.HSE") != Bytes{'a', 'l', 'p', 'h', 'a'}) {
        throw std::runtime_error("missing selected root or nested resource");
    }
    const auto extracted = root / "extracted";
    fs::create_directory(extracted);
    save(extracted / "wccmmud.z", inner);
    save(extracted / "extra.zip", {1, 2});
    if (nextmud::read_sources(extracted) != files) {
        throw std::runtime_error("ZIP and directory selected different bytes");
    }
    if (run(source) != 0 || run(extracted) != 0) {
        throw std::runtime_error("archive check failed on a valid source");
    }
    if (run(source, "--pack") != 2 || run(extracted / "extra.zip") != 1) {
        throw std::runtime_error("expected distinct usage and corrupt source failures");
    }
    if (nextmud::read_sources(source) != files || nextmud::read_sources(extracted) != files) {
        throw std::runtime_error("checking archives changed their content");
    }
}

void rejects(const fs::path& path, std::string_view reason) {
    try {
        static_cast<void>(nextmud::read_sources(path));
    } catch (const std::runtime_error& error) {
        if (std::string_view(error.what()).find(reason) != std::string_view::npos) {
            return;
        }
        throw;
    }
    throw std::runtime_error("expected rejection: " + std::string(reason));
}

void unsafe_sources(const fs::path& root) {
    const auto dir = root / "unsafe";
    fs::create_directory(dir);
    rejects(dir, "missing root");
    fs::create_symlink("missing", dir / "WCCMMUD.Z");
    rejects(dir, "unsafe");
    rejects(dir / "WCCMMUD.Z", "cannot open");
    fs::remove(dir / "WCCMMUD.Z");
    save(dir / "WCCMMUD.Z", {0});
    save(dir / "wccmmud.z", {0});
    rejects(dir, "duplicate");
    fs::remove(dir / "wccmmud.z");
    save(dir / "WCCMMUD.Z", test_data::installshield({{"WCCRACE2.VIR", {1}, true}}));
    rejects(dir, "missing root WCCRACE2.VIR");
}

void resource_profile(const fs::path& root) {
    const auto dir = root / "resources";
    fs::create_directory(dir);
    auto members = fixture();
    for (const auto& name : {"OTHER.BAN", "SUB/OK.STO", "SUB/"}) {
        members.back().content = zip({{name, {}, 0, 0}});
        save(dir / "WCCMMUD.Z", test_data::installshield(members));
        rejects(dir, "WCCSTO.ZIP");
    }
    members.back().content = zip({{"TEST.STO", {42}, 1, 0}});
    save(dir / "WCCMMUD.Z", test_data::installshield(members));
    rejects(dir, "WCCSTO.ZIP: ZIP: CRC mismatch in TEST.STO");
    members.back().content = zip({});
    save(dir / "WCCMMUD.Z", test_data::installshield(members));
    rejects(dir, "WCCSTO.ZIP");
}

} // namespace

int main() {
    try {
        TempDirectory root;
        reads_outer_zip(root.path);
        unsafe_sources(root.path);
        resource_profile(root.path);
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
