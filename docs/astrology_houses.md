# Astrology House Foundations

Status: Current
Primary header: `include/taiyin/astrology/houses.h`

This extension computes the local angular points and houses in the tropical
or traditional sidereal zodiac. For a runnable example starting from UTC,
see [astrology_house_chart.cpp](../examples/astrology_house_chart.cpp).

## Input And Reference Contract

```cpp
calc_houses_ut(&context, jd_ut, system_id, &result)
calc_houses_tt(&context, jd_tt, system_id, &result)
calc_houses_from_armc(armc_rad, latitude_rad, true_obliquity_rad, system_id, &result)
```

`NativeCalcContext` must have a valid observer location installed through
`native_context_set_observer_location()` or a topocentric observer setter.
Longitude is east-positive. Height, atmospheric settings, and topocentric
position corrections do not affect house geometry.

`calc_houses_from_armc()` is the time-model-independent geometry entry point.
It accepts radians and does not read a `NativeCalcContext`. It is useful when
the caller already has local ARMC and the true obliquity for the intended
epoch.

For `calc_houses_ut()` and `calc_houses_tt()`, the result uses the context's
selected precession and nutation models. `calc_houses_from_armc()` instead uses
the caller-supplied ARMC and true obliquity directly:

The time-based entry points compute GAST from UT1 Earth rotation and the
equation of the origins of the selected TT precession–nutation frame.
See [Earth orientation](earth_orientation.md) for the standard pairings,
mixed-model accuracy, and numerical behavior changes.

- `armc_rad` is local apparent sidereal time.
- `ascendant_rad`, `midheaven_rad`, `vertex_rad`, `east_point_rad`, and every
  cusp are tropical longitudes on the true ecliptic of date.
- `calc_houses_ut()` interprets its input as UT1. `calc_houses_tt()` derives
  UT1 with the context's selected Delta-T model before evaluating sidereal time.

The time-based entry points also return centered angular rates in radians per
input-scale day for ARMC, ASC, MC, Vertex, East Point, and all twelve cusps.
`calc_houses_from_armc()` has no time axis, so its rate fields remain `NAN`.
If either neighboring sample resolves to a different fallback model, the
position result remains valid, rates remain `NAN`, and
`TAIYIN_HOUSE_RESULT_SPEED_UNAVAILABLE` is set.

## House Cusp Systems

