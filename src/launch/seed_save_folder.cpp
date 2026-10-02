/*
 * seed_save_folder.cpp - preparing the seed's save folder, and checking where
 * the engine put its save tree.
 *
 * At boot the engine looks inside its save folder, and if anything is
 * there besides "." and ".." it sets the save device's game::save_device::folder_nonempty
 * byte. That byte has one reader, the PSA movie's message handler, which
 * lets a button press skip the movie only when it is set; otherwise the movie plays to its
 * end. A seed's folder is new and empty until its first profile is saved, so
 * without help the PSA is forced on a seed's first launch and skippable
 * after it.
 *
 * launch::prepare_seed_folder() therefore creates the folder before the engine
 * starts, with one small text file naming its room. Profiles are the
 * folder's subdirectories, and a plain file in the save root is what
 * WidescreenFix's Settings.ini already leaves there. An existing marker is
 * left alone; nothing of the player's is copied in.
 *
 * The save root is WidescreenFix's CustomUserFilesDirectoryInGameDir (from
 * *WidescreenFix*.ini in the game folder or scripts\, relative to the game
 * folder; 0 or absent = not used), else %LOCALAPPDATA%, the engine's
 * SHGetFolderPathA answer. The seed's folder is <root>\<save_leaf>;
 * save_root_report_thread checks it against the engine's resolved root.
 */
#include "launch/seed_save_folder.h"
#include "launch/seed_paths.h"
#include "core/module.h"
#include "core/path_names.h"
#include "core/fixed_text.h"
#include "core/game_memory.h"
#include "core/log.h"
#include "core/unique_handle.h"
#include "lookup/game_addresses.h"
#include "lookup/timing.h"

#include <algorithm>
#include <optional>

namespace launch {

using core::fixed_text;
using core::log;
using core::pointer_ok;
using core::read_u32;

namespace {

constexpr char marker_file_name[] = "Archipelago seed.txt";

/* The folder the marker went into, for save_root_report_thread to compare
 * with the engine's own root. Empty when none was worked out. Written before
 * the report thread starts. */
constinit path_text g_seed_folder;

struct save_root {
    path_text path;
    fixed_text<MAX_PATH> source; /* the ini that named it, or %LOCALAPPDATA% */
};

std::optional<save_root> find_save_root() {
    const std::string_view folder = core::module().game_folder;
    if (folder.empty()) { return std::nullopt; }
    const std::optional<path_text> ini_folders[] = {path_text(folder),
                                                    path_join(folder, "scripts")};
    for (const std::optional<path_text> &where : ini_folders) {
        const std::optional<path_text> pattern =
            where ? path_join(where->view(), "*WidescreenFix*.ini") : std::nullopt;
        if (!pattern) { continue; }
        WIN32_FIND_DATAA found;
        const core::unique_find_handle search(FindFirstFileA(pattern->c_str(), &found));
        if (!search) { continue; }
        do {
            char raw[MAX_PATH];
            if (found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) { continue; }
            const std::optional<path_text> ini = path_join(where->view(), found.cFileName);
            if (!ini) { continue; }
            GetPrivateProfileStringA("MISC", "CustomUserFilesDirectoryInGameDir", "", raw,
                                     sizeof raw, ini->c_str());
            const std::optional<std::string_view> value = widescreenfix_folder_value(raw);
            const std::optional<path_text> named = value ? path_join(folder, *value) : std::nullopt;
            if (named) { return save_root{*named, fixed_text<MAX_PATH>(ini->view())}; }
        } while (FindNextFileA(search.get(), &found));
    }
    char local[MAX_PATH];
    const DWORD local_length = GetEnvironmentVariableA("LOCALAPPDATA", local, sizeof local);
    if (!local_length || local_length >= sizeof local) { return std::nullopt; }
    return save_root{path_text(local), fixed_text<MAX_PATH>("%LOCALAPPDATA%")};
}

/* ---- where did the save tree land? one shot, its own thread ------------ */
bool looks_like_path(unsigned va) {
    for (unsigned i = 0; i < MAX_PATH; i++) {
        if (!core::readable(va + i, 1)) { return false; }
        const unsigned char c = core::peek_u8(va + i);
        if (!c) { return i > 3; }
        if (c < 0x20) { return false; }
    }
    return false;
}

/* The engine's cached save root: the device object at
 * [game::save_device_anchor] holds a handle to the memory-card library's
 * object, which holds the path. */
std::string_view engine_save_root() {
    const unsigned device = core::read_pointer(game::save_device_anchor);
    const unsigned handle = device ? core::read_pointer(device + game::save_device::handle) : 0;
    const unsigned library = handle ? core::read_pointer(handle) : 0;
    const unsigned root = library + game::save_device::root;

    return library && looks_like_path(root) ? std::string_view(core::text_at(root))
                                            : std::string_view();
}

/* Same directory, ignoring case and a trailing backslash. */
bool same_folder(std::string_view a, std::string_view b) {
    if (!a.empty() && a.back() == '\\') { a.remove_suffix(1); }
    if (!b.empty() && b.back() == '\\') { b.remove_suffix(1); }
    return core::equals_ignoring_case(a, b);
}

} // namespace
} // namespace launch

