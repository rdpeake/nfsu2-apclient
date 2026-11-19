/*
 * perf_shop_screens.cpp - the performance shop's rows, dialogs and purchases.
 *
 * The shop's DECISIONS, not its transactions: the vtable slots
 * perf_shop_hooks.cpp repoints call these, and each falls through to the
 * shipped function unless this is a career shop (parts::ap_governs_this_shop) and the
 * row is a governed part. A governed row's confirm posts game::message::ap_buy, which
 * the shipped handler ignores, so the vanilla purchase message (NFSU2_MSG_PERF_BUY)
 * and its buy, install, brand picker and package buy cannot be reached. The
 * purchase charges the shipped price, sends the check, and grants nothing.
 *
 * Text the game draws: the FE renderer treats '$' as an icon-token opener
 * that swallows the rest of its line, and dialog text is used as a printf
 * format twice (NFSU2_FN_DLG_TEXT_2BTN, then its label setter). So money goes
 * through the game's own "%$d" (where '$' is the grouping flag: 1500 ->
 * "1,500") as the one placeholder, and every name goes through core's
 * drawable-text rule (fixed_text::append_drawable).
 */
#include "parts/perf_shop_screens.h"
#include "parts/perf_shop.h"
#include "career/unlock_file.h"
#include "lookup/archipelago_ids.h"
#include "launch/connection.h"
#include "core/fixed_text.h"
#include "core/game_memory.h"
#include "core/log.h"
#include "lookup/game_addresses.h"

#include <array>

