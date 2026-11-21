/*
 * game_addresses.h - every SPEED2.EXE address and constant the client uses.
 *
 * Target: retail SPEED2.EXE, image base 0x400000, no ASLR (SHA-256
 * f9dd86c0...4168a7). Most game addresses and constants are short local
 * aliases of include/nfsu2.h, the reference for the game; its comment there
 * carries the evidence. Two kinds of value are defined here as literals: the
 * trackers' reads the reference does not carry yet, each commented with its
 * evidence address, and the client's own message ids.
 *
 * Every code site the client patches is also verified byte-for-byte before
 * it is written (game_memory.cpp), so a different build is refused, not corrupted.
 */
#ifndef NFSU2_AP_GAME_ADDRESSES_H
#define NFSU2_AP_GAME_ADDRESSES_H

#include <stddef.h>
#include <nfsu2.h>

/* Addresses of the game's own data. */
namespace game {

/* ---- the career ---- */
inline constexpr auto career_race_table = NFSU2_CAREER_RACES;      /* CareerRace** */
inline constexpr auto career_race_count = NFSU2_CAREER_RACE_COUNT; /* int */
inline constexpr auto string_pool = NFSU2_STRING_POOL;
inline constexpr auto player_career = NFSU2_CAREER;
inline constexpr auto current_stage = NFSU2_CURRENT_STAGE;
inline constexpr auto player_cash = NFSU2_PLAYER_CASH; /* Career+0x7134 */
inline constexpr auto offered_race_count = NFSU2_N_OFFERED;
inline constexpr auto offered_races = NFSU2_OFFERED;
inline constexpr auto stage_settings = NFSU2_STAGE_SETTINGS; /* a settings pointer per stage */
inline constexpr auto settings_goal_race = NFSU2_O_SETTINGS_GOALRACE; /* in a stage's settings */
inline constexpr auto staged_race = NFSU2_PROX_STAGE_RACE; /* Career+0x871C staging race */
/* Career+0x8708, read by 0x00499B10 */
inline constexpr auto committed_race = NFSU2_PROX_ACTIVE_RACE;
/* CareerRace*, set on accept; stale while session_kind is 0 */
inline constexpr auto current_race = NFSU2_CAREER + 0x8730u;
/* u8: non-zero = every unlock reader answers "unlocked"; the game never writes it, ExtraOptions
 * does */
inline constexpr auto unlock_all_things = NFSU2_UNLOCK_ALL_THINGS;
/* before Present: `mov eax, ds:[D3D9 device]` */
inline constexpr auto frame_hook_site = NFSU2_SITE_PER_FRAME;
inline constexpr auto d3d9_device = NFSU2_D3D9_DEVICE;

/* ---- performance parts ---- */
inline constexpr auto part_groups = NFSU2_PART_DATA; /* bin34A15 */
inline constexpr auto part_group_count = NFSU2_PART_DATA_COUNT;
inline constexpr auto part_records = NFSU2_PART_PRICE_TABLE; /* bin34A15_C*[68], by catalogue id */
inline constexpr auto car_collection = NFSU2_CAR_COLLECTION;
/* the active garage slot's hash */
inline constexpr auto active_car_slot = NFSU2_CAREER + NFSU2_O_CAREER_ACTIVE_SLOT;
inline constexpr auto frontend_car = NFSU2_MENUCAR_FRONTEND;         /* the frontend car */
inline constexpr auto customize_car_mode = NFSU2_CAR_CUSTOMIZE_MODE; /* u32: 0 shop, 1 garage */
inline constexpr auto game_mode_bits = NFSU2_GAME_MODE_BITS;
inline constexpr auto game_mode_career = NFSU2_GAMEMODE_CAREER;
inline constexpr auto shop_marker = NFSU2_SHOP_PROX_MARKER;
inline constexpr auto shop_record = NFSU2_SHOP_PROX_SHOP;

/* ---- the HUD banner and the menu dialog ---- */
inline constexpr auto marker_processors = NFSU2_MARKERPROC_ARRAY; /* -> C, the HUD owner */
inline constexpr auto language_count = NFSU2_LANG_COUNT;
inline constexpr auto language_strings = NFSU2_LANG_ENTRIES;
inline constexpr auto dialog_suppressed = NFSU2_DLG_SUPPRESS_FLAG; /* u8: non-zero, Show bails */
inline constexpr auto current_dialog = NFSU2_DLG_CURRENT;          /* u32: non-zero, one is up */
inline constexpr auto ui_data = NFSU2_UI_DATA; /* u32: nothing draws without it */

/* ---- frontend data ---- */
inline constexpr auto ui_package_list = NFSU2_FE_PACKAGE_LIST;
inline constexpr auto package_screen_name = NFSU2_PKG_FNG_NAME; /* char* -> the package screen */
inline constexpr auto part_rows_locked = NFSU2_PERF_ROW_LOCKED; /* u8: rows ignore accept */
/* u8: the parts screen is over the package screen */
inline constexpr auto package_browsing_parts = NFSU2_PKG_ROW_LOCKED;

/* ---- the launch gate: operands the engine reads once during init ---- */
inline constexpr auto main_function = NFSU2_FN_MAIN;
inline constexpr auto save_leaf_operand = NFSU2_SAVE_LEAF_PTR; /* char*, read once at 0x004A9C80 */
inline constexpr auto save_leaf_vanilla = NFSU2_STR_SAVE_LEAF; /* its shipped value */
/* imm32: "GLOBAL\GLOBALB.LZC" */
inline constexpr auto globalb_lzc_operand = NFSU2_SITE_GLOBALB_LZC_IMM;
inline constexpr auto globalb_lzc_vanilla = NFSU2_STR_GLOBALB_LZC; /* its shipped value */
/* imm32: "GLOBAL\GLOBALB.BUN" */
inline constexpr auto globalb_bun_operand = NFSU2_SITE_GLOBALB_BUN_IMM;
inline constexpr auto globalb_bun_vanilla = NFSU2_STR_GLOBALB_BUN; /* its shipped value */
/* the longest bundle path the loader's strncpy keeps, excluding the NUL */
inline constexpr auto globalb_path_max = NFSU2_N_GLOBALB_PATH_MAX - 1;
/* -> [+0x5C] -> [+0] -> +0x174 */
inline constexpr auto save_device_anchor = NFSU2_SAVE_DEVICE_ANCHOR;
/* u32 WM_ACTIVATEAPP wParam; 0 parks the pump in GetMessageA */
inline constexpr auto app_active = NFSU2_APP_ACTIVE;

/* ---- the trackers' reads ---- */
inline constexpr auto showcases = NFSU2_SHOWCASE_RECORDS; /* the DVD and magazine-cover rows */
inline constexpr auto showcase_count = NFSU2_SHOWCASE_RECORD_COUNT;
inline constexpr auto gameflow_state = NFSU2_GAMEFLOW_STATE;
inline constexpr auto gameflow_front_end = NFSU2_GFSTATE_IN_FRONTEND;
inline constexpr auto gameflow_world = NFSU2_GFSTATE_RACING; /* driving: free roam or a race */
/* 0 free roam, 1 race, 3 lap knockout, 7 outrun, 8 dyno run */
inline constexpr auto session_kind = NFSU2_RACE_TYPE;
inline constexpr int session_outrun = 7;
inline constexpr int session_dyno = 8;
inline constexpr unsigned race_object = 0x00890118u; /* Race*, while a race session is loaded */
inline constexpr unsigned drift_race = 0x0089E7D9u;  /* u8: the session is a drift race */
/* the drift standings: 0x20-byte rows in a list under this head
 * (DriftManager::BuildLeaderBoard 0x0056D850) */
inline constexpr unsigned drift_standings = 0x00864630u;
inline constexpr int drift_standings_max = 8;
/* the career race's legs, one per route (race+0x7E), filled by 0x00532EA0; world::leg_stride
 * each */
inline constexpr unsigned race_legs = 0x0085BAB8u;
inline constexpr int race_legs_max = 4;
inline constexpr unsigned current_leg = 0x0085EF48u; /* -> the leg being raced */
inline constexpr unsigned leg_count = 0x0085EF4Cu;   /* int */

} // namespace game

