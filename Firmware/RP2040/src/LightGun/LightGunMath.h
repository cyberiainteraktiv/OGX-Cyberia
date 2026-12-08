#ifndef _LIGHTGUN_MATH_H_
#define _LIGHTGUN_MATH_H_

#include <cstdint>

//Coordinate conversion shared by the GunCon2 host driver and the Xbox light gun
//device driver. No Pico/TinyUSB dependencies, so it can be tested on a PC.

//Raw GunCon2 values at the picture edges. Defaults are the ones used by the Linux
//driver (github.com/beardypig/guncon2). They vary with TV and video mode; the
//game's own calibration screen corrects the remaining offset and scale.
#ifndef GUNCON2_RAW_X_MIN
#define GUNCON2_RAW_X_MIN 175
#endif
#ifndef GUNCON2_RAW_X_MAX
#define GUNCON2_RAW_X_MAX 720
#endif
#ifndef GUNCON2_RAW_Y_MIN
#define GUNCON2_RAW_Y_MIN 20
#endif
#ifndef GUNCON2_RAW_Y_MAX
#define GUNCON2_RAW_Y_MAX 240
#endif

//Raw X below this means "no light seen". This is a heuristic: it is well below any
//on-picture X, but verify it on real hardware (see docs/LightGun_Guide.md).
#ifndef GUNCON2_MIN_VALID_RAW_X
#define GUNCON2_MIN_VALID_RAW_X 40
#endif

namespace lightgun {

//Screen position of the second calibration target, in Xbox units
static constexpr int32_t CAL_TARGET_X = -25000;
static constexpr int32_t CAL_TARGET_Y = 25000;

//Same order as the 8 data bytes of the Xbox calibration output report
struct Calibration
{
    int16_t center_x{0};
    int16_t center_y{0};
    int16_t top_left_x{0};
    int16_t top_left_y{0};
};

inline int16_t clamp_int16(int64_t value)
{
    if (value > INT16_MAX) return INT16_MAX;
    if (value < INT16_MIN) return INT16_MIN;
    return static_cast<int16_t>(value);
}

inline bool guncon2_on_screen(uint16_t raw_x, uint16_t raw_y)
{
    return (raw_x >= GUNCON2_MIN_VALID_RAW_X) && !(raw_x == 0 && raw_y == 0);
}

//Linear map of [in_min, in_max] onto the full int16 range, clamped
inline int16_t scale_axis(int32_t value, int32_t in_min, int32_t in_max)
{
    if (value <= in_min) return INT16_MIN;
    if (value >= in_max) return INT16_MAX;
    return static_cast<int16_t>(
        (static_cast<int64_t>(value - in_min) * UINT16_MAX) / (in_max - in_min) + INT16_MIN);
}

//One axis of the calibration described on xboxdevwiki:
//  1. add the center offset
//  2. scale around the center so the top-left target lands where the game expects.
//The top-left value is the error left over after step 1, i.e. the position the
//gun reported at that target was (target - top_left).
inline int16_t calibrate_axis(int16_t value, int16_t center, int16_t top_left, int32_t target)
{
    const int32_t centered = static_cast<int32_t>(value) + center;
    const int32_t measured = target - top_left;

    //Reject nonsense (wrong side of center, or implausibly small/large span)
    const int32_t span = (target < 0) ? -measured : measured;
    if (span < 8000 || span > 50000)
    {
        return clamp_int16(centered);
    }
    return clamp_int16((static_cast<int64_t>(centered) * target) / measured);
}

inline void apply_calibration(const Calibration& cal, int16_t& x, int16_t& y)
{
    x = calibrate_axis(x, cal.center_x, cal.top_left_x, CAL_TARGET_X);
    y = calibrate_axis(y, cal.center_y, cal.top_left_y, CAL_TARGET_Y);
}

} // namespace lightgun

#endif // _LIGHTGUN_MATH_H_
