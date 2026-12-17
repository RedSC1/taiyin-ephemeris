#include "taiyin/angle.h"
#include "taiyin/corrections.h"
#include "taiyin/coordinates.h"
#include "taiyin/geometry.h"
#include "taiyin/internal/ephemeris_catalog.h"
#include "taiyin/internal/ephemeris_file_loader.h"
#include "taiyin/internal/spk_catalog_discovery.h"
#include "taiyin/physical_constants.h"
#include "taiyin/time.h"
#include "taiyin/internal/spk.h"
#include "taiyin/dispatch.h"
#include "test_env.h"

#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

namespace {

const char* kDe441Path = taiyin_test::getenv_path("TAIYIN_DE441_PATH");
const char* kChironSpkPath = taiyin_test::getenv_path("TAIYIN_CHIRON_SPK_PATH");
const char* kJupiterSatellitesSpkPath = taiyin_test::getenv_path("TAIYIN_JUPITER_SATELLITES_SPK_PATH");
const char* kMainBeltAsteroidsSpkPath = taiyin_test::getenv_path("TAIYIN_MAIN_BELT_ASTEROIDS_SPK_PATH");
const char* kNearEarthAsteroidsSpkPath = taiyin_test::getenv_path("TAIYIN_NEAR_EARTH_ASTEROIDS_SPK_PATH");
const char* kNasaBspRoot = taiyin_test::getenv_path("TAIYIN_NASA_BSP_ROOT");
const double kSecondsPerDay = taiyin::SECONDS_PER_DAY;
const double kArcsecPerRadian = taiyin::TAIYIN_RAD_TO_ARCSEC;
const double kDegPerRadian = taiyin::TAIYIN_RAD_TO_DEG;
const double kArcsecPerDegree = 3600.0;

double tt_to_tdb_jd_fast(double jd_tt) {
    const double t = (jd_tt - taiyin::JD_J2000) / taiyin::DAYS_PER_JULIAN_CENTURY;
    const double tdb_minus_tt_seconds =
        0.001657 * std::sin(628.3076 * t + 6.2401)
        + 0.000022 * std::sin(575.3385 * t + 4.2970)
        + 0.000014 * std::sin(1256.6152 * t + 6.1969)
        + 0.000005 * std::sin(606.9777 * t + 4.0212)
        + 0.000005 * std::sin(52.9691 * t + 0.4444)
        + 0.000002 * std::sin(21.3299 * t + 5.5431)
        + 0.000010 * t * std::sin(628.3076 * t + 4.2490);
    return jd_tt + tdb_minus_tt_seconds / kSecondsPerDay;
}

taiyin::SplitJulianDate split_jd(double jd) {
    taiyin::SplitJulianDate out;
    if (!taiyin::split_julian_date_from_double(jd, &out)) {
        std::abort();
    }
    return out;
}

bool file_exists(const char* path) {
    if (!path) {
        return false;
    }
    std::ifstream file(path, std::ios::binary);
    return static_cast<bool>(file);
}

bool file_exists_string(const std::string& path) {
    return !path.empty() && file_exists(path.c_str());
}

std::string external_spk_path(const char* explicit_path, const char* relative_path) {
    if (explicit_path && explicit_path[0] != '\0') {
        return std::string(explicit_path);
    }
    if (!kNasaBspRoot || !relative_path || kNasaBspRoot[0] == '\0') {
        return std::string();
    }

    std::string path(kNasaBspRoot);
    if (!path.empty() && path[path.size() - 1] != '/') {
        path += "/";
    }
    path += relative_path;
    return path;
}

double abs_max3(double x, double y, double z) {
    return std::fmax(std::fabs(x), std::fmax(std::fabs(y), std::fabs(z)));
}

double max_position_diff_au(const taiyin::CartesianState& a, const taiyin::CartesianState& b) {
    return abs_max3(
        a.position_au.x - b.position_au.x,
        a.position_au.y - b.position_au.y,
        a.position_au.z - b.position_au.z);
}

double position_diff_norm_au(const taiyin::CartesianState& a, const taiyin::CartesianState& b) {
    const double dx = a.position_au.x - b.position_au.x;
    const double dy = a.position_au.y - b.position_au.y;
    const double dz = a.position_au.z - b.position_au.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

double position_norm_au(const taiyin::CartesianState& state) {
    const double x = state.position_au.x;
    const double y = state.position_au.y;
    const double z = state.position_au.z;
    return std::sqrt(x * x + y * y + z * z);
}

double angular_position_diff_arcsec(const taiyin::CartesianState& a, const taiyin::CartesianState& b) {
    const double ax = a.position_au.x;
    const double ay = a.position_au.y;
    const double az = a.position_au.z;
    const double bx = b.position_au.x;
    const double by = b.position_au.y;
    const double bz = b.position_au.z;
    const double an = std::sqrt(ax * ax + ay * ay + az * az);
    const double bn = std::sqrt(bx * bx + by * by + bz * bz);
    if (an == 0.0 || bn == 0.0) {
        return 0.0;
    }

    const double cx = ay * bz - az * by;
    const double cy = az * bx - ax * bz;
    const double cz = ax * by - ay * bx;
    const double cross_norm = std::sqrt(cx * cx + cy * cy + cz * cz);
    const double dot = ax * bx + ay * by + az * bz;
    return std::atan2(cross_norm, dot) * kArcsecPerRadian;
}

double max_velocity_diff_au_per_day(const taiyin::CartesianState& a, const taiyin::CartesianState& b) {
    return abs_max3(
        a.velocity_au_per_day.x - b.velocity_au_per_day.x,
        a.velocity_au_per_day.y - b.velocity_au_per_day.y,
        a.velocity_au_per_day.z - b.velocity_au_per_day.z);
}

double max_vector_diff(const taiyin::Vector3& a, const taiyin::Vector3& b) {
    return abs_max3(a.x - b.x, a.y - b.y, a.z - b.z);
}

double signed_degree_difference(double actual, double expected) {
    double diff = std::fmod(actual - expected + 180.0, 360.0);
    if (diff < 0.0) {
        diff += 360.0;
    }
    return diff - 180.0;
}

bool vector3_position_from_block(const taiyin::SplitJulianDate& jd_tdb, const void* data, taiyin::Vector3* out) {
    const taiyin::internal::CompiledEphemerisBlock* block =
        static_cast<const taiyin::internal::CompiledEphemerisBlock*>(data);
    return taiyin::internal::eval_compiled_ephemeris_block_position(jd_tdb, block, out);
}

bool vector3_velocity_from_block(const taiyin::SplitJulianDate& jd_tdb, const void* data, taiyin::Vector3* out) {
    const taiyin::internal::CompiledEphemerisBlock* block =
        static_cast<const taiyin::internal::CompiledEphemerisBlock*>(data);
    return taiyin::internal::eval_compiled_ephemeris_block_velocity(jd_tdb, block, out);
}

void expect_angle_arcsec_less(double actual_deg, double expected_deg, double limit_arcsec, const char* label) {
    const double diff_arcsec = signed_degree_difference(actual_deg, expected_deg) * kArcsecPerDegree;
    if (!(std::fabs(diff_arcsec) < limit_arcsec)) {
        std::fprintf(
            stderr,
            "%s too large: actual %.17g deg expected %.17g deg diff %.17g arcsec limit %.17g arcsec\n",
            label,
            actual_deg,
            expected_deg,
            diff_arcsec,
            limit_arcsec);
        assert(false);
    }
}

bool equatorial_ra_dec_degrees(const taiyin::Vector3& position, double* out_ra_deg, double* out_dec_deg) {
    if (!out_ra_deg || !out_dec_deg) {
        return false;
    }
    taiyin::EquatorialPositionVelocityAcceleration equatorial;
    const taiyin::Vector3 zero = { 0.0, 0.0, 0.0 };
    if (!taiyin::cartesian_position_velocity_acceleration_to_equatorial(position, zero, zero, &equatorial)) {
        return false;
    }
    *out_ra_deg = taiyin::normalize_degrees(equatorial.right_ascension_rad * kDegPerRadian);
    *out_dec_deg = equatorial.declination_rad * kDegPerRadian;
    return true;
}

void add_state(const taiyin::CartesianState& lhs, const taiyin::CartesianState& rhs, taiyin::CartesianState* out) {
    out->position_au.x = lhs.position_au.x + rhs.position_au.x;
    out->position_au.y = lhs.position_au.y + rhs.position_au.y;
    out->position_au.z = lhs.position_au.z + rhs.position_au.z;
    out->velocity_au_per_day.x = lhs.velocity_au_per_day.x + rhs.velocity_au_per_day.x;
    out->velocity_au_per_day.y = lhs.velocity_au_per_day.y + rhs.velocity_au_per_day.y;
    out->velocity_au_per_day.z = lhs.velocity_au_per_day.z + rhs.velocity_au_per_day.z;
}

void subtract_state(const taiyin::CartesianState& lhs, const taiyin::CartesianState& rhs, taiyin::CartesianState* out) {
    out->position_au.x = lhs.position_au.x - rhs.position_au.x;
    out->position_au.y = lhs.position_au.y - rhs.position_au.y;
    out->position_au.z = lhs.position_au.z - rhs.position_au.z;
    out->velocity_au_per_day.x = lhs.velocity_au_per_day.x - rhs.velocity_au_per_day.x;
    out->velocity_au_per_day.y = lhs.velocity_au_per_day.y - rhs.velocity_au_per_day.y;
    out->velocity_au_per_day.z = lhs.velocity_au_per_day.z - rhs.velocity_au_per_day.z;
}

void expect_true(bool value, const char* label) {
    if (!value) {
        std::fprintf(stderr, "expected true: %s\n", label);
        assert(false);
    }
}

void check_split_jd_segment_boundary_selection() {
    using taiyin::SplitJulianDate;
    using taiyin::add_seconds_to_split_jd;
    using taiyin::internal::SpkKernel;
    using taiyin::internal::SpkSegment;
    using taiyin::internal::find_spk_segment;

    constexpr double boundary_et_seconds = 4.0e11;
    SpkKernel kernel;
    SpkSegment before_segment;
    before_segment.start_et_seconds = boundary_et_seconds - 100.0;
    before_segment.end_et_seconds = boundary_et_seconds;
    before_segment.target_id = 499;
    before_segment.center_id = 0;
    before_segment.spk_type = 2;
    SpkSegment after_segment = before_segment;
    after_segment.start_et_seconds = boundary_et_seconds;
    after_segment.end_et_seconds = boundary_et_seconds + 100.0;
    kernel.index.segments.push_back(before_segment);
    kernel.index.segments.push_back(after_segment);

    SplitJulianDate boundary;
    expect_true(
        add_seconds_to_split_jd(
            taiyin::SPLIT_JD_J2000, boundary_et_seconds, &boundary),
        "construct distant SPK segment boundary");
    const SplitJulianDate just_before = boundary - 1.0e-10;
    const SplitJulianDate just_after = boundary + 1.0e-10;
    const double scalar_et_before = taiyin::days_between_split_jd(
        taiyin::SPLIT_JD_J2000, just_before) * taiyin::SECONDS_PER_DAY;
    const double scalar_et_after = taiyin::days_between_split_jd(
        taiyin::SPLIT_JD_J2000, just_after) * taiyin::SECONDS_PER_DAY;
    expect_true(
        scalar_et_before == scalar_et_after,
        "distant scalar ET loses the split boundary fraction");
    expect_true(
        find_spk_segment(kernel, 499, 0, just_before)
            == &kernel.index.segments[0],
        "split JD selects the segment before a distant boundary");
    expect_true(
        find_spk_segment(kernel, 499, 0, just_after)
            == &kernel.index.segments[1],
        "split JD selects the segment after a distant boundary");
}

void check_split_jd_record_boundary_selection() {
    using taiyin::SplitJulianDate;
    using taiyin::add_seconds_to_split_jd;
    using taiyin::internal::spk_fixed_record_scaled_time;
    using taiyin::internal::select_spk_fixed_record_index;

    constexpr double init_et_seconds = 4.0e11;
    constexpr double interval_seconds = 0.1;
    constexpr int boundary_record_index = 37;
    SplitJulianDate initial_epoch;
    expect_true(
        add_seconds_to_split_jd(
            taiyin::SPLIT_JD_J2000, init_et_seconds, &initial_epoch),
        "construct distant SPK record initial epoch");
    SplitJulianDate boundary;
    expect_true(
        add_seconds_to_split_jd(
            initial_epoch,
            boundary_record_index * interval_seconds,
            &boundary),
        "construct distant SPK record boundary");
    const SplitJulianDate just_before = boundary - 1.0e-10;
    const SplitJulianDate just_after = boundary + 1.0e-10;
    const double scalar_et_before = taiyin::days_between_split_jd(
        taiyin::SPLIT_JD_J2000, just_before) * taiyin::SECONDS_PER_DAY;
    const double scalar_et_after = taiyin::days_between_split_jd(
        taiyin::SPLIT_JD_J2000, just_after) * taiyin::SECONDS_PER_DAY;
    expect_true(
        scalar_et_before == scalar_et_after,
        "distant scalar ET loses the record boundary fraction");

    int selected = -1;
    expect_true(
        select_spk_fixed_record_index(
            init_et_seconds, interval_seconds, 100,
            scalar_et_before, &just_before, &selected),
        "select record before distant boundary");
    expect_true(
        selected == boundary_record_index - 1,
        "Split JD selects record before distant boundary");
    expect_true(
        select_spk_fixed_record_index(
            init_et_seconds, interval_seconds, 100,
            scalar_et_after, &just_after, &selected),
        "select record after distant boundary");
    expect_true(
        selected == boundary_record_index,
        "Split JD selects record after distant boundary");
    expect_true(
        select_spk_fixed_record_index(
            init_et_seconds, interval_seconds, 100,
            scalar_et_after, &boundary, &selected),
        "select record at distant boundary");
    expect_true(
        selected == boundary_record_index,
        "exact shared boundary deterministically selects the right record");

    double scaled_time = 0.0;
    expect_true(
        spk_fixed_record_scaled_time(
            init_et_seconds, interval_seconds,
            boundary_record_index, scalar_et_after,
            &boundary, &scaled_time),
        "evaluate type-20 scaled time at distant boundary");
    expect_true(
        std::fabs(scaled_time + 1.0) < 1e-8,
        "type-20 right record starts at normalized time minus one");
}

void expect_less(double actual, double limit, const char* label) {
    if (!(actual < limit)) {
        std::fprintf(stderr, "%s too large: actual %.17g limit %.17g\n", label, actual, limit);
        assert(false);
    }
}

void require_spk_test(bool ok, const char* label) {
    if (!ok) {
        std::fprintf(stderr, "SPK regression: %s\n", label);
        std::abort();
    }
}

// Cached and uncached evaluators can differ in the last few bits when the
// compiler fuses multiply-adds differently. This absolute budget is tiny
// relative to the synthetic records and far tighter than a wrong record.
constexpr double kSpkFixtureRoundoff = 1e-17;

std::vector<uint8_t> spk_fixture(int kind, double start, double end, const std::vector<double>& words) {
    const int first_word = 385;
    const int free_word = first_word + static_cast<int>(words.size());
    std::vector<uint8_t> bytes((3072 + words.size() * 8 + 1023) / 1024 * 1024, 0);
    const auto write_int = [&](size_t offset, int val) {
        for (int i = 0; i < 4; ++i) bytes[offset + i] = static_cast<uint8_t>(static_cast<uint32_t>(val) >> (i * 8));
    };
    const auto write_float = [&](size_t offset, double val) {
        uint64_t bits = 0;
        std::memcpy(&bits, &val, sizeof(bits));
        for (int i = 0; i < 8; ++i) bytes[offset + i] = static_cast<uint8_t>(bits >> (i * 8));
    };
    std::memcpy(bytes.data(), "DAF/SPK ", 8);
    std::memcpy(bytes.data() + 88, "LTL-IEEE", 8);
    write_int(8, 2);
    write_int(12, 6);
    write_int(76, 2);
    write_int(80, 2);
    write_int(84, free_word);
    write_float(1024 + 16, 1.0);
    write_float(1024 + 24, start);
    write_float(1024 + 32, end);
    write_int(1024 + 40, 4);
    write_int(1024 + 48, 1);
    write_int(1024 + 52, kind);
    write_int(1024 + 56, first_word);
    write_int(1024 + 60, free_word - 1);
    for (size_t i = 0; i < words.size(); ++i) write_float(3072 + 8 * i, words[i]);
    return bytes;
}

void check_cached_chebyshev_records() {
    using namespace taiyin;
    using namespace taiyin::internal;
    for (const int kind : {2, 3}) {
        // Three one-day records with distinguishable position and velocity
        // coefficients. The cache only needs the last two records.
        std::vector<double> words;
        for (int i = 0; i < 3; ++i) {
            words.insert(words.end(), {(i + 0.5) * kSecondsPerDay, 0.5 * kSecondsPerDay,
                100.0 + 20.0 * i, 2.0, 1.0, -200.0, -4.0, 2.0, 300.0, 6.0, 3.0});
            if (kind == 3) {
                words.insert(words.end(), {0.125 + i, 0.25, 0.125, -0.5, 0.0, 0.25, 0.75, -0.25, 0.5});
            }
        }
        words.insert(words.end(), {0.0, kSecondsPerDay, kind == 2 ? 11.0 : 20.0, 3.0});
        const auto file = spk_fixture(kind, 0.0, 3 * kSecondsPerDay, words);
        SpkKernel* kernel = nullptr;
        SpkEphemerisData* compiled = nullptr;
        require_spk_test(compile_spk_kernel_from_memory(file.data(), file.size(), &kernel),
            "open Chebyshev fixture");
        require_spk_test(compile_spk_ephemeris_data_from_kernel(*kernel, 4, 0, JD_J2000 + 1.25,
            JD_J2000 + 2.75, &compiled), "compile a window crossing the second record boundary");
        StorageEphemerisBlock storage;
        CompiledEphemerisBlock block;
        require_spk_test(compile_spk_ephemeris_block_from_kernel(*kernel, 4, 0, JD_J2000 + 1.25,
            JD_J2000 + 2.75, &storage)
            && get_compiled_block_from_storage(&storage, 4, &block)
            && block.position_velocity, "cached SPK exposes one position/velocity callback");
        const SplitJulianDate seam = SPLIT_JD_J2000 + 2.0;
        for (double dt : {-1e-6, 0.0, 1e-6}) {
            const auto t = seam + dt / kSecondsPerDay;
            const double et = days_between_split_jd(SPLIT_JD_J2000, t) * kSecondsPerDay;
            const auto* segment = find_spk_segment(*kernel, 4, 0, t);
            CartesianState direct, cached;
            require_spk_test(segment && eval_spk_segment(*kernel, *segment, et, &t, true, &direct),
                "evaluate uncached Chebyshev record");
            require_spk_test(calc_spk_state(t, compiled, &cached), "evaluate cached Chebyshev record");
            require_spk_test(max_position_diff_au(direct, cached) < kSpkFixtureRoundoff
                && max_velocity_diff_au_per_day(direct, cached) < kSpkFixtureRoundoff
                && max_vector_diff(direct.acceleration_au_per_day2,
                    cached.acceleration_au_per_day2) < kSpkFixtureRoundoff,
                "cached Type 2/3 matches the original record before, at and after its boundary");
            const double expected_x = dt < 0.0 ? 123.0 : 139.0;
            require_spk_test(std::fabs(cached.position_au.x * TAIYIN_AU_KM - expected_x) < 1e-8,
                "exact boundary uses the right record");
            const uint32_t p = EPHEMERIS_BLOCK_COMPONENT_POSITION;
            const uint32_t v = EPHEMERIS_BLOCK_COMPONENT_VELOCITY;
            const uint32_t a = EPHEMERIS_BLOCK_COMPONENT_ACCELERATION;
            for (const uint32_t fields : {p, p | v, v, a, p | v | a}) {
                CartesianState selected;
                require_spk_test(eval_compiled_ephemeris_block_components(t, &block, fields, &selected),
                    "evaluate only requested SPK components");
                const auto matches = [](bool requested, Vector3 actual, Vector3 full) {
                    return requested ? max_vector_diff(actual, full) < kSpkFixtureRoundoff
                        : actual.x == 0.0 && actual.y == 0.0 && actual.z == 0.0;
                };
                require_spk_test(matches(fields & p, selected.position_au, cached.position_au)
                    && matches(fields & v, selected.velocity_au_per_day, cached.velocity_au_per_day)
                    && matches(fields & a, selected.acceleration_au_per_day2, cached.acceleration_au_per_day2),
                    "SPK component callback matches the full evaluation and clears other fields");
            }
        }
        destroy_storage_ephemeris_block(&storage);
        spk_ephemeris_data_destroy(compiled);
        spk_kernel_destroy(kernel);
    }
}

void check_cached_direct_edge_priority() {
    using namespace taiyin;
    using namespace taiyin::internal;
    SpkEphemerisData data;
    data.target_id = 4;
    data.center_id = 0;
    data.jd_tdb_start = JD_J2000;
    data.jd_tdb_end = JD_J2000 + 1.0;
    const auto add_edge = [&](int target, int center, double end, double x) {
        SpkCompiledSegment segment;
        segment.target_id = target;
        segment.center_id = center;
        segment.spk_type = 2;
        segment.end_et_seconds = end;
        segment.interval_seconds = kSecondsPerDay;
        segment.record_count = 1;
        segment.record_size_doubles = 5;
        segment.record_offset = data.double_pool.size();
        data.double_pool.insert(data.double_pool.end(),
            {0.5 * kSecondsPerDay, 0.5 * kSecondsPerDay, x, 0.0, 0.0});
        data.segments.push_back(segment);
    };
    add_edge(4, 3, kSecondsPerDay, 200.0);
    add_edge(3, 0, kSecondsPerDay, 300.0);       // Earlier, but indirect.
    add_edge(0, 4, 0.5 * kSecondsPerDay, 10.0); // Earlier covering direct edge, reversed.
    add_edge(4, 0, kSecondsPerDay, 20.0);
    const auto check = [&](double offset, double expected) {
        CartesianState state;
        require_spk_test(calc_spk_state(SPLIT_JD_J2000 + offset, &data, &state)
            && std::fabs(state.position_au.x * TAIYIN_AU_KM - expected) < 1e-12,
            "SPK direct edge preserves the original shortest-path priority");
    };
    check(0.25, -10.0);
    check(0.5, -10.0);
    check(0.75, 20.0);
    data.segments[2].record_offset = data.double_pool.size();
    CartesianState state;
    require_spk_test(!calc_spk_state(SPLIT_JD_J2000 + 0.25, &data, &state),
        "failed selected SPK direct edge does not retry another path");
}

void check_type20_layout_and_split_epoch() {
    using namespace taiyin;
    using namespace taiyin::internal;
    // Distinct components detect any attempt to read all midpoint positions
    // from the end. The discontinuity distinguishes the two record choices.
    const SplitJulianDate init(3000000, 0.123456789);
    const double start = days_between_split_jd(SPLIT_JD_J2000, init) * kSecondsPerDay;
    const auto file = spk_fixture(20, start - 0.001, start + 2 * kSecondsPerDay + 0.001, {
        1, 2, 3, 100, -2, -3, 4, 20, 0.5, 0, 0, 300,
        1, 2, 3, 200, -2, -3, 4, 40, 0.5, 0, 0, 600,
        1000, kSecondsPerDay, 3000000, 0.123456789, 1, 12, 2,
    });
    SpkKernel* kernel = nullptr;
    require_spk_test(compile_spk_kernel_from_memory(file.data(), file.size(), &kernel), "open Type 20 fixture");
    SpkEphemerisData* compiled = nullptr;
    require_spk_test(compile_spk_ephemeris_data_from_kernel(*kernel, 4, 0, 3000000.25, 3000001.75,
        &compiled), "compile Type 20 fixture");
    const auto check = [&](const SplitJulianDate& tt, double expected_x, bool midpoint) {
        const SpkSegment* s = find_spk_segment(*kernel, 4, 0, tt);
        double et = days_between_split_jd(SPLIT_JD_J2000, tt) * kSecondsPerDay;
        CartesianState direct, cached;
        require_spk_test(s && eval_spk_segment(*kernel, *s, et, &tt, true, &direct), "evaluate direct Type 20");
        require_spk_test(calc_spk_state(tt, compiled, &cached), "evaluate compiled Type 20");
        require_spk_test(max_position_diff_au(direct, cached) < kSpkFixtureRoundoff
            && max_velocity_diff_au_per_day(direct, cached) < kSpkFixtureRoundoff
            && max_vector_diff(direct.acceleration_au_per_day2,
                cached.acceleration_au_per_day2) < kSpkFixtureRoundoff,
            "Type 20 direct/compiled agree");
        require_spk_test(std::fabs(direct.position_au.x * TAIYIN_AU_KM - expected_x) < 1e-6, "Type 20 position X");
        if (midpoint) {
            require_spk_test(std::fabs(direct.position_au.y * TAIYIN_AU_KM - 20000) < 1e-9
                && std::fabs(direct.position_au.z * TAIYIN_AU_KM - 300000) < 1e-9, "Type 20 midpoint Y/Z");
            require_spk_test(std::fabs(direct.velocity_au_per_day.y * TAIYIN_AU_KM + 6000) < 1e-9, "Type 20 velocity scale");
            require_spk_test(std::fabs(direct.acceleration_au_per_day2.x * TAIYIN_AU_KM - 4000) < 1e-9,
                "Type 20 acceleration scale");
        }
    };
    check(init + 0.5, 100000.0, true);
    // +/- one microsecond is smaller than the scalar ET ULP here.
    const SplitJulianDate seam = init + 1.0;
    check(seam - 1e-6 / kSecondsPerDay, 100500.0, false);
    check(seam, 200500.0, false);
    check(seam + 1e-6 / kSecondsPerDay, 200500.0, false);
    spk_ephemeris_data_destroy(compiled);
    spk_kernel_destroy(kernel);
}

void check_type21_epoch_tags() {
    using namespace taiyin;
    using namespace taiyin::internal;
    const int maxdim = 15;
    const int words = 4 * maxdim + 11;
    const double base = (7000000.0 - JD_J2000) * kSecondsPerDay;
    for (const int count : {100, 101}) {
        std::vector<double> payload(static_cast<size_t>(count) * words, 0.0);
        for (int i = 0; i < count; ++i) {
            double* record = payload.data() + i * words;
            record[0] = base + (i + 1) * 864.0;
            record[maxdim + 1] = (i + 1) * 1000.0;
            record[maxdim + 4] = (i + 1) * 0.125;  // Nonzero Y velocity, distinct in each record.
            record[4 * maxdim + 7] = 2.0;
            for (int j = 0; j < 3; ++j) record[4 * maxdim + 8 + j] = 1.0;
        }
        for (int i = 1; i <= count; ++i) payload.push_back(base + i * 864.0);
        payload.push_back(base + 86400.0);  // epoch directory: record 100
        payload.push_back(maxdim);
        payload.push_back(count);
        const auto file = spk_fixture(21, base, base + count * 864.0, payload);
        SpkKernel* kernel = nullptr;
        require_spk_test(compile_spk_kernel_from_memory(file.data(), file.size(), &kernel), "open Type 21 fixture");
        SpkEphemerisData* compiled = nullptr;
        require_spk_test(compile_spk_ephemeris_data_from_kernel(*kernel, 4, 0, 7000000.5,
            count == 101 ? 7000001.005 : 7000001.0, &compiled), "compile Type 21 fixture");
        const auto check = [&](const SplitJulianDate& tt, double x) {
            const double et = days_between_split_jd(SPLIT_JD_J2000, tt) * kSecondsPerDay;
            const SpkSegment* s = find_spk_segment(*kernel, 4, 0, tt);
            CartesianState direct, cached;
            require_spk_test(s && eval_spk_segment(*kernel, *s, et, &tt, true, &direct), "evaluate Type 21 split tag");
            require_spk_test(std::fabs(direct.position_au.x * TAIYIN_AU_KM - x) < 1e-8, "Type 21 direct record choice");
            require_spk_test(calc_spk_state(tt, compiled, &cached), "evaluate Type 21 compiled tag");
            require_spk_test(max_position_diff_au(cached, direct) < kSpkFixtureRoundoff
                && max_velocity_diff_au_per_day(cached, direct) < kSpkFixtureRoundoff,
                "Type 21 compiled record choice");
        };
        const SplitJulianDate tag(7000001, 0.0);
        check(tag - 1e-6 / kSecondsPerDay, 100000.0);
        check(tag, 100000.0);
        if (count == 101) {
            check(tag + 1e-6 / kSecondsPerDay, 101000.0);
        }
        spk_ephemeris_data_destroy(compiled);
        spk_kernel_destroy(kernel);
    }
}

const taiyin::internal::EphemerisBlockDescriptor* find_descriptor_covering(
    const std::vector<taiyin::internal::EphemerisBlockDescriptor>& descriptors,
    int target_id,
    int center_id,
    double jd_tdb
) {
    for (size_t i = 0; i < descriptors.size(); ++i) {
        const taiyin::internal::EphemerisBlockDescriptor& descriptor = descriptors[i];
        if (descriptor.target_id == target_id
            && descriptor.center_id == center_id
            && jd_tdb >= descriptor.jd_tdb_start
            && jd_tdb < descriptor.jd_tdb_end) {
            return &descriptor;
        }
    }
    return 0;
}

void expect_spk_descriptor_covering(
    const std::vector<taiyin::internal::EphemerisBlockDescriptor>& descriptors,
    const std::string& path,
    int target_id,
    int center_id,
    double jd_tdb,
    const char* label
) {
    const taiyin::internal::EphemerisBlockDescriptor* descriptor =
        find_descriptor_covering(descriptors, target_id, center_id, jd_tdb);
    if (!descriptor) {
        std::fprintf(stderr, "missing SPK discovery descriptor: %s target %d center %d jd %.17g\n", label, target_id, center_id, jd_tdb);
        assert(false);
    }
    expect_true(descriptor->method_id == taiyin::internal::SPK_METHOD_ID, label);
    expect_true(descriptor->format == taiyin::internal::EphemerisBlockFormat::Spk, label);
    expect_true(descriptor->frame == taiyin::internal::EphemerisFrame::IcrfJ2000Equatorial, label);
    expect_true(descriptor->path == path, label);
}

void expect_spk_catalog_candidate(
    const std::vector<taiyin::internal::EphemerisBlockDescriptor>& descriptors,
    int target_id,
    int center_id,
    double jd_tdb,
    const char* label
) {
    taiyin::internal::EphemerisBlockCatalog catalog;
    for (size_t i = 0; i < descriptors.size(); ++i) {
        expect_true(catalog.add(descriptors[i]), "add SPK descriptor to catalog");
    }

    taiyin::internal::EphemerisBlockQuery query;
    query.target_id = target_id;
    query.center_id = center_id;
    query.frame = taiyin::internal::EphemerisFrame::IcrfJ2000Equatorial;
    query.jd_tdb = split_jd(jd_tdb);

    std::vector<taiyin::internal::EphemerisBlockDescriptor> candidates;
    expect_true(
        catalog.find_method_candidates(query, taiyin::internal::SPK_METHOD_ID, &candidates),
        label);
    expect_true(!candidates.empty(), label);
    for (size_t i = 0; i < candidates.size(); ++i) {
        expect_true(candidates[i].target_id == target_id, label);
        expect_true(candidates[i].center_id == center_id, label);
        expect_true(candidates[i].method_id == taiyin::internal::SPK_METHOD_ID, label);
        expect_true(candidates[i].jd_tdb_start <= jd_tdb && jd_tdb < candidates[i].jd_tdb_end, label);
    }
}

void check_spk_ephemeris_block_range_gate() {
    using taiyin::CartesianState;
    using taiyin::internal::CompiledEphemerisBlock;
    using taiyin::internal::SpkEphemerisData;
    using taiyin::internal::StorageEphemerisBlock;
    using taiyin::internal::compile_spk_ephemeris_data_from_file;
    using taiyin::internal::compile_spk_ephemeris_block_from_file;
    using taiyin::internal::destroy_storage_ephemeris_block;
    using taiyin::internal::get_compiled_block_from_storage;
    using taiyin::internal::eval_compiled_ephemeris_block;
    using taiyin::internal::spk_ephemeris_data_destroy;

    if (!file_exists(kDe441Path)) {
        std::printf("skipping SPK block range gate check; local DE441 is absent\n");
        return;
    }

    const double jd = 2451600.0;
    const double range_start_jd = tt_to_tdb_jd_fast(jd - 1.0);
    const double range_end_jd = tt_to_tdb_jd_fast(jd + 1.0);
    SpkEphemerisData* data = 0;
    expect_true(
        compile_spk_ephemeris_data_from_file(
            kDe441Path, 2, 10,
            range_start_jd, range_end_jd, &data),
        "compile range-limited SPK data");
    const double range_start_et =
        (range_start_jd - taiyin::JD_J2000) * taiyin::SECONDS_PER_DAY;
    const double range_end_et =
        (range_end_jd - taiyin::JD_J2000) * taiyin::SECONDS_PER_DAY;
    expect_true(!data->segments.empty(), "range-limited SPK data has segments");
    for (size_t i = 0; i < data->segments.size(); ++i) {
        expect_true(
            data->segments[i].start_et_seconds >= range_start_et,
            "guard records do not expand compiled coverage before request");
        expect_true(
            data->segments[i].end_et_seconds <= range_end_et,
            "guard records do not expand compiled coverage after request");
    }
    spk_ephemeris_data_destroy(data);

    StorageEphemerisBlock storage;
    expect_true(
        compile_spk_ephemeris_block_from_file(
            kDe441Path,
            2,
            10,
            range_start_jd,
            range_end_jd,
            &storage),
        "compile range-limited SPK block");
    CompiledEphemerisBlock block;
    get_compiled_block_from_storage(&storage, 0, &block);

    CartesianState state;
    expect_true(eval_compiled_ephemeris_block(split_jd(tt_to_tdb_jd_fast(jd)), &block, &state), "eval inside SPK block range");
    expect_true(!eval_compiled_ephemeris_block(split_jd(tt_to_tdb_jd_fast(jd + 2.0)), &block, &state), "reject outside SPK block range");
    destroy_storage_ephemeris_block(&storage);

    expect_true(
        !compile_spk_ephemeris_block_from_file(
            kDe441Path,
            2,
            10,
            9000000.0,
            9000001.0,
            &storage),
        "reject uncovered SPK compile range");
}

void check_chiron_type21_reference() {
    using taiyin::CartesianState;
    using taiyin::internal::CompiledEphemerisBlock;
    using taiyin::internal::StorageEphemerisBlock;
    using taiyin::internal::SpkEphemerisData;
    using taiyin::internal::calc_spk_state;
    using taiyin::internal::compile_spk_ephemeris_block_from_file;
    using taiyin::internal::compile_spk_ephemeris_data_from_file;
    using taiyin::internal::compile_spk_ephemeris_data_from_source;
    using taiyin::internal::destroy_storage_ephemeris_block;
    using taiyin::internal::get_compiled_block_from_storage;
    using taiyin::internal::eval_compiled_ephemeris_block_acceleration;
    using taiyin::internal::read_file_bytes;
    using taiyin::internal::SpkByteSource;
    using taiyin::internal::spk_ephemeris_data_destroy;

    if (!file_exists(kChironSpkPath)) {
        std::printf("skipping Chiron Type 21 reference check; local BSP is absent\n");
        return;
    }

    const double jd = 2451600.0;
    SpkEphemerisData* data = 0;
    expect_true(
        compile_spk_ephemeris_data_from_file(
            kChironSpkPath,
            20002060,
            10,
            tt_to_tdb_jd_fast(jd - 1.0),
            tt_to_tdb_jd_fast(jd + 1.0),
            &data),
        "compile chiron spk");

    CartesianState actual;
    expect_true(calc_spk_state(split_jd(tt_to_tdb_jd_fast(jd)), data, &actual), "eval chiron type 21");

    CartesianState expected;
    expected.position_au.x = -3.2545787394774681;
    expected.position_au.y = -8.8707642969652571;
    expected.position_au.z = -2.9799434571876002;
    expected.velocity_au_per_day.x = 0.0050283991128627307;
    expected.velocity_au_per_day.y = -0.003477840204792592;
    expected.velocity_au_per_day.z = -0.00077572311613640992;

    expect_less(max_position_diff_au(actual, expected), 1e-15, "chiron type 21 reference position diff au");
    expect_less(max_velocity_diff_au_per_day(actual, expected), 1e-15, "chiron type 21 reference velocity diff au/day");
    spk_ephemeris_data_destroy(data);

    StorageEphemerisBlock chiron_storage;
    expect_true(
        compile_spk_ephemeris_block_from_file(
            kChironSpkPath,
            20002060,
            10,
            tt_to_tdb_jd_fast(jd - 1.0),
            tt_to_tdb_jd_fast(jd + 1.0),
            &chiron_storage),
        "compile chiron type 21 block");
    CompiledEphemerisBlock chiron_block;
    get_compiled_block_from_storage(&chiron_storage, 0, &chiron_block);
    expect_true(chiron_block.position != 0, "chiron type 21 block exposes position");
    expect_true(chiron_block.velocity != 0, "chiron type 21 block exposes velocity");
    expect_true(chiron_block.acceleration != 0, "chiron type 21 block exposes acceleration");
    taiyin::Vector3 acceleration;
    taiyin::Vector3 velocity_before;
    taiyin::Vector3 velocity_after;
    expect_true(
        eval_compiled_ephemeris_block_acceleration(split_jd(tt_to_tdb_jd_fast(jd)), &chiron_block, &acceleration),
        "chiron type 21 acceleration available");
    expect_true(std::isfinite(acceleration.x) && std::isfinite(acceleration.y) && std::isfinite(acceleration.z), "chiron type 21 acceleration finite");
    expect_true(abs_max3(acceleration.x, acceleration.y, acceleration.z) > 0.0, "chiron type 21 acceleration nonzero");
    const double h = 1e-3;
    expect_true(
        taiyin::internal::eval_compiled_ephemeris_block_velocity(split_jd(tt_to_tdb_jd_fast(jd) - h), &chiron_block, &velocity_before),
        "chiron type 21 velocity before acceleration check");
    expect_true(
        taiyin::internal::eval_compiled_ephemeris_block_velocity(split_jd(tt_to_tdb_jd_fast(jd) + h), &chiron_block, &velocity_after),
        "chiron type 21 velocity after acceleration check");
    taiyin::Vector3 finite_difference_acceleration;
    finite_difference_acceleration.x = (velocity_after.x - velocity_before.x) / (2.0 * h);
    finite_difference_acceleration.y = (velocity_after.y - velocity_before.y) / (2.0 * h);
    finite_difference_acceleration.z = (velocity_after.z - velocity_before.z) / (2.0 * h);
    expect_less(max_vector_diff(acceleration, finite_difference_acceleration), 1e-10, "chiron type 21 acceleration finite-difference fallback");
    destroy_storage_ephemeris_block(&chiron_storage);

    std::vector<uint8_t> bytes;
    expect_true(read_file_bytes(kChironSpkPath, &bytes), "read chiron spk bytes");

    struct TestMemorySource {
        const uint8_t* bytes;
        size_t byte_count;
    } source_state = { &bytes[0], bytes.size() };
    SpkByteSource source;
    source.user_data = &source_state;
    source.byte_count = bytes.size();
    source.read = [](const void* user_data, uint64_t offset, void* out, size_t byte_count) -> bool {
        const TestMemorySource* state = static_cast<const TestMemorySource*>(user_data);
        if (!state || !state->bytes || !out || offset > state->byte_count || byte_count > state->byte_count - offset) {
            return false;
        }
        std::memcpy(out, state->bytes + static_cast<size_t>(offset), byte_count);
        return true;
    };
    source.destroy = 0;

    SpkEphemerisData* source_data = 0;
    expect_true(
        compile_spk_ephemeris_data_from_source(
            source,
            20002060,
            10,
            tt_to_tdb_jd_fast(jd - 1.0),
            tt_to_tdb_jd_fast(jd + 1.0),
            &source_data),
        "compile chiron spk ephemeris from source range");
    bytes.clear();
    bytes.shrink_to_fit();
    expect_true(calc_spk_state(split_jd(tt_to_tdb_jd_fast(jd)), source_data, &actual), "eval chiron source range");
    expect_less(max_position_diff_au(actual, expected), 1e-15, "chiron source range position diff au");
    expect_less(max_velocity_diff_au_per_day(actual, expected), 1e-15, "chiron source range velocity diff au/day");
    spk_ephemeris_data_destroy(source_data);
}

void check_de441_mars_baked_geometric_oracle() {
    using taiyin::CartesianState;
    using taiyin::internal::CompiledEphemerisBlock;
    using taiyin::internal::StorageEphemerisBlock;
    using taiyin::internal::compile_spk_ephemeris_block_from_file;
    using taiyin::internal::destroy_storage_ephemeris_block;
    using taiyin::internal::get_compiled_block_from_storage;
    using taiyin::internal::eval_compiled_ephemeris_block;

    if (!file_exists(kDe441Path)) {
        std::printf("skipping Mars DE441 baked oracle check; local DE441 is absent\n");
        return;
    }

    const double jd_tdb = 2460310.5;
    const double start = jd_tdb - 1.0;
    const double end = jd_tdb + 1.0;

    StorageEphemerisBlock mars_helio_storage;
    expect_true(
        compile_spk_ephemeris_block_from_file(kDe441Path, 4, 10, start, end, &mars_helio_storage),
        "compile Mars barycenter heliocentric DE441 block");
    CompiledEphemerisBlock mars_heliocentric_block;
    get_compiled_block_from_storage(&mars_helio_storage, 0, &mars_heliocentric_block);

    CartesianState mars_heliocentric;
    expect_true(eval_compiled_ephemeris_block(split_jd(jd_tdb), &mars_heliocentric_block, &mars_heliocentric), "eval Mars heliocentric DE441 oracle");

    CartesianState expected_mars_heliocentric;
    expected_mars_heliocentric.position_au.x = -2.933582835667315e-01;
    expected_mars_heliocentric.position_au.y = -1.322144774524523e+00;
    expected_mars_heliocentric.position_au.z = -5.985235358958640e-01;
    expected_mars_heliocentric.velocity_au_per_day.x = 1.424344749869245e-02;
    expected_mars_heliocentric.velocity_au_per_day.y = -1.290365309495894e-03;
    expected_mars_heliocentric.velocity_au_per_day.z = -9.761546574392497e-04;

    expect_less(max_position_diff_au(mars_heliocentric, expected_mars_heliocentric), 1e-12, "Mars heliocentric baked position oracle diff au");
    expect_less(max_velocity_diff_au_per_day(mars_heliocentric, expected_mars_heliocentric), 1e-10, "Mars heliocentric baked velocity oracle diff au/day");
    destroy_storage_ephemeris_block(&mars_helio_storage);

    StorageEphemerisBlock mars_geo_storage;
    expect_true(
        compile_spk_ephemeris_block_from_file(kDe441Path, 4, 399, start, end, &mars_geo_storage),
        "compile Mars barycenter geocentric DE441 block");
    CompiledEphemerisBlock mars_geocentric_block;
    get_compiled_block_from_storage(&mars_geo_storage, 0, &mars_geocentric_block);

    CartesianState mars_geocentric;
    expect_true(eval_compiled_ephemeris_block(split_jd(jd_tdb), &mars_geocentric_block, &mars_geocentric), "eval Mars geocentric DE441 oracle");

    CartesianState expected_mars_geocentric;
    expected_mars_geocentric.position_au.x = -0.1275070375325599;
    expected_mars_geocentric.position_au.y = -2.2114184754713575;
    expected_mars_geocentric.position_au.z = -0.98401101623457532;
    expected_mars_geocentric.velocity_au_per_day.x = 0.031478334918838988;
    expected_mars_geocentric.velocity_au_per_day.y = 0.0014262630529658089;
    expected_mars_geocentric.velocity_au_per_day.z = 0.00020090242227411344;

    expect_less(max_position_diff_au(mars_geocentric, expected_mars_geocentric), 1e-12, "Mars geocentric baked position oracle diff au");
    expect_less(max_velocity_diff_au_per_day(mars_geocentric, expected_mars_geocentric), 1e-10, "Mars geocentric baked velocity oracle diff au/day");
    destroy_storage_ephemeris_block(&mars_geo_storage);
}

void check_de441_mars_horizons_apparent_oracle() {
    using taiyin::CartesianState;
    using taiyin::Matrix3x3;
    using taiyin::NutationAngles;
    using taiyin::Vector3;
    using taiyin::internal::CompiledEphemerisBlock;
    using taiyin::internal::StorageEphemerisBlock;
    using taiyin::internal::compile_spk_ephemeris_block_from_file;
    using taiyin::internal::destroy_storage_ephemeris_block;
    using taiyin::internal::get_compiled_block_from_storage;
    using taiyin::internal::eval_compiled_ephemeris_block;
    using taiyin::internal::eval_compiled_ephemeris_block_acceleration;

    if (!file_exists(kDe441Path)) {
        std::printf("skipping Mars Horizons apparent oracle check; local DE441 is absent\n");
        return;
    }

    const double jd_tt = 2460310.50080074091;  // 2024-01-01T00:00:00Z plus Delta T used by Horizons fixture.
    const double jd_tdb = tt_to_tdb_jd_fast(jd_tt);
    const double start = jd_tdb - 2.0;
    const double end = jd_tdb + 2.0;
    const double nasa_astrometric_ra_deg = 266.695537368;
    const double nasa_astrometric_dec_deg = -23.952038314;
    const double nasa_apparent_ra_deg = 267.054418704;
    const double nasa_apparent_dec_deg = -23.961388660;

    StorageEphemerisBlock mars_storage;
    StorageEphemerisBlock earth_helio_storage;
    StorageEphemerisBlock earth_bary_storage;
    expect_true(
        compile_spk_ephemeris_block_from_file(kDe441Path, 4, 10, start, end, &mars_storage),
        "compile Mars heliocentric block for Horizons apparent oracle");
    expect_true(
        compile_spk_ephemeris_block_from_file(kDe441Path, 399, 10, start, end, &earth_helio_storage),
        "compile Earth heliocentric block for Horizons apparent oracle");
    expect_true(
        compile_spk_ephemeris_block_from_file(kDe441Path, 399, 0, start, end, &earth_bary_storage),
        "compile Earth barycentric block for Horizons apparent oracle");
    CompiledEphemerisBlock mars_heliocentric;
    CompiledEphemerisBlock earth_heliocentric;
    CompiledEphemerisBlock earth_barycentric;
    get_compiled_block_from_storage(&mars_storage, 0, &mars_heliocentric);
    get_compiled_block_from_storage(&earth_helio_storage, 0, &earth_heliocentric);
    get_compiled_block_from_storage(&earth_bary_storage, 0, &earth_barycentric);

    CartesianState earth_helio_state;
    CartesianState earth_bary_state;
    expect_true(eval_compiled_ephemeris_block(split_jd(jd_tdb), &earth_heliocentric, &earth_helio_state), "eval Earth heliocentric state");
    expect_true(eval_compiled_ephemeris_block(split_jd(jd_tdb), &earth_barycentric, &earth_bary_state), "eval Earth barycentric state");

    Vector3 astrometric_position;
    Vector3 astrometric_velocity;
    Vector3 retarded_mars_position;
    Vector3 retarded_mars_velocity;
    double light_time_days = 0.0;
    double light_time_rate = 0.0;
    expect_true(
        taiyin::solve_light_time_velocity(
            split_jd(jd_tdb),
            earth_helio_state.position_au,
            earth_helio_state.velocity_au_per_day,
            vector3_position_from_block,
            vector3_velocity_from_block,
            &mars_heliocentric,
            taiyin::TAIYIN_LIGHT_TIME_DAYS_PER_AU,
            8,
            1e-14,
            &astrometric_position,
            &astrometric_velocity,
            &light_time_days,
            &light_time_rate,
            &retarded_mars_position,
            &retarded_mars_velocity),
        "solve Mars light time for Horizons astrometric oracle");

    double astrometric_ra_deg = 0.0;
    double astrometric_dec_deg = 0.0;
    expect_true(
        equatorial_ra_dec_degrees(astrometric_position, &astrometric_ra_deg, &astrometric_dec_deg),
        "convert Mars astrometric position to RA/Dec");
    expect_angle_arcsec_less(astrometric_ra_deg, nasa_astrometric_ra_deg, 0.02, "Mars Horizons astrometric RA");
    expect_angle_arcsec_less(astrometric_dec_deg, nasa_astrometric_dec_deg, 0.02, "Mars Horizons astrometric Dec");

    Vector3 apparent_position = astrometric_position;
    Vector3 apparent_velocity = astrometric_velocity;
    const Vector3 zero = { 0.0, 0.0, 0.0 };
    expect_true(
        taiyin::apply_gravitational_deflection_from_body(
            apparent_position,
            apparent_velocity,
            earth_helio_state.position_au,
            earth_helio_state.velocity_au_per_day,
            zero,
            zero,
            astrometric_position,
            astrometric_velocity,
            taiyin::TAIYIN_SOLAR_SCHWARZSCHILD_RADIUS_AU,
            taiyin::TAIYIN_SOLAR_DEFLECTION_LIMIT,
            &apparent_position,
            &apparent_velocity),
        "apply Mars solar gravitational deflection for Horizons apparent oracle");

    Vector3 earth_barycentric_acceleration;
    expect_true(
        eval_compiled_ephemeris_block_acceleration(split_jd(jd_tdb), &earth_barycentric, &earth_barycentric_acceleration),
        "eval Earth barycentric acceleration for annual aberration");
    expect_true(
        taiyin::apply_annual_aberration(
            apparent_position,
            apparent_velocity,
            earth_helio_state.position_au,
            earth_helio_state.velocity_au_per_day,
            earth_bary_state.velocity_au_per_day,
            earth_barycentric_acceleration,
            taiyin::TAIYIN_LIGHT_TIME_DAYS_PER_AU,
            taiyin::TAIYIN_SOLAR_SCHWARZSCHILD_RADIUS_AU,
            &apparent_position,
            &apparent_velocity),
        "apply Mars annual aberration for Horizons apparent oracle");

    Matrix3x3 precession;
    NutationAngles nutation;
    expect_true(
        taiyin::vondrak2011_precession_matrix(split_jd(jd_tt), &precession),
        "Mars apparent precession succeeds");
    expect_true(
        taiyin::iau2000b_nutation(split_jd(jd_tt), &nutation),
        "Mars apparent nutation succeeds");
    const Matrix3x3 true_equator = taiyin::matrix3x3_multiply(taiyin::nutation_matrix(nutation), precession);
    const Vector3 true_equator_position = taiyin::matrix3x3_multiply_vector(true_equator, apparent_position);

    double apparent_ra_deg = 0.0;
    double apparent_dec_deg = 0.0;
    expect_true(
        equatorial_ra_dec_degrees(true_equator_position, &apparent_ra_deg, &apparent_dec_deg),
        "convert Mars apparent position to RA/Dec");
    const double astrometric_ra_error_arcsec =
        signed_degree_difference(astrometric_ra_deg, nasa_astrometric_ra_deg) * kArcsecPerDegree;
    const double astrometric_dec_error_arcsec =
        (astrometric_dec_deg - nasa_astrometric_dec_deg) * kArcsecPerDegree;
    const double apparent_ra_error_arcsec =
        signed_degree_difference(apparent_ra_deg, nasa_apparent_ra_deg) * kArcsecPerDegree;
    const double apparent_dec_error_arcsec =
        (apparent_dec_deg - nasa_apparent_dec_deg) * kArcsecPerDegree;
    std::printf(
        "mars Horizons oracle diff: astrometric dRA %.6f arcsec dDec %.6f arcsec, apparent dRA %.6f arcsec dDec %.6f arcsec\n",
        astrometric_ra_error_arcsec,
        astrometric_dec_error_arcsec,
        apparent_ra_error_arcsec,
        apparent_dec_error_arcsec);
    expect_angle_arcsec_less(apparent_ra_deg, nasa_apparent_ra_deg, 0.15, "Mars Horizons apparent RA");
    expect_angle_arcsec_less(apparent_dec_deg, nasa_apparent_dec_deg, 0.15, "Mars Horizons apparent Dec");

    destroy_storage_ephemeris_block(&mars_storage);
    destroy_storage_ephemeris_block(&earth_helio_storage);
    destroy_storage_ephemeris_block(&earth_bary_storage);
}


void check_satellite_and_cob_paths() {
    using taiyin::CartesianState;
    using taiyin::internal::SpkEphemerisData;
    using taiyin::internal::calc_spk_state;
    using taiyin::internal::compile_spk_ephemeris_data_from_file;
    using taiyin::internal::spk_ephemeris_data_destroy;

    if (!file_exists(kJupiterSatellitesSpkPath)) {
        std::printf("skipping Jupiter satellite/COB path check; local BSP is absent\n");
        return;
    }

    const double jd = 2451600.0;
    const double jd_tdb = tt_to_tdb_jd_fast(jd);
    const double start = tt_to_tdb_jd_fast(jd - 1.0);
    const double end = tt_to_tdb_jd_fast(jd + 1.0);

    SpkEphemerisData* jupiter_center_to_ssb = 0;
    SpkEphemerisData* jupiter_center_to_barycenter = 0;
    SpkEphemerisData* jupiter_barycenter_to_ssb = 0;
    expect_true(
        compile_spk_ephemeris_data_from_file(kJupiterSatellitesSpkPath, 599, 0, start, end, &jupiter_center_to_ssb),
        "compile Jupiter center to SSB through COB path");
    expect_true(
        compile_spk_ephemeris_data_from_file(kJupiterSatellitesSpkPath, 599, 5, start, end, &jupiter_center_to_barycenter),
        "compile Jupiter COB offset");
    expect_true(
        compile_spk_ephemeris_data_from_file(kJupiterSatellitesSpkPath, 5, 0, start, end, &jupiter_barycenter_to_ssb),
        "compile Jupiter barycenter to SSB");

    CartesianState path_state;
    CartesianState cob_state;
    CartesianState bary_state;
    CartesianState expected_center_state;
    expect_true(calc_spk_state(split_jd(jd_tdb), jupiter_center_to_ssb, &path_state), "eval Jupiter center to SSB");
    expect_true(calc_spk_state(split_jd(jd_tdb), jupiter_center_to_barycenter, &cob_state), "eval Jupiter COB offset");
    expect_true(calc_spk_state(split_jd(jd_tdb), jupiter_barycenter_to_ssb, &bary_state), "eval Jupiter barycenter to SSB");
    add_state(cob_state, bary_state, &expected_center_state);
    expect_less(max_position_diff_au(path_state, expected_center_state), 1e-14, "Jupiter COB path position diff au");
    expect_less(max_velocity_diff_au_per_day(path_state, expected_center_state), 1e-14, "Jupiter COB path velocity diff au/day");

    SpkEphemerisData* io_to_jupiter_center = 0;
    SpkEphemerisData* io_to_jupiter_barycenter = 0;
    expect_true(
        compile_spk_ephemeris_data_from_file(kJupiterSatellitesSpkPath, 501, 599, start, end, &io_to_jupiter_center),
        "compile Io to Jupiter center through common-center path");
    expect_true(
        compile_spk_ephemeris_data_from_file(kJupiterSatellitesSpkPath, 501, 5, start, end, &io_to_jupiter_barycenter),
        "compile Io to Jupiter barycenter");

    CartesianState io_center_path;
    CartesianState io_bary_state;
    CartesianState expected_io_center;
    expect_true(calc_spk_state(split_jd(jd_tdb), io_to_jupiter_center, &io_center_path), "eval Io to Jupiter center");
    expect_true(calc_spk_state(split_jd(jd_tdb), io_to_jupiter_barycenter, &io_bary_state), "eval Io to Jupiter barycenter");
    subtract_state(io_bary_state, cob_state, &expected_io_center);
    expect_less(max_position_diff_au(io_center_path, expected_io_center), 1e-14, "Io/Jupiter center position diff au");
    expect_less(max_velocity_diff_au_per_day(io_center_path, expected_io_center), 1e-14, "Io/Jupiter center velocity diff au/day");

    spk_ephemeris_data_destroy(jupiter_center_to_ssb);
    spk_ephemeris_data_destroy(jupiter_center_to_barycenter);
    spk_ephemeris_data_destroy(jupiter_barycenter_to_ssb);
    spk_ephemeris_data_destroy(io_to_jupiter_center);
    spk_ephemeris_data_destroy(io_to_jupiter_barycenter);
}

void check_spk_discovery_catalog_routes() {
    using taiyin::internal::DiscoveryOk;
    using taiyin::internal::EphemerisBlockDescriptor;
    using taiyin::internal::EphemerisDiscoveryOptions;
    using taiyin::internal::discover_spk_file;

    const double jd_tdb = 2460310.5;

    expect_true(
        taiyin::internal::spk_physical_primary_for_shared_center(4) == 499,
        "Mars-system SPK shared center maps to physical Mars");

    const std::string jupiter_path =
        external_spk_path(kJupiterSatellitesSpkPath, "satellites/jup365.bsp");
    if (!file_exists_string(jupiter_path)) {
        std::printf("skipping SPK discovery/catalog Jupiter check; local jup365 BSP is absent\n");
    } else {
        std::vector<EphemerisBlockDescriptor> descriptors;
        EphemerisDiscoveryOptions options;
        expect_true(
            discover_spk_file(jupiter_path, options, &descriptors) == DiscoveryOk,
            "discover Jupiter satellite SPK descriptors");

        expect_spk_descriptor_covering(descriptors, jupiter_path, 501, 5, jd_tdb, "discover Io/Jupiter barycenter direct");
        expect_spk_descriptor_covering(descriptors, jupiter_path, 505, 5, jd_tdb, "discover numeric satellite 505/Jupiter barycenter direct");
        expect_spk_descriptor_covering(descriptors, jupiter_path, 599, 5, jd_tdb, "discover Jupiter body/Jupiter barycenter COB direct");
        expect_spk_descriptor_covering(descriptors, jupiter_path, 5, 0, jd_tdb, "discover Jupiter barycenter/SSB direct");
        expect_spk_descriptor_covering(descriptors, jupiter_path, 10, 0, jd_tdb, "discover Sun/SSB direct");
        expect_spk_descriptor_covering(descriptors, jupiter_path, 501, 599, jd_tdb, "discover Io/Jupiter body derived");
        expect_spk_descriptor_covering(descriptors, jupiter_path, 505, 599, jd_tdb, "discover numeric satellite 505/Jupiter body derived");

        expect_spk_catalog_candidate(descriptors, 505, 599, jd_tdb, "catalog finds numeric satellite derived SPK route");
        expect_spk_catalog_candidate(descriptors, 599, 5, jd_tdb, "catalog finds Jupiter COB SPK route");
    }

    const std::string mars_path =
        external_spk_path(0, "satellites/mar099.bsp");
    if (!file_exists_string(mars_path)) {
        std::printf("skipping SPK discovery/catalog Mars check; local mar099 BSP is absent\n");
    } else {
        std::vector<EphemerisBlockDescriptor> descriptors;
        EphemerisDiscoveryOptions options;
        expect_true(
            discover_spk_file(mars_path, options, &descriptors) == DiscoveryOk,
            "discover Mars satellite SPK descriptors");
        expect_spk_descriptor_covering(
            descriptors, mars_path, 401, 499, jd_tdb,
            "discover Phobos/physical Mars derived route");
        expect_spk_descriptor_covering(
            descriptors, mars_path, 402, 499, jd_tdb,
            "discover Deimos/physical Mars derived route");
    }

    const std::string asteroid_path =
        external_spk_path(kMainBeltAsteroidsSpkPath, "asteroids/sb441-n16.bsp");
    if (!file_exists_string(asteroid_path)) {
        std::printf("skipping SPK discovery/catalog asteroid check; local sb441-n16 BSP is absent\n");
    } else {
        std::vector<EphemerisBlockDescriptor> descriptors;
        EphemerisDiscoveryOptions options;
        expect_true(
            discover_spk_file(asteroid_path, options, &descriptors) == DiscoveryOk,
            "discover asteroid SPK descriptors");

        expect_spk_descriptor_covering(descriptors, asteroid_path, 2000001, 10, jd_tdb, "discover Ceres heliocentric SPK route");
        expect_spk_descriptor_covering(descriptors, asteroid_path, 2000107, 10, jd_tdb, "discover Camilla heliocentric SPK route");
        expect_spk_descriptor_covering(descriptors, asteroid_path, 2000065, 10, jd_tdb, "discover Cybele heliocentric SPK route");

        expect_spk_catalog_candidate(descriptors, 2000001, 10, jd_tdb, "catalog finds Ceres heliocentric SPK route");
        expect_spk_catalog_candidate(descriptors, 2000107, 10, jd_tdb, "catalog finds Camilla heliocentric SPK route");
    }
}

}  // namespace

int main() {
    const double jd = 2451600.0;
    check_split_jd_segment_boundary_selection();
    check_split_jd_record_boundary_selection();
    check_cached_chebyshev_records();
    check_cached_direct_edge_priority();
    check_type20_layout_and_split_epoch();
    check_type21_epoch_tags();
    check_spk_ephemeris_block_range_gate();
    check_de441_mars_baked_geometric_oracle();
    check_de441_mars_horizons_apparent_oracle();
    check_chiron_type21_reference();
    check_satellite_and_cob_paths();
    check_spk_discovery_catalog_routes();
    return 0;
}
