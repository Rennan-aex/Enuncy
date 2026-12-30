// Um arquivo do motor trocado por outro do mesmo tamanho e com a mesma data. Só usa o que FolderCheck já tinha antes de H2,
// para o mesmo teste reprovar no programa de antes.
#include "engine_check.hpp"

#include <windows.h>
#include <cstdio>
#include <fstream>

using namespace enuncy;
namespace fs = std::filesystem;
#define CHECK(expr) do { if (!(expr)) { \
    std::fprintf(stderr, "falha na linha %d: %s\n", __LINE__, #expr); return __LINE__; } } while (false)

int check_swap(const fs::path& root) {
    // SHA-256 de 32 letras x e de 16 letras x.
    const std::vector<EngineFile> files{{L"cuda\\a.dll", 16, "9c5729595fb287cc2a2256280448bbe706c0a866f0372515c7483de2af4e6532"},
        {L"m.bin", 32, "c62e4615bd39e222572f3a1bf7c2132ea1e65b17ec805047bd6b2842c593493f"}};
    const auto write = [](const fs::path& path, const std::string& text) { std::ofstream(path, std::ios::binary) << text; };
    fs::create_directories(root / L"cuda");
    write(root / files[0].name, std::string(16, 'x'));
    write(root / files[1].name, std::string(32, 'x'));
    const auto settled = [](FolderCheck& one) {
        one.ready();
        for (int i = 0; i < 5000 && one.state() == FolderState::checking; ++i) Sleep(1);
        return one.state();
    };
    std::string seal;
    {
        FolderCheck first(root, files);
        CHECK(settled(first) == FolderState::ready && first.ready());
        seal = first.seal();
    }
    for (const auto& file : files) {
        const auto path = root / file.name;
        const auto date = fs::last_write_time(path);
        write(path, std::string(static_cast<std::size_t>(file.bytes) - 1, 'x') + "y");
        fs::last_write_time(path, date);
        CHECK(fs::file_size(path) == file.bytes && fs::last_write_time(path) == date);
        // Na abertura seguinte, com a conferência guardada: nenhum motor pode sair desta pasta, nem por um instante.
        FolderCheck next(root, files, seal);
        CHECK(!next.ready() && !next.accepted() && !next.lasting());
        CHECK(settled(next) == FolderState::refused && next.flaw() == FolderFlaw::other && !next.accepted());
        write(path, std::string(static_cast<std::size_t>(file.bytes), 'x'));
        fs::last_write_time(path, date);
    }
    FolderCheck last(root, files, seal);
    CHECK(settled(last) == FolderState::ready);
    return 0;
}
