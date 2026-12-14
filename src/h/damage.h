#ifndef REBORN_DAMAGE_H
#define REBORN_DAMAGE_H

int number_range(int from, int to);

namespace damage_roll
{
// CHAR_DATA::level is short. Integral promotion keeps even 20 * SHRT_MAX in int.
static_assert(sizeof(int) >= 4 && sizeof(short) == 2);
using Range = int (*)(int, int);
inline int nominal(short level, Range roll = number_range) { return roll(4 + level, 20 + level); }
inline int low(short level, Range roll = number_range) { return roll(10 + level, 30 + level); }
inline int medium(short level, Range roll = number_range) { return roll(20 + level, 60 + level); }
inline int medium_high(short level, Range roll = number_range) { return roll(40 + level, 120 + level); }
inline int high(short level, Range roll = number_range) { return roll(4 * level, 6 * level); }
inline int extra_high(short level, Range roll = number_range) { return roll(4 * level, level * 8); }
inline int ludicrous(short level, Range roll = number_range) { return roll(6 * level, 12 * level); }
inline int insane(short level, Range roll = number_range) { return roll(12 * level, 16 * level); }
inline int maximum(short level, Range roll = number_range) { return roll(16 * level, 20 * level); }
}
#endif
