/*
 * module.cpp - see module.h.
 */
#include "core/path_names.h"
#include "core/module.h"
#include "network_thread.h"

#include <string_view>

namespace {

constinit core::module_identity g_module{};

/* `folder` + `\` + `leaf` into `out`, cut to fit. */
void path_in_folder(char (&out)[MAX_PATH], std::string_view folder, std::string_view leaf) {
    std::size_t length = folder.copy(out, MAX_PATH - 1);
    if (length < MAX_PATH - 1) { out[length++] = '\\'; }
    length += leaf.copy(out + length, MAX_PATH - 1 - length);
    out[length] = 0;
}

} // namespace

void core::record_module(HINSTANCE module) {
    g_module.handle = module;
    g_module.load_tick = GetTickCount();
    if (!GetModuleFileNameA(module, g_module.file, MAX_PATH)) { g_module.file[0] = 0; }

    const std::string_view folder = folder_of(g_module.file);
    folder.copy(g_module.folder, folder.size());
    g_module.folder[folder.size()] = 0;

    char game_file[MAX_PATH];
    const DWORD game_length = GetModuleFileNameA(nullptr, game_file, MAX_PATH);
    const std::string_view game_folder = game_length && game_length < MAX_PATH
                                             ? folder_of({game_file, game_length})
                                             : std::string_view();
    game_folder.copy(g_module.game_folder, game_folder.size());
    g_module.game_folder[game_folder.size()] = 0;
    path_in_folder(g_module.ini_path, folder, "nfsu2_ap.ini");
    path_in_folder(g_module.log_path, folder, "nfsu2_ap.log");
}

const core::module_identity &core::module() { return g_module; }

std::string_view core::asi_folder() noexcept { return g_module.folder; }

std::string_view core::game_folder() noexcept { return g_module.game_folder; }