The following 14 built-in systems return twelve house cusps. A valid set of
cusps can be used for [longitude-only placement](#continuous-cusp-arc-position)
in all 14. That does not imply support for
[geometric placement](#geometric-house-placement), which uses a separate API.

| Identifier | Meaning |
| --- | --- |
| `TAIYIN_HOUSE_SYSTEM_WHOLE_SIGN` | The first cusp is the beginning of the Ascendant's 30-degree sign. |
| `TAIYIN_HOUSE_SYSTEM_EQUAL` | The first cusp is the Ascendant; further cusps are 30 degrees apart. |
| `TAIYIN_HOUSE_SYSTEM_PORPHYRY` | The MC-to-ASC and ASC-to-IC ecliptic arcs are each trisected. |
| `TAIYIN_HOUSE_SYSTEM_PLACIDUS` | Semidiurnal and seminocturnal arcs are trisected through the standard iterative Placidus construction. |
| `TAIYIN_HOUSE_SYSTEM_KOCH` | The MC's semidiurnal arc is trisected in time; the corresponding horizon intersections define the intermediate cusps. |
| `TAIYIN_HOUSE_SYSTEM_REGIOMONTANUS` | The celestial equator is divided and projected through great-circle house circles. |
| `TAIYIN_HOUSE_SYSTEM_CAMPANUS` | The prime vertical is divided into equal sectors and projected onto the ecliptic. |
| `TAIYIN_HOUSE_SYSTEM_ALCABITIUS` | The Ascendant's semidiurnal and seminocturnal arcs are trisected. |
| `TAIYIN_HOUSE_SYSTEM_POLICH_PAGE` | Polich/Page topocentric house-circle construction. |
| `TAIYIN_HOUSE_SYSTEM_MORINUS` | Equatorial points separated by 30 degrees are transformed to the ecliptic. |
| `TAIYIN_HOUSE_SYSTEM_EQUAL_MC` (`D` in Swiss) | Cusp 10 is the MC. All cusps are 30 degrees apart in ecliptic longitude. |
| `TAIYIN_HOUSE_SYSTEM_VEHLOW` (`V`) | Equal houses with the ASC at the center of house 1. |
| `TAIYIN_HOUSE_SYSTEM_SRIPATI` (`S`) | Each cusp is the zodiacal midpoint from the preceding Porphyry cusp to the current one. |
| `TAIYIN_HOUSE_SYSTEM_MERIDIAN` (`X`) | Cusp 10 has right ascension ARMC; successive cusps are 30 degrees apart in right ascension. Unlike Morinus, the projected points lie on the ecliptic itself. |

`HouseResult::cusp_longitude_rad[0]` is the first-house cusp. The requested
and resolved system identifiers are both returned. If Placidus is unavailable
inside the polar circle, or its iterative construction does not converge, it
falls back to Porphyry. Koch uses the same fallback inside the polar circle.
The result keeps the original `requested_system_id`, records the final model in
`resolved_system_id`, and sets `TAIYIN_HOUSE_RESULT_USED_FALLBACK`. It also sets
`TAIYIN_HOUSE_RESULT_FALLBACK_PORPHYRY` when the final resolved model is
Porphyry.

## Sidereal House Cusps

```cpp
calc_sidereal_houses_ut(&context, jd_ut, TAIYIN_HOUSE_SYSTEM_WHOLE_SIGN,
    TAIYIN_SIDEREAL_AYANAMSHA_LAHIRI, 0, &houses)
```

`calc_sidereal_houses_ut()` and `calc_sidereal_houses_tt()` reuse the local
true-of-date house geometry and subtract the apparent ayanamsha from the
zodiac angles. ARMC and its speed are equatorial and are not shifted. For
Whole Sign, the first cusp is the **0° of the sign containing the sidereal
ASC**, not the shifted tropical first cusp. A centered sample crossing that
sign boundary flags cusp speeds unavailable, just as in tropical Whole Sign.

The flags argument accepts `0` (default) or one of the existing ayanamsha
precession-policy flags. It does not accept alternate planes or native
position flags. Use the same ayanamsha and precession policy with the
default-plane `calc_sidereal_position_*()` when comparing a body longitude
to the cusps. Latitude-aware geometric placement still takes **tropical**
ecliptic coordinates. The C ABI exposes `taiyin_calc_sidereal_houses_ut()`
and `taiyin_calc_sidereal_houses_tt()` with the existing house result struct.

Use `calc_sidereal_houses_tt_ex()` or `calc_sidereal_houses_ut_ex()` to select
an alternate [reference plane](astrology_sidereal.md#sidereal-reference-planes).
The equivalent C ABI functions add an optional split-date pointer before the
output. Pass the reference epoch for `ECL_T0` or `SSY_PLANE`; for
`ECL_DATE`, J2000, or the traditional mode, pass `(0, NAN)` in C++ or `NULL`
in C. The `_ex` calls return an error where the selected system is undefined;
they do not fall back to another system. The original calls keep their behavior.

For a fixed plane, the true equator's oriented intersection with that plane
defines the auxiliary ARMC and obliquity. The same house equations run on
that geometry, and the result's `armc_rad` is that auxiliary ARMC. Whole Sign
snaps in the auxiliary geometry before the zero-point shift, as in RustEph and
Swiss Ephemeris. The reported cusps need not be multiples of 30° in this mode.

## Continuous Cusp-Arc Position

```cpp
calc_house_position_from_longitude(&houses, longitude_rad, &position)
```

This helper locates an ecliptic longitude in an existing `HouseResult`.
Supply a longitude in the same zodiac as the cusps. It returns a one-based
house number, a fraction from that cusp to the next cusp, and
`house_number + fraction`. An exact cusp belongs to the following house.

This is deliberately a longitude/cusp-partition operation. It does not claim
to measure positions along a house system's own geometry.

## Geometric House Placement

- **Uses the target's longitude and latitude:** Placidus, Koch, Regiomontanus,
  Campanus, Alcabitius, Polich/Page, and Meridian.
- **Uses the geometric API but ignores the target's latitude:** Morinus maps
  the target's longitude to the system's equatorial grid.
- **Use longitude-only placement from the cusps:** Whole Sign, Equal,
  Porphyry, Equal MC, Vehlow, and Sripati. The geometric API returns
  `TAIYIN_ERROR_UNSUPPORTED` for these systems and for custom cusp systems.

Use `calc_house_position_geometric_ut()` or `calc_house_position_geometric_tt()`
with the same observer, epoch, and Earth-orientation models used for the chart.
Supply the target's longitude and latitude on the **true tropical ecliptic of
date**, in radians. The functions do not fetch an ephemeris or calculate cusps.
If you already have local ARMC and true obliquity, use the pure geometry entry
point:

```cpp
taiyin::astrology::HousePositionResult position;
const double deg = taiyin::TAIYIN_DEG_TO_RAD;  // <taiyin/angle.h>
const auto status = taiyin::astrology::calc_house_position_from_ecliptic(
    50.0 * deg, 35.0 * deg, 23.4 * deg,
    taiyin::astrology::TAIYIN_HOUSE_SYSTEM_PLACIDUS,
    147.019089355885 * deg, 5.0 * deg, 0, &position);
// On success: house 12, continuous position about 12.956.
// Locating the same longitude on a chart's cusp arc gives house 1.
```

Placidus measures fractions along the object's diurnal and nocturnal semi-arcs.
Koch locates the object's rising and setting horizons relative to the MC's
semidiurnal arc. If both Koch sectors are valid, the target's local hour angle
selects the east or west half. Campanus divides the prime vertical;
Regiomontanus divides the equator and projects through the horizon's north–south
axis. Alcabitius puts the target's right ascension into the partition defined by
the Ascendant's semi-arcs. Polich/Page solves for the target's position circle,
whose pole height varies across each quadrant. Meridian uses the target's right
ascension directly. Morinus instead maps the target's **longitude** back onto
its equatorial grid and measures the fraction there. This is not the target's
actual right ascension, and its ecliptic latitude has no effect. For example,
with ARMC 0°, obliquity 23.44° and longitude 15°, the Morinus position is
`10.542681` on the grid versus `10.537434` by longitude arc. Even at zero ecliptic
latitude, the geometric fraction need not equal the fraction along the ecliptic.
Exact geometric boundaries start the next house, including the 12-to-1 seam.

A missing semi-arc, a Koch gap with neither sector valid, or a singular
projection returns `TAIYIN_EPHEMERIS_ERROR_EVAL_FAILED` by default. The separate
Porphyry fallback for polar **cusps** does not apply to geometric placement.
Geometry is not reindexed to match polar cusp-display conventions.
See [Swiss Ephemeris, §6.2 and §6.5](https://www.astro.com/swisseph/swisseph.htm).

### Optional Koch approximation

Pass `TAIYIN_HOUSE_POSITION_ALLOW_KOCH_APPROX` as `options` (or the
`TAIYIN_C_`-prefixed constant in C) to allow Koch to use a limiting arc when
the target or MC lacks regular horizon crossings. This reproduces the warned
circumpolar convention without pretending it is a strict geometrical solution.
A zero MC arc, an undefined right ascension, or a target outside the selected
Koch sector still fails. The option has no effect on other house systems.

A successful approximation reports `kResultFlagKochApprox` through the C++
`out_result_flags` pointer, or `TAIYIN_RESULT_FLAG_KOCH_APPROX` in the C ABI's
packed call result. Enabling the option alone does not set the flag or change
any strict solution. For strict-only placement, leave `options` at `0`.

The C ABI exposes the same three entry points with the `taiyin_` prefix and
the existing `taiyin_house_position_result_init()` initializer.

## Custom House Systems

House-system selection uses the extension registry rather than a hard-coded
switch in the public calculation path. A custom system can be installed with:

```cpp
bool my_houses(
    const HouseSystemDispatchData* data,
    double cusps_rad[12]
);

add_house_system_model(HouseSystemModelEntry(
    TAIYIN_HOUSE_SYSTEM_CUSTOM_START,
    &my_houses,
    TAIYIN_HOUSE_SYSTEM_PORPHYRY));
```

Custom IDs must be at least `TAIYIN_HOUSE_SYSTEM_CUSTOM_START`. Built-in and
existing IDs cannot be replaced. A fallback must already be registered, which
keeps fallback chains acyclic by construction. The callback receives normalized
ARMC, geodetic latitude, true obliquity, ASC, and MC. It returns `true` only
after filling all 12 finite tropical cusp longitudes in radians.
Callbacks may be invoked concurrently, and registered models cannot be removed;
their code must remain loaded and concurrency-safe for the remainder of the
process.

## Polar-Latitude Behavior

At high latitude, the raw horizon/ecliptic intersection can select the western
branch of the Ascendant. The supported systems apply the standard opposite-
branch correction before deriving their cusps, matching the conventional
Swiss-compatible Equal, Whole Sign, and Porphyry behavior. This is not a
Porphyry fallback.

Placidus and Koch are unavailable when
`abs(latitude) >= 90 degrees - true obliquity`. They use the documented
Porphyry fallback described above.