/* CareerRace: the fields the client touches. */
namespace game::career_race {
inline constexpr auto stride = NFSU2_CAREER_RACE_STRIDE;
/* u16, into the string pool */
inline constexpr auto name = offsetof(nfsu2_career_race, nameStrOffs);
inline constexpr auto hash = offsetof(nfsu2_career_race, hash);
inline constexpr auto is_suv = offsetof(nfsu2_career_race, isSuvRace);
inline constexpr auto marker_hash = offsetof(nfsu2_career_race, markerHash);
inline constexpr auto reward_type = offsetof(nfsu2_career_race, raceRewardType);
inline constexpr auto tier = offsetof(nfsu2_career_race, stageIndex);
inline constexpr auto is_hidden = offsetof(nfsu2_career_race, isHidden);

} // namespace game::career_race

/* The progression log in the Career: a count, then 8-byte entries of a race
 * hash and its status. */
namespace game::progression {
inline constexpr auto count = NFSU2_O_CAREER_LOGCOUNT;
inline constexpr auto entries = NFSU2_O_CAREER_LOG;
inline constexpr auto stride = sizeof(nfsu2_log_entry);
inline constexpr auto status = offsetof(nfsu2_log_entry, finished); /* career::race_status */
inline constexpr auto capacity = NFSU2_N_LOG_MAX;

} // namespace game::progression

