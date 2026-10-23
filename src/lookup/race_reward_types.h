/*
 * race_reward_types.h - CareerRace raceRewardType values (+0x34), by where
 * CareerStage::AddRace (0x00513390) files a win: the DDay pair nowhere,
 * sponsor races into the stage's sponsor slots, URL races into urlWins,
 * regular races into regularWins (an SUV race into neither).
 *
 * No platform headers, so the host tests can compile it.
 */
#ifndef NFSU2_AP_LOOKUP_RACE_REWARD_TYPES_H
#define NFSU2_AP_LOOKUP_RACE_REWARD_TYPES_H

namespace game::race_reward {
inline constexpr unsigned char dday = 0;
inline constexpr unsigned char sponsor = 1;
inline constexpr unsigned char url = 2;
inline constexpr unsigned char regular = 3;
} // namespace game::race_reward

#endif /* NFSU2_AP_LOOKUP_RACE_REWARD_TYPES_H */