std::optional<launch::path_text> launch::prepare_seed_folder(std::string_view save_leaf,
                                                             std::string_view seed_stem,
                                                             std::string_view slot) {
    g_seed_folder.clear();
    const std::optional<save_root> root = find_save_root();
    if (!root) {
        log("savedir: ! not-prepared why=no-root");
        return std::nullopt;
    }
    const std::optional<path_text> joined_folder = path_join(root->path.view(), save_leaf);
    const std::optional<path_text> joined_marker =
        joined_folder ? path_join(joined_folder->view(), marker_file_name) : std::nullopt;
    if (!joined_marker) {
        log("savedir: ! not-prepared why=too-long root=\"{}\"", root->path);
        return std::nullopt;
    }
    const path_text &seed_folder = *joined_folder;
    const path_text &marker = *joined_marker;
    g_seed_folder = seed_folder;
    log("savedir: root path=\"{}\" from={} folder=\"{}\"", root->path, root->source, seed_folder);
    CreateDirectoryA(root->path.c_str(), nullptr);
    CreateDirectoryA(seed_folder.c_str(), nullptr);

    const core::unique_handle file(CreateFileA(marker.c_str(), GENERIC_WRITE, 0, nullptr,
                                               CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr));
    if (!file) {
        const DWORD error = GetLastError();
        if (error == ERROR_FILE_EXISTS) { log("savedir: marker-kept file=\"{}\"", marker); }
        else {
            log("savedir: ! not-prepared why=create-failed error={} file=\"{}\"", error, marker);
        }
        return seed_folder;
    }
    fixed_text<512> text;
    text.append("NFS Underground 2 career for one Archipelago seed.\r\nSlot: {}\r\nSeed: "
                "{}\r\nSave folder: {}\r\n",
                slot, seed_stem, save_leaf);
    DWORD written = 0;
    const DWORD length = static_cast<DWORD>(text.size());
    if (!WriteFile(file.get(), text.c_str(), length, &written, nullptr) || written != length) {
        log("savedir: ! marker-empty error={} file=\"{}\"", GetLastError(), marker);
    }
    else { log("savedir: marker-written file=\"{}\"", marker); }
    return seed_folder;
}

DWORD WINAPI launch::save_root_report_thread(LPVOID) {
    const unsigned started = GetTickCount();
    for (;;) {
        const std::string_view root = engine_save_root();
        if (!root.empty()) {
            log("savedir: engine-root path=\"{}\"", root);
            if (!g_seed_folder.empty() && !same_folder(root, g_seed_folder.view())) {
                log("savedir: ! root-mismatch engine=\"{}\" marker=\"{}\"", root, g_seed_folder);
            }
            return 0;
        }
        if (GetTickCount() - started > timing::save_root_wait_ms) {
            log("savedir: ! engine-root-unread ms={} anchor=0x{:08X}", timing::save_root_wait_ms,
                game::save_device_anchor);
            return 0;
        }
        Sleep(timing::save_root_poll_ms);
    }
}