/* The offer rebuild's gates in the Career (career::rebuild_blocked). */
namespace game::dday {
inline constexpr auto gate1 = NFSU2_O_DD_GATE1;     /* stage 0: must be NONZERO */
inline constexpr auto pending = NFSU2_O_DD_PENDING; /* any stage: must be zero */
inline constexpr auto race = NFSU2_O_DD_RACEPTR;    /* stage 0: != DDAY_EVENT_B */
inline constexpr auto gate2 = NFSU2_O_DD_GATE2;     /* stage 0: must be zero */

} // namespace game::dday

/* CareerStage, eight inline in the Career. */
namespace game::career_stage {
inline constexpr auto in_career = NFSU2_O_CAREER_STAGES;
inline constexpr auto size = sizeof(nfsu2_career_stage);
inline constexpr auto regular_wins = offsetof(nfsu2_career_stage, regularWins);
inline constexpr auto sponsor_wins = offsetof(nfsu2_career_stage, sponsorWins);
inline constexpr auto url_wins = offsetof(nfsu2_career_stage, urlWins);
/* 35 */
inline constexpr auto regular_win_slots =
    sizeof(nfsu2_career_stage::regularWins) / sizeof(nfsu2_u32);
/* 4 */
inline constexpr auto sponsor_win_slots =
    sizeof(nfsu2_career_stage::sponsorWins) / sizeof(nfsu2_u32);
/* 10 */
inline constexpr auto url_win_slots = sizeof(nfsu2_career_stage::urlWins) / sizeof(nfsu2_u32);
/* -> the sponsor record */
inline constexpr auto signed_sponsor = offsetof(nfsu2_career_stage, signedSponsor);

} // namespace game::career_stage

/* The car collection and its career car records. */
namespace game::car {
inline constexpr auto records = NFSU2_O_CARCOLL_CARS; /* in the collection */
inline constexpr auto count = NFSU2_O_CARCOLL_COUNT;  /* in the collection */
inline constexpr auto stride = NFSU2_CARECAR_STRIDE;
inline constexpr auto owned = NFSU2_O_CARECAR_OWNED;         /* u32[4] owned mask */
inline constexpr auto installed = NFSU2_O_CARECAR_INSTALLED; /* u8[68], 1 = fitted */
inline constexpr auto has_car = NFSU2_O_CARECAR_HASBOUGHT;   /* u8, 1 = slot occupied */
inline constexpr auto slot_hash = NFSU2_O_CARECAR_SLOTHASH;  /* cshash CAREER_SLOT_n */
inline constexpr auto name = NFSU2_O_CARECAR_CARNAME;        /* the car's name hash */
/* 128; the game's own writer has no bound */
inline constexpr auto owned_bits = NFSU2_N_CARPARTS_OWNED_BITS;

} // namespace game::car

