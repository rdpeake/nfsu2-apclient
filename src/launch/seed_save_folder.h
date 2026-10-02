/*
 * seed_save_folder.h - the seed's save folder, made before the engine starts,
 * and a check of where the engine put its save tree (seed_save_folder.cpp).
 */
#ifndef NFSU2_AP_SEED_SAVE_FOLDER_H
#define NFSU2_AP_SEED_SAVE_FOLDER_H

#include "launch/seed_paths.h"

#include <windows.h>

#include <optional>
#include <string_view>

namespace launch {

/* <save root>\<save_leaf>, with a marker file naming the room's slot; the
 * folder, none when no save root or a path too long. */
std::optional<path_text> prepare_seed_folder(std::string_view save_leaf, std::string_view seed_stem,
                                             std::string_view slot);
/* Logs where the engine put its save tree, once it has; its own thread. */
DWORD WINAPI save_root_report_thread(LPVOID unused);

} // namespace launch

#endif /* NFSU2_AP_SEED_SAVE_FOLDER_H */
