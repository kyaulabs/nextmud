#include "sources.hpp"
#include "pack.hpp"
#include "btrieve_fixture.hpp"
#include "installshield_fixture.hpp"
#include "zip_fixture.hpp"
#include "world_fixture.hpp"

#include <zlib.h>

#include <cstdlib>
#include <fcntl.h>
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

int run(const fs::path& source, const char* mode = "--check-archives", const char* option = "--import",
        const char* output = nullptr, const char* race = nullptr, const char* profession = nullptr,
        const char* practice = nullptr) {
    const auto child = fork();
    if (child == 0) {
        const int empty = open("/dev/null", O_RDONLY);
        if (empty < 0 || dup2(empty, STDIN_FILENO) == -1) {
            _exit(126);
        }
        if (empty != STDIN_FILENO) {
            close(empty);
        }
        execl(NEXTMUD_EXE, "nextmud", option, source.c_str(), mode, output, race, profession, practice, nullptr);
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
    if (run(source, "--check-archives", "--pack") != 2 || run(source, "--unknown") != 2 ||
        run(extracted / "extra.zip") != 1) {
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

void checks_records(const fs::path& root) {
    const auto dir = root / "records";
    fs::create_directory(dir);
    auto members = fixture();
    auto database = [&](std::string_view name) -> Bytes& {
        for (auto& member : members) {
            if (member.name == name && !member.is_template) {
                return member.content;
            }
        }
        throw std::runtime_error("missing test database");
    };
    database("wccitem2.vir") = test_data::v5(1072);
    database("WCCUPDA2.DAT") = test_data::v5(2020);
    database("wccitem2.vir")[4096 + 6] = 1;
    database("WCCUPDA2.DAT")[4096 + 6] = 1;
    auto fixed = [&](std::string_view name, std::uint16_t size, std::uint16_t width) {
        auto& bytes = database(name);
        bytes = test_data::v6(size, width);
        bytes[4u * size + 6] = 1;
    };
    fixed("WCCRACE2.VIR", 4096, 126);
    fixed("WCCCLAS2.VIR", 4096, 156);
    fixed("WCCMP002.VIR", 4096, 1544);
    fixed("WCCSHOP2.VIR", 4096, 504);
    fixed("WCCSPEL2.VIR", 4096, 260);
    fixed("WCCKNMS2.VIR", 1536, 756);
    fixed("WCCMSG2.VIR", 4096, 256);
    fixed("WCCACTS2.VIR", 4096, 1010);
    auto& text = database("WCCTEXT2.VIR");
    text = test_data::v6(2048, 24, true);
    test_data::put16(text, 2048 + 0x1c, 0);
    save(dir / "WCCMMUD.Z", test_data::installshield(members));
    if (run(dir, "--check-records") != 0) {
        throw std::runtime_error("expected all synthetic databases to pass");
    }
    database("WCCUPDA2.DAT")[0x1c] = 2;
    save(dir / "WCCMMUD.Z", test_data::installshield(members));
    if (run(dir, "--check-records") != 1 || run(dir) != 0) {
        throw std::runtime_error("only the record check should reject inconsistent database counts");
    }
}

Bytes load(const fs::path& path) {
    std::ifstream file(path, std::ios::binary);
    file.exceptions(std::ios::badbit | std::ios::failbit);
    Bytes bytes(fs::file_size(path));
    file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    return bytes;
}

void verifies_pack(const fs::path& root) {
    const auto path = root / "only.pack";
    auto bytes = encode_pack(nextmud::read_world(test_data::world_files()));
    save(path, bytes);
    const auto before = fs::last_write_time(path);
    if (run(path, "--verify", "--pack") != 0 || before != fs::last_write_time(path)) {
        throw std::runtime_error("expected read-only standalone verification");
    }
    if (run(path, "--console", "--pack") != 0 || before != fs::last_write_time(path) ||
        run(path, "--console") != 2) {
        throw std::runtime_error("expected local console using only the verified pack");
    }
    if (run(path, "--console", "--pack", "--character", "a", "A") != 0 ||
        run(path, "--console", "--pack", "--character", "a", "missing") != 1 ||
        run(path, "--console", "--pack", "--character", "A") != 2 ||
        run(path, "--verify", "--pack", "--character", "A", "A") != 2 ||
        before != fs::last_write_time(path)) {
        throw std::runtime_error("character console needs a matching pack race and class");
    }
    if (run(path, "--console", "--pack", "--practice-search") != 2 ||
        run(path, "--console", "--pack", "--character", "a", "A", "--other") != 2 ||
        run(path, "--console", "--pack", "--character", "a", "A", "--practice-search") != 1 ||
        before != fs::last_write_time(path)) {
        throw std::runtime_error("search practice requires a character and a qualifying room, not a silent fallback");
    }
    if (run(path, "--console", "--pack", "--practice-gate") != 2 ||
        run(path, "--console", "--pack", "--character", "a", "A", "--practice-gate") != 1 ||
        before != fs::last_write_time(path)) {
        throw std::runtime_error("gate practice needs a character and must not fall back to an ordinary room");
    }
    if (run(path, "--console", "--pack", "--practice-house") != 2 ||
        run(path, "--console", "--pack", "--character", "a", "A", "--practice-house") != 1 ||
        before != fs::last_write_time(path)) {
        throw std::runtime_error("house practice requires a character and reports a missing practice room");
    }
    for (auto option : {"--practice-class", "--practice-race", "--practice-level", "--practice-arena"}) {
        if (run(path, "--console", "--pack", option) != 2 ||
            run(path, "--console", "--pack", "--character", "a", "A", option) != 1 ||
            before != fs::last_write_time(path)) {
            throw std::runtime_error("restriction practice needs a character and a matching route");
        }
    }
    const auto link = root / "linked.pack";
    fs::create_symlink(path.filename(), link);
    if (run(link, "--verify", "--pack") != 1 || run(path, "--verify") != 2) {
        throw std::runtime_error("expected rejection of pack symlink and invalid option pair");
    }
    bytes.back() ^= 1u;
    save(path, bytes);
    if (run(path, "--verify", "--pack") != 1 || run(path, "--console", "--pack") != 1) {
        throw std::runtime_error("corrupt pack passed verification");
    }
}

void failed_publication(const fs::path& root) {
    const auto dir = root / "publish";
    fs::create_directory(dir);
    const auto path = dir / "world.pack";
    const auto original = encode_pack(nextmud::read_world(test_data::world_files()));
    save(path, original);
    const auto before = fs::last_write_time(path);
    auto corrupt = original;
    corrupt[32] ^= 1u;
    try {
        static_cast<void>(nextmud::publish_pack(path, corrupt));
        throw std::logic_error("published a damaged temporary pack");
    } catch (const std::runtime_error& error) {
        if (std::string_view(error.what()).find("identity") == std::string_view::npos) {
            throw;
        }
    }
    if (load(path) != original || fs::last_write_time(path) != before ||
        std::distance(fs::directory_iterator(dir), fs::directory_iterator{}) != 1) {
        throw std::runtime_error("failed publication changed output or left a temporary file");
    }
}

void checks_world(const fs::path& root) {
    const auto dir = root / "world";
    fs::create_directory(dir);
    const auto files = test_data::world_files();
    auto members = fixture();
    for (auto& member : members) {
        if (member.is_template || member.name.ends_with(".ZIP") || member.name == "unrelated.exe") {
            continue;
        }
        member.content = files.at(member.name == "wccitem2.vir" ? "WCCITEM2.VIR" : member.name);
    }
    const auto inner = test_data::installshield(members);
    save(dir / "WCCMMUD.Z", inner);
    const auto size = static_cast<std::uint32_t>(inner.size());
    const auto crc = static_cast<std::uint32_t>(crc32(0, inner.data(), size));
    const auto outer = root / "world.zip";
    save(outer, zip({{"WCCMMUD.Z", inner, size, crc}}));
    if (run(dir, "--check-world") != 0 || run(outer, "--check-world") != 0) {
        throw std::runtime_error("expected both world sources to pass");
    }
    const auto path = root / "world.pack";
    if (run(outer, "--output", "--import", path.c_str()) != 0 || run(path, "--verify", "--pack") != 0) {
        throw std::runtime_error("expected a verified pack from ZIP input");
    }
    const auto original = load(path);
    const auto link = root / "output-link";
    fs::create_symlink(path.filename(), link);
    const auto alias = root / "parent-link";
    fs::create_directory_symlink(".", alias);
    const auto source = load(outer);
    if (run(outer, "--output", "--import", link.c_str()) != 1 || !fs::is_symlink(link) ||
        run(outer, "--output", "--import", (alias / "other.pack").c_str()) != 1 ||
        run(outer, "--output", "--import", outer.c_str()) != 1 || load(outer) != source ||
        run(outer, "--output") != 2 || run(outer, "--check-world", "--import", path.c_str()) != 2) {
        throw std::runtime_error("unsafe pack output or invalid arguments accepted");
    }
    const auto snapshot = root / "previous.pack";
    fs::create_hard_link(path, snapshot);
    std::ranges::reverse(members);
    save(dir / "WCCMMUD.Z", test_data::installshield(members));
    if (run(dir, "--output", "--import", path.c_str()) != 0 || load(path) != original ||
        fs::equivalent(path, snapshot) || fs::status(path).permissions() != fs::perms::owner_read) {
        throw std::runtime_error("expected byte-identical read-only pack on a new inode");
    }
    for (auto& member : members) {
        if (member.name == "WCCUPDA2.DAT") {
            member.content[test_data::update_at(1) + 8 + 4] = 1;
        }
    }
    save(dir / "WCCMMUD.Z", test_data::installshield(members));
    if (run(dir, "--check-world") != 1 || run(dir, "--check-records") != 0) {
        throw std::runtime_error("only the world check should reject changed update images");
    }
    if (run(dir, "--output", "--import", path.c_str()) != 1 || load(path) != original) {
        throw std::runtime_error("a corrupt source must leave the previous pack intact");
    }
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
        checks_records(root.path);
        verifies_pack(root.path);
        failed_publication(root.path);
        checks_world(root.path);
        unsafe_sources(root.path);
        resource_profile(root.path);
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