/* The car types, CarTypeInfo[46]. */
namespace game::car_type {
inline constexpr auto table = NFSU2_CARTYPE_ARRAY_PTR; /* -> the first */
inline constexpr auto count = NFSU2_N_CAR_TYPES;
inline constexpr auto stride = NFSU2_CAR_TYPE_STRIDE;
inline constexpr auto name_hash = NFSU2_O_CARTYPE_NAMEHASH; /* == a career car's name hash */
/* u8: non-zero = an SUV; the SUV-race admission reads it (0x005037F0) */
inline constexpr unsigned is_suv = 0x88Au;

} // namespace game::car_type

/* The frontend car instance and its parts block. */
namespace game::frontend {
inline constexpr auto instance = NFSU2_O_MENUCAR_10; /* its +0x00 carTypeIndex is -1 with no car */
inline constexpr auto parts = NFSU2_O_MENUCAR_PARTS; /* == +0x10 + 0x2E0 */
inline constexpr auto installed_in_parts = NFSU2_O_PARTS_INSTALLED;
inline constexpr auto parts_size = NFSU2_SIZEOF_CAR_PARTS;

} // namespace game::frontend

/* bin34A15: the part groups and their member records. */
namespace game::part_group {
inline constexpr auto stride = sizeof(nfsu2_part_group);
inline constexpr auto category = offsetof(nfsu2_part_group, category);
inline constexpr auto level = offsetof(nfsu2_part_group, level);
inline constexpr auto member_count = offsetof(nfsu2_part_group, memberCount);
inline constexpr auto members = offsetof(nfsu2_part_group, members);
inline constexpr auto max_members = NFSU2_PART_DATA_SUBS;

} // namespace game::part_group

/* bin34A15_C: one part. */
namespace game::part_record {
inline constexpr auto size = sizeof(nfsu2_part_record);
inline constexpr auto catalogue_id = offsetof(nfsu2_part_record, catalogueIndex);
inline constexpr auto name_hash = offsetof(nfsu2_part_record, nameHash);
inline constexpr auto price = offsetof(nfsu2_part_record, price);
/* s32[5], -1 terminated: the parts this part uninstalls */
inline constexpr auto conflicts = offsetof(nfsu2_part_record, conflicts);
inline constexpr auto conflict_count = NFSU2_N_PART_CONFLICTS;

} // namespace game::part_record

/* C (marker_processors[0]), the HUD owner, and what hangs off it. */
namespace game::marker_processor {
inline constexpr unsigned car = 0x04u;                       /* C+0x04 the player's car */
inline constexpr auto hud = NFSU2_O_MARKERPROC_HUD;          /* C+0x9A4 the HUD manager */
inline constexpr auto last_marker = NFSU2_O_MARKERPROC_LAST; /* C+0x9AC lastMarker */
/* C+0x9B0 the neighbourhood marker the car is in; career free roam (0x005EB040) */
inline constexpr unsigned neighbourhood = 0x9B0u;
inline constexpr auto message = NFSU2_O_MARKERPROC_MESSAGE; /* C+0x9B8 lang hash to show */
inline constexpr auto region_message_in_hud = NFSU2_O_HUD_REGION_MSG; /* HUD+0x74 the widget */
inline constexpr auto marker_hash = offsetof(nfsu2_marker, hash);     /* in a marker */

} // namespace game::marker_processor

/* The HUD banner's region-message widget. It draws only while the two
 * u64 share a bit. */
namespace game::region_message {
inline constexpr auto latch = NFSU2_O_REGION_MSG_LATCH; /* widget+0x24 last hash shown */
inline constexpr auto draw_mask = NFSU2_O_REGION_MSG_DRAW_MASK;
inline constexpr auto draw_flags = NFSU2_O_REGION_MSG_DRAW_FLAGS;

} // namespace game::region_message