namespace parts {

using core::address_of;
using core::fixed_text;
using core::game_function;
using core::log;
using core::peek_u32;
using core::peek_u8;
using core::poke_u32;
using core::readable;
namespace fn = game::fn;
namespace hash = game::hash;
namespace message = game::message;
namespace part_group = game::part_group;
namespace part_record = game::part_record;
namespace shop_screen = game::shop_screen;
namespace text = game::text;
namespace vtable = game::vtable;

namespace {

/* The game's frontend functions, typed. */
using void_function = void __cdecl();
using language_dialog = void __cdecl(unsigned parent, unsigned layout, unsigned hash);
using text_dialog = void __cdecl(unsigned parent, unsigned layout, const char *format,
                                 void *arguments);
using two_button_text_dialog = void __cdecl(unsigned parent, unsigned layout, unsigned left_button,
                                            unsigned right_button, unsigned left_message,
                                            unsigned right_message, unsigned escape_message,
                                            int f32c, int f31c, const char *format,
                                            void *arguments);
using this_with_one = unsigned __attribute__((fastcall)) (unsigned self, unsigned edx, unsigned a);
using this_only = void __attribute__((fastcall)) (unsigned self);
using find_package = unsigned __cdecl(unsigned name);
using animation_by_hash = void __cdecl(unsigned fng, unsigned hash, unsigned name, int one);
using animation = void __cdecl(unsigned object, unsigned name, int one);
using label_language = void __cdecl(unsigned label, unsigned hash);
using label_format = void __cdecl(unsigned label, unsigned format, int argument);
using label_format_by_hash = void __cdecl(unsigned fng, unsigned hash, unsigned format,
                                          int argument);
using language_string = const char *__cdecl(unsigned hash);

/* The replaced vtable entries' shapes. */
using option_action = void
    __attribute__((fastcall)) (unsigned option, unsigned edx, unsigned fng, unsigned message);
using option_function = void __attribute__((fastcall)) (unsigned option);
using screen_function = void __attribute__((fastcall)) (unsigned screen);
using package_action = void
    __attribute__((fastcall)) (unsigned option, unsigned edx, unsigned fng, unsigned message,
                               unsigned a, unsigned b, unsigned c);
using screen_message = void
    __attribute__((fastcall)) (unsigned screen, unsigned edx, unsigned message, unsigned a,
                               unsigned b, unsigned c);

void dim_or_undim(unsigned function) { game_function<void_function>(function)(); }
void animate_fng(unsigned fng, unsigned name) {
    game_function<animation_by_hash>(fn::set_animation_by_hash)(fng, hash::animation_root, name, 1);
}
void animate(unsigned object, unsigned name) {
    game_function<animation>(fn::set_animation)(object, name, 1);
}
void set_label(unsigned label, unsigned format, int argument) {
    game_function<label_format>(fn::set_label_format)(label, format, argument);
}
void set_fng_label(unsigned fng, unsigned hash, unsigned format, int argument) {
    game_function<label_format_by_hash>(fn::set_label_format_by_hash)(fng, hash, format, argument);
}
void call_on(unsigned function, unsigned self) { game_function<this_only>(function)(self); }

/* The shipped functions the replacements fall through to. */
struct shipped_functions {
    option_action *part_row_action = nullptr;
    option_function *part_row_paint = nullptr;
    option_function *part_row_grey = nullptr;
    option_function *package_member_paint = nullptr;
    package_action *package_row_action = nullptr;
    screen_message *buy_screen_message = nullptr;
    screen_message *package_screen_message = nullptr;
    screen_function *package_screen_update = nullptr;
};
constinit shipped_functions g_shipped;

constexpr char bought_text[] = "Already purchased.";
constexpr char purchased_label[] = "Purchased";
constexpr char unkeyed_text[] =
    "Archipelago can't tell which garage slot this car is in, so nothing was charged.";

/* The confirms are modal, so what they are about is remembered between the
 * row's action and our message arriving. The game holds pointers to the
 * prices and the package text while the dialog is up, and to the refund
 * text while its dialog is. */
struct pending_purchase {
    int part = -1; /* -1 = none */
    int slot = -1;
    int dialog_price = 0;
    fixed_text<80> part_text;   /* what the confirm named */
    unsigned package_group = 0; /* 0 = none */
    int package_price = 0;
    int package_slot = 0;
    int package_dialog_price = 0;
    fixed_text<512> package_text;
    fixed_text<96> refund_text;
};
constinit pending_purchase g_pending;

/* At most `kept` characters of `text`, as the game's text path draws them. */
template <std::size_t Bytes>
void append_drawable(fixed_text<Bytes> &out, std::string_view text, int kept) {
    out.append_drawable(text, kept > 0 ? static_cast<std::size_t>(kept) : 0);
}

/* The part's own name, off the record's label hash, cut at `kept`. The
 * game's strings are filtered too: they are about to be used as a format. */
template <std::size_t Bytes> fixed_text<Bytes> part_name(unsigned record, int kept) {
    const char *name = record ? game_function<language_string>(fn::language_string)(
                                    peek_u32(record + part_record::name_hash))
                              : nullptr;
    fixed_text<Bytes> out;
    append_drawable(out, name ? name : "this part", kept);
    return out;
}

/* What the check holds, from the .APUNLOCK label section: "<item>" for this
 * slot's own item, "<item> (<player>)" for another's; at most `kept`
 * characters, the player kept whole and the item cut with "...". Keyed on the
 * location offset the check is sent under. */
template <std::size_t Bytes>
std::optional<fixed_text<Bytes>> label_text(unsigned part, int slot, int kept) {
    const bool labelled = career::loaded_unlock_file().label_count && governed(part);
    const std::optional<long long> offset = labelled ? check_offset(part, slot) : std::nullopt;
    const career::unlock_file::shop_label *label =
        offset ? career::loaded_unlock_file().find_label(static_cast<unsigned>(*offset)) : nullptr;
    if (!label) { return std::nullopt; }

    fixed_text<Bytes> out;
    const int item_length = static_cast<int>(label->item.size());
    int player_length = static_cast<int>(label->player.size());
    int room = kept - (player_length ? player_length + 3 : 0);
    if (room < 10) { /* no room: drop the player */
        player_length = 0;
        room = kept;
    }
    if (item_length > room) {
        append_drawable(out, label->item.view(), room - 3);
        out.append("...");
    }
    else { append_drawable(out, label->item.view(), item_length); }
    if (player_length) {
        out.append(" (");
        append_drawable(out, label->player.view(), player_length);
        out.append(")");
    }
    counters().labelled++;
    return out;
}

/* The shared epilogue of NFSU2_FN_PERF_ROW_ACTION, after a dialog. */
void row_action_tail(unsigned fng) {
    const unsigned fe_package = game_function<this_with_one>(fn::package_to_top)(
        game::ui_package_list, 0, peek_u32(game::package_screen_name));
    const unsigned package_screen =
        fe_package ? peek_u32(fe_package + shop_screen::package_screen) : 0;
    if (package_screen) {
        call_on(fn::rows_recolor, package_screen + shop_screen::package_scroller);
    }
    animate_fng(fng, text::dim);
    animate_fng(peek_u32(game::package_screen_name), text::dim2);
}

/* A one-button raw-text dialog. The text is the format and carries no '%';
 * the argument pointer is to a zero dword it never reads. */
void show_text_dialog(unsigned fng, const char *text) {
    static unsigned zero;
    game_function<text_dialog>(fn::text_dialog)(fng, text::empty, text, &zero);
}

/* ShowDialog keeps one global dialog and refuses a second, and our action
 * dims the screen before showing - so with a dialog already up the action
 * does nothing. This also makes a second invocation in one press harmless. */
bool dialog_busy() { return peek_u32(game::current_dialog) != 0; }

int player_cash() { return static_cast<int>(peek_u32(game::player_cash)); }

/* A part option's record and its view; vanilla outside a career shop or for
 * an option with no record. */
struct option_part {
    unsigned record = 0;
    unsigned part = 0;
    part_in_shop in_shop;
};
option_part view_option(unsigned option) {
    option_part found;
    found.record = ap_governs_this_shop() ? peek_u32(option + shop_screen::option_record) : 0;
    if (!found.record) { return found; }
    found.part = peek_u32(found.record + part_record::catalogue_id);
    found.in_shop = shop_view(found.part);
    return found;
}

/* The refusals a part row and a package share: bought, unkeyed, short of
 * cash. True when one was shown; `log_tag` names the part or package in the log. */
bool show_refusal(unsigned fng, part_view view, int price, std::string_view log_tag) {
    if (view == part_view::bought) {
        counters().refused_bought++;
        show_text_dialog(fng, bought_text);
        log("perf: ! refused {} why=bought", log_tag);
        return true;
    }
    if (view == part_view::unkeyed) {
        counters().unkeyed++;
        show_text_dialog(fng, unkeyed_text);
        log("perf: ! refused {} why=unkeyed slot_hash=0x{:08X}", log_tag,
            peek_u32(game::active_car_slot));
        return true;
    }
    if (player_cash() < price) {
        counters().refused_cash++;
        game_function<language_dialog>(fn::language_dialog)(fng, text::dialog_small,
                                                            hash::not_enough_money);
        log("perf: ! refused {} why=cash price={} cash={}", log_tag, price, player_cash());
        return true;
    }
    return false;
}

/* The shipped buy's charge alone: cash less the price, clamped at 0. */
void charge(int price) {
    const int cash_after = player_cash() - price;
    poke_u32(game::player_cash, static_cast<unsigned>(cash_after < 0 ? 0 : cash_after));
}

/* A purchase is its check: one that cannot be sent gives the cash back. */
void refund(int cash_before) { poke_u32(game::player_cash, static_cast<unsigned>(cash_before)); }

/* ---- part row: the action ----------------------------------------------- */
__attribute__((force_align_arg_pointer)) void __attribute__((fastcall))
part_row_action(unsigned option, unsigned edx, unsigned fng, unsigned message) {
    counters().action_calls++;
    const option_part found = message == message::accept && !peek_u8(game::part_rows_locked)
                                  ? view_option(option)
                                  : option_part{};
    if (found.in_shop.view == part_view::vanilla) {
        g_shipped.part_row_action(option, edx, fng, message);
        return;
    }
    counters().actions_answered++;
    if (dialog_busy()) {
        counters().refused_busy++;
        return;
    }

    dim_or_undim(fn::dim_buy_screen);
    dim_or_undim(fn::dim_package_screen);
    const unsigned price = parts::price(found.part);
    fixed_text<24> log_tag;
    log_tag.append("part={}", found.part);
    if (!show_refusal(fng, found.in_shop.view, static_cast<int>(price), log_tag.view())) {
        fixed_text<256> text;
        g_pending.part = static_cast<int>(found.part);
        g_pending.slot = found.in_shop.slot;
        g_pending.dialog_price = static_cast<int>(price);
        const std::optional<fixed_text<80>> label =
            label_text<80>(found.part, found.in_shop.slot, 60);
        g_pending.part_text = label ? *label : part_name<80>(found.record, 40);
        text.append("Buy {}", g_pending.part_text.view());
        text.append(" for %$d?");
        game_function<two_button_text_dialog>(fn::two_button_text_dialog)(
            fng, text::empty, hash::yes, hash::no, message::ap_buy, message::cancel,
            message::cancel, 1, 1, text.c_str(), &g_pending.dialog_price);
    }
    row_action_tail(fng);
}

/* ---- a refund's dialog ------------------------------------------------------
 * Opened from the screen's message handler as the refusals are from the row
 * action it calls (NFSU2_FN_BUYSCREEN_MSG -> 0x00556020 -> the row's action):
 * the reply to our confirm is queued by the confirm's destructor (0x005511E0)
 * after its dismissal cleared NFSU2_DLG_CURRENT (0x0054C050), so no dialog is
 * up and the screen is undimmed, as a row action finds it. The dialog's OK
 * (0x34DC1BEC) and escape (0xB4EDEB6D) undim through the shipped arms. */
void show_refund_text(unsigned fng, std::string_view bought, purchase_checks outcome) {
    g_pending.refund_text = refund_dialog_text(bought, outcome);
    show_text_dialog(fng, g_pending.refund_text.c_str());
}

/* ---- the parts screen's message handler: our accept ---------------------
 * The shipped purchase arm without the buy and install calls: undim, the cash
 * label, the package screen's repaint, the two UnDim animations, the row
 * repaint and the list refresh, in the shipped order. A refund then opens its
 * dialog as part_row_action opens a refusal. */
void complete_purchase(unsigned screen) {
    const int part = g_pending.part;
    const int slot = g_pending.slot;
    unsigned cursor_part = 0;
    std::optional<purchase_checks> refunded;

    g_pending.part = -1;
    dim_or_undim(fn::undim_buy_screen);
    dim_or_undim(fn::undim_package_screen);
    /* The row the cursor is on now, as NFSU2_FN_SELECTED_PART_REC reads it - a cross-check
     * on the one remembered, since the dialog is modal. */
    if (!peek_u8(screen + shop_screen::buy_empty) && peek_u32(screen + shop_screen::buy_selected)) {
        const unsigned cursor_record =
            peek_u32(peek_u32(screen + shop_screen::buy_selected) + shop_screen::option_record);
        if (cursor_record) { cursor_part = peek_u32(cursor_record + part_record::catalogue_id); }
    }
    if (part < 0) { log("perf: ! refused why=none-pending"); }
    else {
        if (static_cast<unsigned>(part) != cursor_part) {
            log("perf: cursor-moved part={} cursor={}", part, cursor_part);
        }
        const part_in_shop now = shop_view(static_cast<unsigned>(part));
        const unsigned price = parts::price(static_cast<unsigned>(part));
        if (!ap_governs_this_shop() || now.view != part_view::for_sale || now.slot != slot) {
            log("perf: ! refused part={} why=changed view={} slot={}->{}", part, now.view, slot,
                now.slot);
        }
        else if (player_cash() < static_cast<int>(price)) {
            counters().refused_cash++;
            log("perf: ! refused part={} why=cash price={} cash={}", part, price, player_cash());
        }
        else {
            /* Not the owned bit, and not the car's spend total: the player
             * does not own the part. */
            const int cash_before = player_cash();
            charge(static_cast<int>(price));
            const unsigned bought = static_cast<unsigned>(part);
            const purchase_checks queued =
                queue_purchase_checks(std::span(&bought, 1), slot, static_cast<int>(price));
            if (queued == purchase_checks::queued) { counters().purchases++; }
            else {
                refund(cash_before);
                refunded = queued;
                log("perf: refunded part={} why={} amount={}", part, purchase_checks_name(queued),
                    price);
            }
        }
    }
    set_fng_label(peek_u32(screen + shop_screen::fng_name), hash::cash_label, text::money_format,
                  player_cash());
    const unsigned fe_package =
        game_function<find_package>(fn::find_package)(peek_u32(game::package_screen_name));
    if (fe_package) { call_on(fn::package_repaint, fe_package); }
    animate_fng(peek_u32(screen + shop_screen::fng_name), text::undim);
    animate_fng(peek_u32(game::package_screen_name), text::undim2);
    /* Repaint the rows: the shipped purchase changes the owned bit the
     * painter reads, ours does not, so "Purchased" is drawn only if asked. */
    call_on(fn::rows_repaint, screen);
    call_on(fn::list_refresh, screen);
    if (refunded) {
        const unsigned fng = peek_u32(screen + shop_screen::fng_name);
        dim_or_undim(fn::dim_buy_screen);
        dim_or_undim(fn::dim_package_screen);
        show_refund_text(fng, g_pending.part_text.view(), *refunded);
        row_action_tail(fng);
    }
}

__attribute__((force_align_arg_pointer)) void __attribute__((fastcall))
buy_screen_message(unsigned screen, unsigned edx, unsigned message, unsigned a, unsigned b,
                   unsigned c) {
    counters().message_calls++;
    if (message == message::ap_buy) {
        complete_purchase(screen);
        return;
    }
    /* Cancel on our confirm arrives as the shipped cancel and undims
     * through the shipped arm; only the pending part is forgotten here. */
    if (message == message::cancel) { g_pending.part = -1; }
    g_shipped.buy_screen_message(screen, edx, message, a, b, c);
}

/* ---- the painters ---------------------------------------------------------
 * True = painted by us; false = the caller runs its own vanilla painter.
 * Shared by the part row and the package member row, both an
 * nfsu2_perf_part_option. Name = what the check holds (or the part's own
 * name without a label), data = the price while for sale, else
 * "Purchased". */
bool paint_part_option(unsigned option) {
    const option_part found = view_option(option);
    if (found.in_shop.view == part_view::vanilla) { return false; }

    counters().paints_answered++;
    /* 32 characters is the longest shipped part name ("Cross Drilled and
     * Slotted Rotors"), so the column holds it. The text is the format with
     * no placeholder. */
    const int slot = launch::seed().perf_per_car ? active_slot() : -1;
    const unsigned name_label = peek_u32(option + shop_screen::option_name_label);
    const unsigned data_label = peek_u32(option + shop_screen::option_data_label);
    const std::optional<fixed_text<48>> label = label_text<48>(found.part, slot, 32);
    if (label) { set_label(name_label, address_of(label->c_str()), 0); }
    else {
        game_function<label_language>(fn::set_label_language)(
            name_label, peek_u32(found.record + part_record::name_hash));
    }
    if (found.in_shop.view == part_view::bought) {
        set_label(data_label, address_of(purchased_label), 0);
        animate(data_label, text::purchased);
    }
    else {
        animate(data_label, text::unhighlight);
        set_label(data_label, text::money_format,
                  static_cast<int>(peek_u32(found.record + part_record::price)));
    }
    return true;
}

__attribute__((force_align_arg_pointer)) void __attribute__((fastcall))
part_row_paint(unsigned option) {
    counters().paint_calls++;
    if (!paint_part_option(option)) { g_shipped.part_row_paint(option); }
}

__attribute__((force_align_arg_pointer)) void __attribute__((fastcall))
package_member_paint(unsigned option) {
    counters().member_paint_calls++;
    if (!paint_part_option(option)) { g_shipped.package_member_paint(option); }
}

/* ---- part row: the greyer - NFSU2_FN_PERF_ROW_GREY's two branches, chosen by AP */
__attribute__((force_align_arg_pointer)) void __attribute__((fastcall))
part_row_grey(unsigned option) {
    counters().grey_calls++;
    const option_part found = view_option(option);
    if (found.in_shop.view == part_view::vanilla) {
        g_shipped.part_row_grey(option);
        return;
    }
    counters().greys_answered++;
    const unsigned name =
        found.in_shop.view == part_view::bought ? text::purchased : text::unhighlight;
    animate(peek_u32(option + shop_screen::option_name_label), name);
    animate(peek_u32(option + shop_screen::option_data_label), name);
    if (peek_u32(option + shop_screen::option_backing)) {
        animate(peek_u32(option + shop_screen::option_backing), text::unhighlight);
    }
}

/* ---- packages, with the game's own package rule ---------------------------
 * The shipped package action (NFSU2_FN_PKG_ROW_ACTION), on accept:
 *   1. every member installed -> "already installed", nothing sold;
 *   2. career, and not every member owned -> priced by the package discount, cash
 *      check, purchase confirm;
 *   3. otherwise an install-only confirm, no charge.
 * The pricer sums S and counts N over the members neither installed nor
 * owned; N > 1 -> price = S*90/100 (S*80/100 in CC_MEGALOW's shop), saving =
 * S - price; N <= 1 -> price = S. So the game sells a partial package for the
 * members still needed, discounting only when two or more are.
 *
 * Ours is that rule with "check sent" for "owned or installed": the members
 * to buy are the absent ones, and a purchase sends one check per member.
 * None left: shown purchased and refused. Any ungoverned member: vanilla. */
struct package_in_shop {
    part_view view = part_view::vanilla;
    int slot = -1;
    int members_for_sale = 0;
    int sum = 0;
    int price = 0;
    int saving = 0;
    std::array<unsigned, part_group::max_members> for_sale{}; /* member records still to buy */
};

bool shop_is_megalow() {
    const unsigned marker = peek_u32(game::shop_marker);
    const unsigned shop = peek_u32(game::shop_record);
    return marker && shop && readable(shop + shop_screen::shop_hash, 4) &&
           peek_u32(shop + shop_screen::shop_hash) == hash::shop_megalow;
}

/* `group` is a package option's nfsu2_part_group. */
package_in_shop view_package(unsigned group) {
    package_in_shop package;
    if (!group || !readable(group, part_group::members)) { return package; }
    const unsigned member_count = peek_u32(group + part_group::member_count);
    if (!member_count || member_count > part_group::max_members ||
        !readable(game::part_group_member(group, 0), member_count * part_record::size)) {
        return package;
    }
    for (unsigned j = 0; j < member_count; j++) {
        const unsigned member = game::part_group_member(group, j);
        const unsigned part = peek_u32(member + part_record::catalogue_id);
        if (!governed(part)) { return package_in_shop{}; }
        const part_in_shop in_shop = shop_view(part);
        if (in_shop.view == part_view::unkeyed) {
            package.view = part_view::unkeyed;
            return package;
        }
        if (in_shop.slot >= 0) { package.slot = in_shop.slot; }
        if (in_shop.view == part_view::for_sale) {
            package.for_sale[static_cast<std::size_t>(package.members_for_sale++)] = member;
            package.sum += static_cast<int>(peek_u32(member + part_record::price));
        }
    }
    if (!package.members_for_sale) {
        package.view = part_view::bought;
        return package;
    }
    /* The package discount's arithmetic exactly: signed, truncating, only for N > 1. */
    package.price = package.members_for_sale > 1
                        ? (package.sum * (shop_is_megalow() ? 0x50 : 0x5A)) / 100
                        : package.sum;
    package.saving = package.sum - package.price;
    package.view = part_view::for_sale;
    return package;
}

/* ---- package option: the action ---------------------------------------- */
__attribute__((force_align_arg_pointer)) void __attribute__((fastcall))
package_row_action(unsigned option, unsigned edx, unsigned fng, unsigned message, unsigned a,
                   unsigned b, unsigned c) {
    counters().package_action_calls++;
    const package_in_shop package =
        ap_governs_this_shop() && message == message::accept
            ? view_package(peek_u32(option + shop_screen::package_option_group))
            : package_in_shop{};
    if (package.view == part_view::vanilla) {
        g_shipped.package_row_action(option, edx, fng, message, a, b, c);
        return;
    }
    counters().package_actions_answered++;
    const unsigned fe_package =
        game_function<this_with_one>(fn::package_to_top)(game::ui_package_list, 0, fng);
    const unsigned package_screen =
        fe_package ? peek_u32(fe_package + shop_screen::package_screen) : 0;
    if (package_screen && peek_u8(package_screen + shop_screen::package_accept_held) &&
        peek_u8(game::package_browsing_parts)) {
        return;
    }
    if (dialog_busy()) {
        counters().refused_busy++;
        return;
    }
    dim_or_undim(fn::dim_package_screen);
    if (!show_refusal(fng, package.view, package.price, "package")) {
        fixed_text<512> &text = g_pending.package_text;
        g_pending.package_group = peek_u32(option + shop_screen::package_option_group);
        g_pending.package_price = package.price;
        g_pending.package_slot = package.slot;
        g_pending.package_dialog_price = package.price;
        text.clear();
        if (package.members_for_sale > 1) {
            text.append("Buy {:c} items for %$d?^",
                        static_cast<char>('0' + package.members_for_sale));
        }
        else { text.append("Buy "); }
        /* All of them: a package is at most game::part_group::max_members parts. */
        for (int k = 0; k < package.members_for_sale; k++) {
            const unsigned member = package.for_sale[static_cast<std::size_t>(k)];
            const std::optional<fixed_text<48>> label =
                label_text<48>(peek_u32(member + part_record::catalogue_id), package.slot, 40);
            if (k) { text.append("; "); }
            text.append("{}", label ? label->view() : part_name<48>(member, 32).view());
        }
        if (package.members_for_sale == 1) { text.append(" for %$d?"); }

        game_function<two_button_text_dialog>(fn::two_button_text_dialog)(
            fng, text::empty, hash::yes, hash::no, message::ap_buy_package, message::cancel,
            message::cancel, 1, 1, text.c_str(), &g_pending.package_dialog_price);
    }
    /* NFSU2_FN_PKG_ROW_ACTION's own tail. */
    animate_fng(fng, text::dim);
    call_on(fn::package_action_tail, package_screen);
}

/* ---- the package screen's price updater: the price and savings labels ----
 * The shipped updater runs first; for a package we govern the two labels are
 * then re-set from view_package() in the same "%$d". */
__attribute__((force_align_arg_pointer)) void __attribute__((fastcall))
package_screen_update(unsigned screen) {
    g_shipped.package_screen_update(screen);
    if (!ap_governs_this_shop() || !screen) { return; }
    const unsigned option = peek_u32(screen + shop_screen::package_selected);
    if (!option ||
        peek_u32(option + shop_screen::package_option_kind) != shop_screen::option_is_package ||
        peek_u8(option + shop_screen::package_option_locked)) {
        return;
    }
    const package_in_shop package =
        view_package(peek_u32(option + shop_screen::package_option_group));
    if (package.view != part_view::for_sale && package.view != part_view::bought) { return; }
    const unsigned fng = peek_u32(screen + shop_screen::fng_name);
    if (package.view == part_view::bought) {
        set_fng_label(fng, hash::package_price, address_of(purchased_label), 0);
    }
    else { set_fng_label(fng, hash::package_price, text::money_format, package.price); }
    if (package.view == part_view::for_sale && package.saving > 0) {
        set_fng_label(fng, hash::package_savings, text::money_format, package.saving);
    }
    else {
        const char *not_applicable =
            game_function<language_string>(fn::language_string)(hash::discount_not_applicable);
        set_fng_label(fng, hash::package_savings, address_of(not_applicable), 0);
    }
}

/* ---- the package screen's message handler: our accept --------------------
 * The outcome when the purchase was refunded. */
std::optional<purchase_checks> complete_package_purchase() {
    const unsigned group = g_pending.package_group;
    g_pending.package_group = 0;
    if (!group) {
        log("perf: ! refused package why=none-pending");
        return std::nullopt;
    }
    const package_in_shop package = view_package(group);
    if (!ap_governs_this_shop() || package.view != part_view::for_sale ||
        package.price != g_pending.package_price || package.slot != g_pending.package_slot) {
        log("perf: ! refused package why=changed view={} price={}->{} slot={}->{}", package.view,
            g_pending.package_price, package.price, g_pending.package_slot, package.slot);
        return std::nullopt;
    }
    if (player_cash() < package.price) {
        counters().refused_cash++;
        log("perf: ! refused package why=cash price={} cash={}", package.price, player_cash());
        return std::nullopt;
    }
    const int cash_before = player_cash();
    charge(package.price);
    log("perf: package parts={} sum={} charged={} saving={} megalow={:d}", package.members_for_sale,
        package.sum, package.price, package.saving, shop_is_megalow());
    std::array<unsigned, part_group::max_members> bought{};
    for (int k = 0; k < package.members_for_sale; k++) {
        bought[static_cast<std::size_t>(k)] =
            peek_u32(package.for_sale[static_cast<std::size_t>(k)] + part_record::catalogue_id);
    }
    const purchase_checks queued = queue_purchase_checks(
        std::span(bought).first(static_cast<std::size_t>(package.members_for_sale)), package.slot,
        package.price);
    if (queued != purchase_checks::queued) {
        refund(cash_before);
        log("perf: refunded package parts={} why={} amount={}", package.members_for_sale,
            purchase_checks_name(queued), package.price);
        return queued;
    }
    counters().package_purchases++;
    counters().purchases += static_cast<unsigned>(package.members_for_sale);
    return std::nullopt;
}

__attribute__((force_align_arg_pointer)) void __attribute__((fastcall))
package_screen_message(unsigned screen, unsigned edx, unsigned message, unsigned a, unsigned b,
                       unsigned c) {
    if (message == message::ap_buy_package) {
        const std::optional<purchase_checks> refunded = complete_package_purchase();
        /* Then the shipped cancel arm (from the engine's side no purchase
         * happened), the cash label and the price labels; a refund's dialog
         * last, as package_row_action opens a refusal. */
        const unsigned fng = peek_u32(screen + shop_screen::fng_name);
        g_shipped.package_screen_message(screen, edx, message::cancel, a, b, c);
        set_fng_label(fng, hash::cash_label, text::money_format, player_cash());
        package_screen_update(screen);
        if (refunded) {
            dim_or_undim(fn::dim_package_screen);
            show_refund_text(fng, "Package", *refunded);
            animate_fng(fng, text::dim);
            call_on(fn::package_action_tail, screen);
        }
        return;
    }
    if (message == message::cancel) { g_pending.package_group = 0; }
    g_shipped.package_screen_message(screen, edx, message, a, b, c);
}

template <typename Function> void *as_code(Function *function) {
    return reinterpret_cast<void *>(function);
}
template <typename Function> void **as_slot(Function **slot) {
    return reinterpret_cast<void **>(slot);
}

} // namespace
} // namespace parts

