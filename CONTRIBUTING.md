# Contributing

## Before you change anything

- **Nothing here can be tested in game automatically.** CI builds the `.asi`,
  audits its imports and runs the host tests; whether it works is found out by
  playing. Say plainly in a pull request what was tested and how ("builds",
  "host tests pass" and "won a race and saw the check arrive" are different
  claims).
- **Every game address is build-specific.** All of them are valid for retail
  `SPEED2.EXE` (SHA-256 `f9dd86c0...4168a7`) only.
- **Read the log.** `nfsu2_ap.log` is filled from an in-memory ring by a
  writer thread every 100 ms, and drained again by an unhandled-exception
  filter on a crash and at DLL unload, so the last line still names what was
  running when something went wrong. Its format is below.

## The log

One line per event: `area: event key=value key=value`, written with
`core::log("area: event key={}", value)` (std::format; the rules a format
must follow are in `src/core/log.h`).

- `area` is the domain: `startup`, `config`, `gate`, `copies`, `guest`,
  `hook`, `write`, `status`, `client`, `slotdata`, `unlock`, `savedir`,
  `layout`, `career`, `items`, `refresh`, `stage`, `check`, `checks`, `goal`,
  `cash`, `checked`, `room`, `progression` (the career's progression log),
  `poll`, `frame`, `unlock-all`, `finale`, `pin`, `notice`, `perf`,
  `publish`, `bounce`, `datapackage`, `print`, `crash`, `log` (nfsu2_ap.log
  itself), `detach`.
- `event` is one word or a hyphenated pair (`sent`, `refused`, `held`,
  `released`, `first-tick`).
- `!` after the colon marks a refusal or a failure: something that did not
  happen.
- `why=` takes a token (`why=content-crc`), never a sentence. The sentence a
  player needs is on screen, and the `status:` line logs it once as `text=`.
- A value with spaces is quoted. A change is one value, `old->new`
  (`tier=6->2`).
- A loop logs one summary line of counts, and one line per element only when
  the element is an event of its own.

A key keeps its meaning everywhere; a new fact is a new key.

| key | meaning |
|---|---|
| `race` | career race record number |
| `name` | the race's career name (`race_log_name`) |
| `title` | the race's seed name, from the .APUNLOCK |
| `hash`, `marker` | a cshash, `0x{:08X}` |
| `stage`, `tier` | a career stage 0..6 |
| `location` | an Archipelago location id |
| `part` | a performance part's catalogue index 0..67 |
| `slot` | a garage slot 0..4, `-1` when the seed is not `per_car` |
| `price`, `charged`, `cash` | credits |
| `count`, `total` | how many |
| `ms` | milliseconds |
| `at` | a game address, `0x{:08X}` |
| `owned` | a 128-bit owned-part mask, part 0 the lowest bit |
| `why` | the reason token |
| `text` | text shown to the player, quoted |

The events the e2e rig and log reviews rely on: `check: sent`, `goal: sent`,
`cash: paid`, `items: applied`, `items: batch`, `layout: verified`,
`layout: ! refused`, `gate: released`, `frame: first-tick`,
`checked: server`, `client: sending`, `slotdata: accepted`, `checks: held`.

## How the code is organised

`src/main.cpp` opens with the stages and the folder that holds each; every file holds
one game or Archipelago domain and its header comment says which. The folders:

- `src/` itself: `main.cpp` (DllMain), `settings.*` (nfsu2_ap.ini),
  `frame_hook.*` (the game thread's per-frame order and the work owed to it),
  `network_thread.cpp` (the network thread) and `network_thread.h`, what the
  network thread and the game side call on each other.
- `launch/`: getting the game running on the seed, and the connection's state.
- `career/`: the AP loop over the career: races gated, items applied, checks sent.
- `parts/`: the performance shop: a purchase is a check, the item is the part.
- `trackers/`: the career published to the room for trackers.
- `hud/`: what the player sees and picks: the banner, its menu-dialog fallback,
  the shared-pin chooser.
- `core/`: memory, the log, fixed text and the lock, used by every folder.
- `lookup/`: values to look up, not logic to read.

Includes name the header from `src/` (`#include "career/unlock_file.h"`), the
same from every file; third-party headers are included with angle brackets
(`#include <nfsu2.h>`) and are system headers in the build.

The game side is C++ written to be followed from its call sites:
- **A header is the reading surface.** It declares only what another file
  calls, in a namespace named for the folder or file (`hud::show_banner`,
  `career::checks()`, `frame_hook::owe(frame_hook::work::race_items)`), with a
  name, or one short comment, that says what it does. Everything else is in an
  anonymous namespace in the `.cpp`. A header's functions are defined qualified
  (`void hud::show_banner(...)`), outside the `namespace hud {}` block that holds
  the file-local code, so a definition that drifts from its declaration is a
  compile error, not a new overload; `-Wmissing-declarations` (in the strict
  set) also refuses a non-local function defined with no declaration.
- **No global is visible across files.** State shared between functions lives
  in one file-local owning object per subsystem (`constinit`, trivially
  destructible, so no static initialiser runs); other files reach it through
  thin functions, and read-only-after-start state through a `const T &`
  accessor (`settings::ini()`, `career::loaded_unlock_file()`, `core::module()`).
- **Threads are explicit.** What another thread reads or writes is a named
  `std::atomic` inside its owner, or sits under the owner's
  `core::exclusive_lock`; no `volatile` outside game-memory access.
- **No heap on the frame path, in the log or in the crash filter.** Text there
  is a `core::fixed_text<N>`, formatted with std::format into its own buffer and
  cut to fit; every log line goes through `core::log`'s fixed line. The build
  audits it.
- **Text in, `std::string_view` or `const std::string &`; casts named
  (`static_cast`, `reinterpret_cast` at the game-memory boundary in
  `core/game_memory.h`); null pointers guarded by a check.**
- **The strict warning set is a gate**: a warning fails `./build_ap.sh` and
  `tests/run.sh`. Fix the code, do not silence the warning.

Three rules hold everywhere:

1. **The client thread never touches game memory.** `network_thread.cpp` talks to
   the game side only through `network_thread.h`, and the game-side functions it
   calls (`launch::on_status`, `career::on_items`, ...) only record data and raise
   requests.
2. **Game memory is written on the game thread, verified.** Once the game
   runs, the frame hook (`frame_hook.cpp`) serves every request; before the
   first frame only the launch gate writes (its operands and the shop's vtable
   slots, at main()). Writes go through `core::write_u8()` /
   `core::write_u32()` (`core/game_memory.h`), which read back what they wrote;
   code patches verify the site's bytes before writing. The direct stores that
   skip them are listed at the top of `core/game_memory.h`.
3. **The game side latches, the client thread sends and re-sends.** A check is
   queued first (`network::queue_checks`, a fixed-capacity queue) and latched
   on the game side once it is; the client thread sends the queue once
   the seed reaches `launch::seed_level::sending`, remembers what it sent, and sends again what the
   server is missing after a reconnect.

Format with `clang-format -i src/*.cpp src/*.h src/*/*.cpp src/*/*.h tests/*.cpp tests/win32/*.h` (clang-format 18 or later; the style is `.clang-format`; `include/nfsu2.h` is vendored and left alone).

## Addresses

Game addresses come from `include/nfsu2.h`, the reference header published as
[nfsu2-reference](https://github.com/rdpeake/nfsu2-reference). `src/lookup/game_addresses.h`
gives each a short local alias, with two exceptions it defines as literals:
the trackers' reads the reference does not carry yet, each with its evidence
address, and the client's own message ids. An address the reference does not
have yet belongs in the reference: open an issue on nfsu2-reference with what the address is
and how it was found, and alias it here once a release of the header carries
it.

`include/nfsu2.h` is vendored byte-for-byte:

```sh
tools/sync_reference.sh --check    # does the copy match the reference?
tools/sync_reference.sh            # update it
```

The source is `$NFSU2_REFERENCE` (a path or URL) if set, else a sibling
`../nfsu2-reference/nfsu2.h`, else the published file on GitHub. CI runs
`--check` against the published file. After a sync, rebuild:
`src/lookup/game_addresses.h` static-asserts the record and stage layouts the
client relies on.

## Vanilla assumptions

The apworld is designed to randomize more of the game over time - along the
axes `cars`, `unlock_order`, `start_order`, `cosmetics`, `barriers` and
`url_ladder`. Code that relies on one of those being as the game ships it is
marked at the site with its axis only, and the assumption is listed here, once:

```c
/* VANILLA: <axis> */
```

Find the sites with `grep -rn "VANILLA:" src`; revisit each row when its axis is
randomized.

| axis | where | assumption |
|---|---|---|
| `start_order` | `race_unlocks.cpp` `career::rebuild_blocked` | stage 0 is the D-Day prologue whose DDAY_EVENT_B gate blocks the rebuild |
| `start_order` | `race_unlocks.cpp` `apply_race` | DDAY_EVENT_A/_B are the stage-0 prologue records, never gated |
| `start_order` | `received_items.cpp` `cash_ledger` | stage 7 is never a current stage or a race tier, so its regularWins tail is free for the Cash ledger |
| `start_order` | `race_layout.h` `career::playable_stages` | stages 0..5 are played in order and a finished career sits at currentStage 6 |
| `unlock_order` | `location_checks.cpp` `sponsor_wins_at` | every sponsor offers exactly three races per stage |
| `unlock_order` | `perf_shop_hooks.cpp` `avail_part_detour` | a part is for sale when its shipped upgrade condition (bit 4) holds, as the seed rewrites it |
| `unlock_order` | `perf_shop.cpp` `build_map` | copy k of a progressive item grants the category's k-th part in ascending catalogue order, where a higher id is never worse |
| `unlock_order` | `perf_part_grant.h` `parts::fit_ok` | within a conflict group the higher catalogue id is the better grade |
| `url_ladder` | `location_checks.cpp` `win_slots_of` | counter 1 is urlWins, the shipped URL ladder's per-stage tally |
| `url_ladder` | `location_checks.cpp` `send_left_stages` | ungated races keep the stage the game ships them at |
| `cosmetics` | `perf_shop.h` `parts::perf_categories` | bin34A15 categories 0..8 are performance parts and category 9 is price-0 cosmetic markers |
| `cars` | `archipelago_ids.h` `ids::car_slots` | per_car checks key on the five career garage slots |
| `cars` | `perf_shop.cpp` `parts::active_slot` | the garage has five career car slots keyed by cshash("CAREER_SLOT_%d") in index order |
| `cars` | `perf_shop_hooks.cpp` `unlimiter_owner` | only NFSU2Unlimiter's row painters are chained, on the shipped row layout |

When you add code that assumes one of these, tag it and add a row.

## Comments and documentation

Describe how the code works now. No project history in code or docs: no
"was X until", no dates, no ticket or work-package numbers, no retracted
designs. The reverse-engineering evidence behind an address belongs with the
reference, not here; a comment says what the address is and what the code
relies on.

## Contracts with the apworld

`README.md` lists them. When the apworld changes:

- **its id table** (`data/ids.json`): update `network::id_scheme_hash` in
  `src/network_thread.h` to the apworld's `ids.scheme()["hash"]`;
- **its slot data version**: `network::slot_data_version` must equal
  `output.SLOT_DATA_VERSION`; change both together;
- **the `.APUNLOCK` format or the content CRC**: change `src/career/unlock_file.*`
  and `src/career/race_unlocks.cpp` to match `bundle.py`.

Then regenerate the golden vectors and run the tests:

```sh
NFSU2_APWORLD=../nfsu2-apworld python3 tests/gen_vectors.py
tests/run.sh
```

The generator imports the apworld as a package without its `__init__.py` and
writes no bytecode, so nothing is written into the apworld checkout. A test
that fails afterwards is a real disagreement.

## Dependencies

`fetch_ap_deps.sh` pins every dependency to a commit or release. After changing
a pin, rebuild, compare the import table, and regenerate the licence file:

```sh
tools/third_party_licenses.sh
```

## Testing in game

There is no substitute. With a seed generated by the matching apworld, check
at least: the window connects and the game starts (and, with a wrong slot,
that it says so and Connect with the right one then works); a race item makes
its race appear at its stage, and its banner shows in free roam; winning it
sends the check; the log shows no `!` lines you did not expect. For shop
changes, also buy a part and see the check arrive and the row show
"Purchased".

On Windows, a freshly built unsigned `.asi` can be quarantined by antivirus;
an exclusion for your build folder avoids confusing failures.