/* The engine's save device: [save_device_anchor] holds a handle to the
 * memory-card library's object, which holds the path. */
namespace game::save_device {
inline constexpr auto handle = NFSU2_O_SAVE_DEVICE_SLOT;
inline constexpr auto root = NFSU2_O_SAVE_DEVICE_ROOT; /* char[0x104] */
/* u8: the PSA movie may be skipped */
inline constexpr auto folder_nonempty = NFSU2_O_SAVE_DEVICE_NONEMPTY;

} // namespace game::save_device

/* The game's functions the client calls or replaces. */
namespace game::fn {
inline constexpr auto career_refresh = NFSU2_FN_CAREER_REFRESH;
inline constexpr auto drop_icon_cache = NFSU2_FN_DROP_ICON_CACHE;
/* float fastcall(Career *): the active career car's visual star rating, 0..10; the showcase
 * offer 0x005331C0 and Career::OnShowcaseDone 0x00541210 call it */
inline constexpr unsigned visual_rating = 0x00528410u;
inline constexpr auto buy_part = NFSU2_FN_BUY_PART;                  /* one part: charge + own */
inline constexpr auto buy_package = NFSU2_FN_BUY_PACKAGE;            /* thiscall(self, group) */
inline constexpr auto install_part = NFSU2_FN_INSTALL_ONE;           /* installs one part */
inline constexpr auto install_group = NFSU2_FN_INSTALL_GROUP;        /* installs a whole group */
inline constexpr auto set_part_owned = NFSU2_FN_SET_PERF_PART_OWNED; /* the owned-bit writer */
inline constexpr auto part_available = NFSU2_FN_PART_AVAILABLE;      /* cdecl(mask, idx, player) */
inline constexpr auto group_available = NFSU2_FN_PERF_PART_AVAIL_B;  /* cdecl(mask, cat, level) */
inline constexpr auto vehicle_refresh = NFSU2_FN_VEH_REFRESH;        /* thiscall(this,a,b,c) */
inline constexpr auto buttonless_dialog = NFSU2_FN_DLG_BUTTONLESS; /* cdecl(parent,tmpl,fmt,va*) */
inline constexpr auto dismiss_dialog = NFSU2_FN_DLG_DISMISS;       /* cdecl(int id) */
inline constexpr auto part_row_action = NFSU2_FN_PERF_ROW_ACTION;  /* thiscall(row,fng,msg) */
inline constexpr auto part_row_paint = NFSU2_FN_PERF_ROW_PAINT;    /* thiscall(row) */
inline constexpr auto part_row_grey = NFSU2_FN_PERF_ROW_GREY;      /* thiscall(row) */
/* thiscall(row,fng,msg,a,b,c) */
inline constexpr auto package_row_action = NFSU2_FN_PKG_ROW_ACTION;
inline constexpr auto package_member_paint = NFSU2_FN_PKG_MEMBER_PAINT; /* thiscall(row) */
inline constexpr auto buy_screen_message = NFSU2_FN_BUYSCREEN_MSG;     /* thiscall(scr,msg,a,b,c) */
inline constexpr auto package_screen_message = NFSU2_FN_PKGSCREEN_MSG; /* thiscall(scr,msg,a,b,c) */
inline constexpr auto package_screen_update = NFSU2_FN_PKGSCREEN_UPDATE; /* thiscall(scr) */
inline constexpr auto language_dialog = NFSU2_FN_DLG_LANG_1BTN; /* cdecl(parent,tmpl,hash) */
inline constexpr auto text_dialog = NFSU2_FN_DLG_TEXT_1BTN;     /* cdecl(parent,tmpl,fmt,argp) */
/* cdecl(parent, tmpl, lBtn, rBtn, lMsg, rMsg, esc, char, int, fmt, argp) */
inline constexpr auto two_button_text_dialog = NFSU2_FN_DLG_TEXT_2BTN;
inline constexpr auto set_animation_by_hash = NFSU2_FN_SET_ANIM_H_NAME; /* cdecl(fng,hash,name,1) */
inline constexpr auto set_animation = NFSU2_FN_SET_ANIM_BY_NAME;        /* cdecl(obj,name,1) */
inline constexpr auto set_label_language = NFSU2_FN_SET_LABEL_LANG;     /* cdecl(label,hash) */
/* cdecl(fng,hash,fmt,arg) */
inline constexpr auto set_label_format_by_hash = NFSU2_FN_SET_LABEL_FMT_H;
/* cdecl(label, fmt, arg). Copies the text at once: 0x00537B30 formats it into its scratch buffer,
 * then into the label, so `fmt` may be on the stack. */
inline constexpr auto set_label_format = NFSU2_FN_SET_LABEL_FMT_SHOW;
inline constexpr auto dim_buy_screen = NFSU2_FN_DIM_BUY;         /* void(void) */
inline constexpr auto dim_package_screen = NFSU2_FN_DIM_PKG;     /* void(void) */
inline constexpr auto undim_buy_screen = NFSU2_FN_UNDIM_BUY;     /* void(void) */
inline constexpr auto undim_package_screen = NFSU2_FN_UNDIM_PKG; /* void(void) */
/* thiscall(ui_package_list, pkgName) */
inline constexpr auto package_to_top = NFSU2_FN_FE_PACKAGE_TO_TOP;
inline constexpr auto find_package = NFSU2_FN_FE_FIND_PACKAGE; /* cdecl(pkgName) -> entry */
/* thiscall(package screen + package_scroller) */
inline constexpr auto rows_recolor = NFSU2_FN_ROWS_RECOLOR;
inline constexpr auto package_repaint = NFSU2_FN_PKG_REPAINT;    /* thiscall(entry) */
inline constexpr auto package_action_tail = NFSU2_FN_PKG_TAIL;   /* thiscall(package object or 0) */
inline constexpr auto language_string = NFSU2_FN_LANG_STRING;    /* cdecl(hash) -> char* */
inline constexpr auto list_refresh = NFSU2_FN_PKGSCREEN_REFRESH; /* thiscall(screen) */
inline constexpr auto rows_repaint = NFSU2_FN_ROWS_REPAINT;      /* thiscall(screen) */

} // namespace game::fn