parts::vtable_takeovers parts::screen_takeovers() {
    /* The two painters NFSU2Unlimiter replaces may chain to it. */
    return {{
        {"part row action", vtable::part_row_action, fn::part_row_action, as_code(part_row_action),
         as_slot(&g_shipped.part_row_action), false},
        {"part row painter", vtable::part_row_paint, fn::part_row_paint, as_code(part_row_paint),
         as_slot(&g_shipped.part_row_paint), true},
        {"part row greyer", vtable::part_row_grey, fn::part_row_grey, as_code(part_row_grey),
         as_slot(&g_shipped.part_row_grey), false},
        {"package row action", vtable::package_row_action, fn::package_row_action,
         as_code(package_row_action), as_slot(&g_shipped.package_row_action), false},
        {"BuyPerformanceParts MessageHandler", vtable::buy_screen_message, fn::buy_screen_message,
         as_code(buy_screen_message), as_slot(&g_shipped.buy_screen_message), false},
        {"ChoosePerformancePackage MessageHandler", vtable::package_screen_message,
         fn::package_screen_message, as_code(package_screen_message),
         as_slot(&g_shipped.package_screen_message), false},
        {"ChoosePerformancePackage price updater", vtable::package_screen_update,
         fn::package_screen_update, as_code(package_screen_update),
         as_slot(&g_shipped.package_screen_update), false},
        {"package member row painter", vtable::package_member_paint, fn::package_member_paint,
         as_code(package_member_paint), as_slot(&g_shipped.package_member_paint), true},
    }};
}
