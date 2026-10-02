/*
 * race_layout.h - the layout pass's decision for one gated race (the pass is
 * in race_unlocks.cpp). No Win32, host-tested.
 */
#ifndef NFSU2_AP_RACE_LAYOUT_H
#define NFSU2_AP_RACE_LAYOUT_H

namespace career {

/* VANILLA: start_order */
inline constexpr int playable_stages = 6;

/* What the layout pass does with one gated record. */
enum class layout_action {
    park,    /* unparked layout: learn its tier from the disk, write park over it */
    parked,  /* at park, seen unparked before: already this session's */
    granted, /* applied and reads its tier: leave it */
    reapply, /* applied but reads something else: apply it again */
    stale,   /* at park, never seen unparked: no layout to read */
    odd      /* neither a tier nor park: not gated */
};

/* From the record's stageIndex on disk, the tier this session learned for it
 * (-1 = never seen unparked), whether this client has applied its item, and
 * the park tier. An assigned tier is one of the playable stages; the park
 * tier and the ledger's stage 7 lie above them. An applied record is answered
 * first: it reads the tier this client wrote, which is an assigned tier, and
 * parking it would un-grant it. */
constexpr layout_action layout_decide(int disk, int learned, bool applied, int park) {
    if (applied) { return disk == learned ? layout_action::granted : layout_action::reapply; }
    if (disk >= 0 && disk < playable_stages) { return layout_action::park; }
    if (disk == park) { return learned < 0 ? layout_action::stale : layout_action::parked; }
    return layout_action::odd;
}

} // namespace career

#endif /* NFSU2_AP_RACE_LAYOUT_H */