/* .rdata vtable slots the shop layer takes over; each must hold its fn:: twin. */
namespace game::vtable {
inline constexpr auto part_row_action = NFSU2_VT_PART_ROW_ACTION;
inline constexpr auto part_row_paint = NFSU2_VT_PART_ROW_PAINT;
inline constexpr auto part_row_grey = NFSU2_VT_PART_ROW_GREY;
inline constexpr auto package_row_action = NFSU2_VT_PKG_ROW_ACTION;
inline constexpr auto package_member_paint = NFSU2_VT_PKG_MEMBER_PAINT;
inline constexpr auto buy_screen_message = NFSU2_VT_BUYSCREEN_MSG;
inline constexpr auto package_screen_message = NFSU2_VT_PKGSCREEN_MSG;
inline constexpr auto package_screen_update = NFSU2_VT_PKGSCREEN_UPDATE;

} // namespace game::vtable

/* Strings in the exe the shop passes to the frontend. */
namespace game::text {
inline constexpr auto empty = NFSU2_STR_EMPTY;
inline constexpr auto dialog_small = NFSU2_STR_DLG_SMALL;
inline constexpr auto money_format = NFSU2_STR_MONEY_FMT; /* "%$d": 1500 -> "1,500" */
inline constexpr auto unhighlight = NFSU2_STR_UNHIGHLIGHT;
inline constexpr auto purchased = NFSU2_STR_PURCHASED;
inline constexpr auto dim = NFSU2_STR_DIM;
inline constexpr auto dim2 = NFSU2_STR_DIM2;
inline constexpr auto undim = NFSU2_STR_UNDIM;
inline constexpr auto undim2 = NFSU2_STR_UNDIM2;

} // namespace game::text

/* The shop's option rows and screens. */
namespace game::shop_screen {
inline constexpr auto option_record = offsetof(nfsu2_perf_part_option, record);
inline constexpr auto option_name_label = offsetof(nfsu2_perf_part_option, nameLabel);
inline constexpr auto option_data_label = offsetof(nfsu2_perf_part_option, dataLabel);
/* may be 0 */
inline constexpr auto option_backing = offsetof(nfsu2_perf_part_option, backingElement);
inline constexpr auto package_option_kind = offsetof(nfsu2_perf_package_option, kind);
inline constexpr auto package_option_locked = offsetof(nfsu2_perf_package_option, locked);
/* only on a package */
inline constexpr auto package_option_group = offsetof(nfsu2_perf_package_option, group);
inline constexpr auto option_is_package = NFSU2_PERF_OPTION_PACKAGE;
inline constexpr auto fng_name = NFSU2_O_FNGOBJECT_NAME;
inline constexpr auto buy_selected = NFSU2_O_BUYPARTS_SELECTED;
inline constexpr auto buy_empty = NFSU2_O_BUYPARTS_EMPTY;
inline constexpr auto package_scroller = NFSU2_O_PKGSCREEN_SCROLLER;
inline constexpr auto package_selected = NFSU2_O_PKGSCREEN_SELECTED;
inline constexpr auto package_accept_held = NFSU2_O_PKGSCREEN_ACCEPT_HELD;
/* in a UI package entry */
inline constexpr auto package_screen = offsetof(nfsu2_fe_package, fngObject);
inline constexpr auto shop_hash = offsetof(nfsu2_career_shop, hash); /* in a shop record */

} // namespace game::shop_screen

/* Hashes the client compares or shows. */
namespace game::hash {
inline constexpr auto dday_event_a = NFSU2_HASH_DDAY_EVENT_A;
inline constexpr auto dday_event_b = NFSU2_HASH_DDAY_EVENT_B;
inline constexpr auto string_error = NFSU2_LABEL_STRING_ERROR; /* DEFAULT_STRING_ERROR */
inline constexpr auto animation_root = NFSU2_HASH_FNG_ROOT;
inline constexpr auto cash_label = NFSU2_HASH_CASH_LABEL;
inline constexpr auto not_enough_money = NFSU2_LABEL_NOT_ENOUGH_MONEY;
inline constexpr auto package_price = NFSU2_HASH_PKG_PRICE;
inline constexpr auto package_savings = NFSU2_HASH_PKG_SAVINGS;
inline constexpr auto discount_not_applicable = NFSU2_LABEL_DISCOUNT_NA;
inline constexpr auto shop_megalow = NFSU2_HASH_SHOP_CC_MEGALOW; /* 20% package discount */
inline constexpr auto yes = NFSU2_LABEL_YES;                     /* a two-button dialog's label */
inline constexpr auto no = NFSU2_LABEL_NO;

} // namespace game::hash

/* Frontend message ids. The client's own occur nowhere in SPEED2.EXE as a
 * dword or an immediate, so the shipped handlers fall through on them. */
namespace game::message {
inline constexpr auto accept = NFSU2_MSG_UI_ACCEPT;
inline constexpr auto cancel = NFSU2_MSG_UI_CANCEL;
inline constexpr unsigned ap_buy = 0x41505842u;         /* "APXB" */
inline constexpr unsigned ap_buy_package = 0x41505850u; /* "APXP" */

} // namespace game::message

/* The trackers' reads of the world: sponsors, showcases, the car, the race. */
namespace game::world {
inline constexpr auto sponsor_hash = offsetof(nfsu2_career_sponsor, hash); /* in a sponsor record */
inline constexpr auto showcase_stride = sizeof(nfsu2_showcase_record);
/* the progression log's key */
inline constexpr auto showcase_hash = offsetof(nfsu2_showcase_record, hash);
/* = the stage settings' +0x00 */
inline constexpr auto showcase_stage = offsetof(nfsu2_showcase_record, stageIndex);
inline constexpr auto showcase_kind = offsetof(nfsu2_showcase_record, kind);
/* gates its stage (0x00513490) */
inline constexpr auto showcase_required = offsetof(nfsu2_showcase_record, required);
inline constexpr int showcase_cover = 3;        /* kind: a magazine cover; gates nothing */
inline constexpr unsigned car_position = 0x60u; /* float x, y, z in world units */
inline constexpr unsigned car_heading = 0x40Cu; /* u16, 65536 per turn */
/* float, m/s (x 2.237 for the 0-60 stat, 0x005F7410) */
inline constexpr unsigned car_speed = 0x42Cu;
inline constexpr unsigned car_racer = 0x1Cu;  /* -> the car's racer record (0x006076D0) */
inline constexpr unsigned race_state = 0x00u; /* race_running once the race runs */
inline constexpr int race_running = 4;
inline constexpr unsigned race_racers = 0x24u;    /* int, racers in the race */
inline constexpr unsigned race_laps = 0xBE8u;     /* int, laps to finish */
inline constexpr unsigned race_lap_line = 0xBF7u; /* s8, the split line that counts a lap */
/* s16, line + 5 * lap; only grows, reset at the green light (0x005F7C30) */
inline constexpr unsigned racer_highest_split = 0x06u;
inline constexpr unsigned racer_place = 0x0Au;        /* s8, running place, 1-based */
inline constexpr unsigned racer_finish_place = 0x0Cu; /* s8, 0 until the racer finishes */
inline constexpr unsigned racer_split_times = 0x44u;  /* s32[line], 4 kHz ticks from the start */
inline constexpr unsigned racer_lap_times = 0x94u;    /* s32[lap], 4 kHz ticks */
inline constexpr unsigned racer_drift = 0x1D4u;       /* -> -> the drift score */
inline constexpr unsigned drift_points = 0x2Cu;       /* float, the banked total */
inline constexpr unsigned racer_finish_time = 0x198u; /* s32, 4 kHz ticks */
/* u16, racer_status; the outrun's win test reads it at 0x005F84C9 */
inline constexpr unsigned racer_finish_status = 0x10u;
inline constexpr unsigned standing_next = 0x00u;   /* -> the next row; the head ends the list */
inline constexpr unsigned standing_points = 0x10u; /* float */
inline constexpr unsigned leg_stride = 0xD24u;

} // namespace game::world

/* The racer finish statuses NFSU2 writes: the game's RACING_CAR_* names
 * (0x007A57A8..0x007A58E8). */
namespace game::racer_status {
inline constexpr int not_finished = 0;
inline constexpr int normal_completion = 1;
inline constexpr int knocked_out = 3;
inline constexpr int get_away_won = 6; /* the outrun's win */
inline constexpr int get_away_lost = 7;
inline constexpr int drag_blown_engine = 8;
inline constexpr int drag_totalled = 9;
inline constexpr int timeup = 11;
inline constexpr int online_disconnect = 12;
inline constexpr int count = 13;

} // namespace game::racer_status

namespace game {

/* The address of member `member` of the group at `group`. */
constexpr unsigned part_group_member(unsigned group, unsigned member) {
    return group + part_group::members + member * part_record::size;
}

/* The record and stage layout the client was written against. */
static_assert(career_race::hash == 0x08);
static_assert(career_race::is_suv == 0x0D);
static_assert(career_race::marker_hash == 0x28);
static_assert(career_race::reward_type == 0x34);
static_assert(career_race::tier == 0x37);
static_assert(career_race::is_hidden == 0x7F);
static_assert(career_stage::size == 0x104);
static_assert(career_stage::sponsor_wins == 0x8C);
static_assert(career_stage::url_wins == 0x9C);
static_assert(progression::stride == 8 && progression::status == 6);
static_assert(frontend::parts == frontend::instance + 0x2E0);

} // namespace game

#endif /* NFSU2_AP_GAME_ADDRESSES_H */
