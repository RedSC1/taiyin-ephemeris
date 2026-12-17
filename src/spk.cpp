#include "taiyin/internal/spk.h"

#if defined(_WIN32)
#include "taiyin/internal/win32_path.h"
#endif

#include "taiyin/physical_constants.h"

#include <cmath>
#include <cstring>
#include <fstream>
#include <algorithm>
#include <limits>
#include <new>

namespace taiyin {
namespace internal {
namespace {

const int DAF_RECORD_BYTES = 1024;
const double SPK_ACCELERATION_STEP_DAYS = 1e-3;
const int SPK_TYPE21_MAX_TERMS = 25;

bool add_spk_split_seconds(const SplitJulianDate& origin, double seconds, SplitJulianDate* out) noexcept {
    if (!std::isfinite(seconds)) return false;
    const double remainder = std::fmod(seconds, SECONDS_PER_DAY);
    const double days = std::round((seconds - remainder) / SECONDS_PER_DAY);
    SplitJulianDate whole_day;
    // Never add a large day offset to a small fraction in one double.
    return normalize_split_julian_date(origin.day_number, days, &whole_day)
        && normalize_split_julian_date(whole_day.day_number,
            origin.day_fraction + remainder / SECONDS_PER_DAY, out);
}

double type21_et_offset_seconds(
    const SplitJulianDate* jd_tdb, double end_et, double et_seconds
) noexcept {
    if (!jd_tdb) return et_seconds - end_et;
    SplitJulianDate end;
    if (!add_spk_split_seconds(SPLIT_JD_J2000, end_et, &end)) {
        return std::numeric_limits<double>::quiet_NaN();
    }
    return days_between_split_jd(end, *jd_tdb) * SECONDS_PER_DAY;
}

double precise_et_offset_seconds(
    const SplitJulianDate* jd_tdb,
    double epoch_et_seconds,
    double fallback_et_seconds
) noexcept {
    if (!jd_tdb) return fallback_et_seconds - epoch_et_seconds;
    SplitJulianDate j2000;
    SplitJulianDate epoch;
    if (!split_julian_date_from_double(JD_J2000, &j2000)
        || !add_seconds_to_split_jd(j2000, epoch_et_seconds, &epoch)) {
        return std::numeric_limits<double>::quiet_NaN();
    }
    return days_between_split_jd(epoch, *jd_tdb) * SECONDS_PER_DAY;
}

bool et_interval_contains_time(
    double start_et_seconds,
    double end_et_seconds,
    double fallback_et_seconds,
    const SplitJulianDate* jd_tdb,
    bool exact_et = false
) noexcept {
    if (!std::isfinite(start_et_seconds) || !std::isfinite(end_et_seconds)
        || end_et_seconds < start_et_seconds) {
        return false;
    }
    if (!jd_tdb) {
        return std::isfinite(fallback_et_seconds)
            && fallback_et_seconds >= start_et_seconds
            && fallback_et_seconds <= end_et_seconds;
    }
    if (!split_julian_date_is_finite(*jd_tdb)) return false;
    SplitJulianDate start_jd;
    SplitJulianDate end_jd;
    const auto add = exact_et ? add_spk_split_seconds : add_seconds_to_split_jd;
    if (!add(SPLIT_JD_J2000, start_et_seconds, &start_jd)
        || !add(SPLIT_JD_J2000, end_et_seconds, &end_jd)) {
        return false;
    }
    return *jd_tdb >= start_jd && *jd_tdb <= end_jd;
}

template <class Segment>
bool segment_contains_time(const Segment& segment, double et_seconds, const SplitJulianDate* jd_tdb) noexcept {
    return et_interval_contains_time(segment.start_et_seconds, segment.end_et_seconds,
        et_seconds, jd_tdb, segment.spk_type == 20 || segment.spk_type == 21);
}

bool fixed_record_boundary_jd(
    const SplitJulianDate& initial_epoch,
    double interval_seconds,
    int record_index,
    bool exact_et,
    SplitJulianDate* out
) noexcept {
    if (!out
        || !split_julian_date_is_finite(initial_epoch)
        || !std::isfinite(interval_seconds)
        || interval_seconds <= 0.0
        || record_index < 0) {
        return false;
    }
    const double record_offset_seconds =
        static_cast<double>(record_index) * interval_seconds;
    const auto add = exact_et ? add_spk_split_seconds : add_seconds_to_split_jd;
    return std::isfinite(record_offset_seconds)
        && add(
            initial_epoch, record_offset_seconds, out);
}

bool select_fixed_record_index(
    double init_et_seconds,
    double interval_seconds,
    int record_count,
    double fallback_et_seconds,
    const SplitJulianDate* jd_tdb,
    const SplitJulianDate* exact_init,
    int* out_record_index
) noexcept {
    if (!out_record_index
        || !std::isfinite(init_et_seconds)
        || !std::isfinite(interval_seconds)
        || interval_seconds <= 0.0
        || record_count <= 0
        || !std::isfinite(fallback_et_seconds)
        || (jd_tdb && !split_julian_date_is_finite(*jd_tdb))) {
        return false;
    }

    const double raw_index = std::floor(
        (fallback_et_seconds - init_et_seconds) / interval_seconds);
    int record_index = 0;
    if (raw_index >= static_cast<double>(record_count - 1)) {
        record_index = record_count - 1;
    } else if (raw_index > 0.0) {
        record_index = static_cast<int>(raw_index);
    }

    if (!jd_tdb) {
        *out_record_index = record_index;
        return true;
    }

    // The scalar ET estimate can lose the fractional part at distant epochs.
    // Correct it by comparing Split-JD values against exact record boundaries.
    SplitJulianDate initial_epoch;
    if (exact_init) {
        initial_epoch = *exact_init;
    } else if (!add_seconds_to_split_jd(SPLIT_JD_J2000, init_et_seconds, &initial_epoch)) {
        return false;
    }
    while (record_index > 0) {
        SplitJulianDate record_start;
        if (!fixed_record_boundary_jd(
                initial_epoch, interval_seconds, record_index, exact_init != nullptr,
                &record_start)) {
            return false;
        }
        if (*jd_tdb >= record_start) break;
        --record_index;
    }
    while (record_index < record_count - 1) {
        SplitJulianDate record_end;
        if (!fixed_record_boundary_jd(
                initial_epoch, interval_seconds, record_index + 1, exact_init != nullptr,
                &record_end)) {
            return false;
        }
        if (*jd_tdb < record_end) break;
        ++record_index;
    }

    *out_record_index = record_index;
    return true;
}

}  // namespace

bool select_spk_fixed_record_index(
    double init_et_seconds,
    double interval_seconds,
    int record_count,
    double fallback_et_seconds,
    const SplitJulianDate* jd_tdb,
    int* out_record_index
) noexcept {
    return select_fixed_record_index(init_et_seconds, interval_seconds, record_count,
        fallback_et_seconds, jd_tdb, nullptr, out_record_index);
}

bool spk_fixed_record_scaled_time(
    double init_et_seconds,
    double interval_seconds,
    int record_index,
    double fallback_et_seconds,
    const SplitJulianDate* jd_tdb,
    double* out_scaled_time
) noexcept {
    if (!out_scaled_time
        || !std::isfinite(init_et_seconds)
        || !std::isfinite(interval_seconds)
        || interval_seconds <= 0.0
        || record_index < 0
        || !std::isfinite(fallback_et_seconds)
        || (jd_tdb && !split_julian_date_is_finite(*jd_tdb))) {
        return false;
    }

    const double midpoint_offset_seconds =
        (static_cast<double>(record_index) + 0.5) * interval_seconds;
    const double radius_seconds = 0.5 * interval_seconds;
    double offset_seconds = 0.0;
    if (jd_tdb) {
        SplitJulianDate initial_epoch;
        SplitJulianDate midpoint;
        if (!std::isfinite(midpoint_offset_seconds)
            || !add_seconds_to_split_jd(
                SPLIT_JD_J2000, init_et_seconds, &initial_epoch)
            || !add_seconds_to_split_jd(
                initial_epoch, midpoint_offset_seconds, &midpoint)) {
            return false;
        }
        offset_seconds = days_between_split_jd(
            midpoint, *jd_tdb) * SECONDS_PER_DAY;
    } else {
        const double midpoint_et_seconds =
            init_et_seconds + midpoint_offset_seconds;
        offset_seconds = fallback_et_seconds - midpoint_et_seconds;
    }

    const double scaled_time = offset_seconds / radius_seconds;
    if (!std::isfinite(scaled_time)) return false;
    *out_scaled_time = scaled_time;
    return true;
}

namespace {

struct SpkChebyshevDirectory {
    double init_et_seconds;
    double interval_seconds;
    int record_size_doubles;
    int record_count;

    SpkChebyshevDirectory()
        : init_et_seconds(0.0),
          interval_seconds(0.0),
          record_size_doubles(0),
          record_count(0) {}
};

struct SpkType20Directory {
    double distance_scale_km;
    double time_scale_seconds;
    double init_et_seconds;
    SplitJulianDate init_jd;
    double interval_seconds;
    int record_size_doubles;
    int record_count;

    SpkType20Directory()
        : distance_scale_km(0.0),
          time_scale_seconds(0.0),
          init_et_seconds(0.0),
          init_jd(),
          interval_seconds(0.0),
          record_size_doubles(0),
          record_count(0) {}
};

struct SpkPathStep {
    int node_id;
    int parent_index;
    int edge_target_id;
    int edge_center_id;
    bool edge_reversed;

    SpkPathStep()
        : node_id(0),
          parent_index(-1),
          edge_target_id(0),
          edge_center_id(0),
          edge_reversed(false) {}
};

struct SpkFileSource {
    std::string path;
};

struct SpkMemorySource {
    const uint8_t* bytes;
    size_t byte_count;

    SpkMemorySource()
        : bytes(0),
          byte_count(0) {}
};

bool checked_source_range(uint64_t source_size, uint64_t offset, size_t byte_count) noexcept {
    return offset <= source_size && static_cast<uint64_t>(byte_count) <= source_size - offset;
}

bool read_file_source_range(const void* user_data, uint64_t offset, void* out, size_t byte_count) noexcept {
    const SpkFileSource* source = static_cast<const SpkFileSource*>(user_data);
    if (!source || source->path.empty() || !out || byte_count == 0) {
        return false;
    }
#if defined(_WIN32)
    std::wstring wide_path;
    if (!win32_utf8_to_wide(source->path, &wide_path)
        || offset > static_cast<uint64_t>(std::numeric_limits<LONGLONG>::max())) {
        return false;
    }
    HANDLE file = CreateFileW(
        wide_path.c_str(), GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL, 0);
    if (file == INVALID_HANDLE_VALUE) {
        return false;
    }
    LARGE_INTEGER position;
    position.QuadPart = static_cast<LONGLONG>(offset);
    if (!SetFilePointerEx(file, position, 0, FILE_BEGIN)) {
        CloseHandle(file);
        return false;
    }
    uint8_t* bytes = static_cast<uint8_t*>(out);
    size_t consumed = 0u;
    bool ok = true;
    while (consumed < byte_count) {
        const size_t remaining = byte_count - consumed;
        const DWORD request = remaining > static_cast<size_t>(
            std::numeric_limits<DWORD>::max())
            ? std::numeric_limits<DWORD>::max()
            : static_cast<DWORD>(remaining);
        DWORD read_count = 0u;
        if (!ReadFile(file, bytes + consumed, request, &read_count, 0)
            || read_count != request) {
            ok = false;
            break;
        }
        consumed += read_count;
    }
    CloseHandle(file);
    return ok;
#else
    std::ifstream file(source->path.c_str(), std::ios::binary);
    if (!file || offset > static_cast<uint64_t>(std::numeric_limits<std::streamoff>::max())) {
        return false;
    }
    file.seekg(static_cast<std::streamoff>(offset), std::ios::beg);
    if (!file) {
        return false;
    }
    file.read(static_cast<char*>(out), static_cast<std::streamsize>(byte_count));
    return static_cast<bool>(file);
#endif
}

bool read_memory_source_range(const void* user_data, uint64_t offset, void* out, size_t byte_count) noexcept {
    const SpkMemorySource* source = static_cast<const SpkMemorySource*>(user_data);
    if (!source || !source->bytes || !out || !checked_source_range(source->byte_count, offset, byte_count)) {
        return false;
    }
    std::memcpy(out, source->bytes + static_cast<size_t>(offset), byte_count);
    return true;
}

void destroy_file_source(void* user_data) noexcept {
    delete static_cast<SpkFileSource*>(user_data);
}

void destroy_memory_source(void* user_data) noexcept {
    delete static_cast<SpkMemorySource*>(user_data);
}

bool file_size_bytes(const std::string& path, uint64_t* out) noexcept {
    if (path.empty() || !out) {
        return false;
    }
#if defined(_WIN32)
    std::wstring wide_path;
    if (!win32_utf8_to_wide(path, &wide_path)) {
        return false;
    }
    HANDLE file = CreateFileW(
        wide_path.c_str(), GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL, 0);
    if (file == INVALID_HANDLE_VALUE) {
        return false;
    }
    LARGE_INTEGER file_size;
    const bool ok = GetFileSizeEx(file, &file_size) != 0
        && file_size.QuadPart >= 0;
    CloseHandle(file);
    if (!ok) {
        return false;
    }
    *out = static_cast<uint64_t>(file_size.QuadPart);
    return true;
#else
    std::ifstream file(path.c_str(), std::ios::binary | std::ios::ate);
    if (!file) {
        return false;
    }
    const std::ifstream::pos_type end_pos = file.tellg();
    if (end_pos < 0) {
        return false;
    }
    *out = static_cast<uint64_t>(end_pos);
    return true;
#endif
}

bool read_spk_range(const SpkKernel& kernel, uint64_t offset, void* out, size_t byte_count) noexcept {
    if (!out || byte_count == 0 || !kernel.source.read || !checked_source_range(kernel.source.byte_count, offset, byte_count)) {
        return false;
    }
    return kernel.source.read(kernel.source.user_data, offset, out, byte_count);
}

void destroy_spk_source(SpkByteSource* source) noexcept {
    if (!source) {
        return;
    }
    if (source->user_data && source->destroy) {
        source->destroy(source->user_data);
    }
    *source = SpkByteSource();
}

bool can_read_record(const uint8_t* data, size_t size, size_t offset, size_t byte_count) noexcept {
    return data && offset <= size && byte_count <= size - offset;
}

bool read_i32_le(const uint8_t* data, size_t size, size_t offset, int32_t* out) noexcept {
    if (!out || !can_read_record(data, size, offset, 4)) {
        return false;
    }
    const uint32_t value = static_cast<uint32_t>(data[offset])
        | (static_cast<uint32_t>(data[offset + 1]) << 8)
        | (static_cast<uint32_t>(data[offset + 2]) << 16)
        | (static_cast<uint32_t>(data[offset + 3]) << 24);
    *out = static_cast<int32_t>(value);
    return true;
}

bool read_u64_le(const uint8_t* data, size_t size, size_t offset, uint64_t* out) noexcept {
    if (!out || !can_read_record(data, size, offset, 8)) {
        return false;
    }
    uint64_t value = 0;
    for (int i = 0; i < 8; ++i) {
        value |= static_cast<uint64_t>(data[offset + i]) << (8 * i);
    }
    *out = value;
    return true;
}

bool read_f64_le(const uint8_t* data, size_t size, size_t offset, double* out) noexcept {
    if (!out) {
        return false;
    }
    uint64_t bits = 0;
    if (!read_u64_le(data, size, offset, &bits)) {
        return false;
    }
    std::memcpy(out, &bits, sizeof(bits));
    return true;
}

bool read_daf_double_at_address(const SpkKernel& kernel, int address, double* out) noexcept {
    if (!out || address <= 0) {
        return false;
    }
    const uint64_t offset = static_cast<uint64_t>(address - 1) * 8u;
    if (!checked_source_range(kernel.source.byte_count, offset, 8)) {
        return false;
    }
    uint8_t bytes[8];
    return read_spk_range(kernel, offset, bytes, sizeof(bytes))
        && read_f64_le(bytes, sizeof(bytes), 0, out);
}

bool read_daf_doubles_at_address(
    const SpkKernel& kernel,
    int start_address,
    size_t count,
    std::vector<double>* out
) noexcept {
    if (!out || start_address <= 0 || count == 0) {
        return false;
    }
    const uint64_t offset = static_cast<uint64_t>(start_address - 1) * 8u;
    const size_t byte_count = count * sizeof(double);
    if (count > std::numeric_limits<size_t>::max() / sizeof(double)
        || !checked_source_range(kernel.source.byte_count, offset, byte_count)) {
        return false;
    }

    std::vector<uint8_t> bytes(byte_count);
    if (!read_spk_range(kernel, offset, &bytes[0], bytes.size())) {
        return false;
    }

    out->resize(count);
    for (size_t i = 0; i < count; ++i) {
        if (!read_f64_le(&bytes[0], bytes.size(), i * sizeof(double), &(*out)[i])) {
            return false;
        }
    }
    return true;
}

bool double_to_nonnegative_int(double value, int* out) noexcept {
    if (!out || !std::isfinite(value) || value < 0.0 || value > static_cast<double>(std::numeric_limits<int>::max())) {
        return false;
    }
    const double rounded = std::floor(value + 0.5);
    if (std::fabs(value - rounded) > 1e-9) {
        return false;
    }
    *out = static_cast<int>(rounded);
    return true;
}

bool double_to_positive_int(double value, int* out) noexcept {
    return double_to_nonnegative_int(value, out) && *out > 0;
}

bool record_number_in_source(int record_number, uint64_t source_size) noexcept {
    if (record_number <= 0 || source_size < DAF_RECORD_BYTES) {
        return false;
    }
    const uint64_t offset = static_cast<uint64_t>(record_number - 1) * DAF_RECORD_BYTES;
    return checked_source_range(source_size, offset, DAF_RECORD_BYTES);
}

bool read_record(const SpkKernel& kernel, int record_number, uint8_t out[DAF_RECORD_BYTES]) noexcept {
    if (!record_number_in_source(record_number, kernel.source.byte_count)) {
        return false;
    }
    const uint64_t offset = static_cast<uint64_t>(record_number - 1) * DAF_RECORD_BYTES;
    return read_spk_range(kernel, offset, out, DAF_RECORD_BYTES);
}

int clamp_int(int value, int low, int high) noexcept {
    if (value < low) {
        return low;
    }
    if (value > high) {
        return high;
    }
    return value;
}

int chebyshev_component_count_for_type(int spk_type) noexcept {
    if (spk_type == 2) {
        return 3;
    }
    if (spk_type == 3) {
        return 6;
    }
    return 0;
}

bool valid_chebyshev_directory_shape(const SpkChebyshevDirectory& directory, int spk_type) noexcept {
    if (!std::isfinite(directory.init_et_seconds)
        || !std::isfinite(directory.interval_seconds)
        || directory.interval_seconds <= 0.0
        || directory.record_size_doubles <= 2
        || directory.record_count <= 0) {
        return false;
    }
    const int component_count = chebyshev_component_count_for_type(spk_type);
    if (component_count == 0) {
        return false;
    }
    const int coefficient_count = (directory.record_size_doubles - 2) / component_count;
    return coefficient_count > 0 && 2 + component_count * coefficient_count == directory.record_size_doubles;
}

bool valid_chebyshev_directory_for_segment(const SpkSegment& segment, const SpkChebyshevDirectory& directory) noexcept {
    if (!valid_chebyshev_directory_shape(directory, segment.spk_type)) {
        return false;
    }
    const int64_t payload_doubles = static_cast<int64_t>(directory.record_size_doubles) * directory.record_count;
    const int64_t available_doubles = static_cast<int64_t>(segment.end_address) - segment.start_address + 1 - 4;
    return payload_doubles > 0 && payload_doubles <= available_doubles;
}

bool read_spk_chebyshev_directory(const SpkKernel& kernel, const SpkSegment& segment, SpkChebyshevDirectory* out) noexcept {
    if (!out || chebyshev_component_count_for_type(segment.spk_type) == 0 || segment.end_address - segment.start_address + 1 < 5) {
        return false;
    }

    SpkChebyshevDirectory directory;
    double record_size = 0.0;
    double record_count = 0.0;
    if (!read_daf_double_at_address(kernel, segment.end_address - 3, &directory.init_et_seconds)
        || !read_daf_double_at_address(kernel, segment.end_address - 2, &directory.interval_seconds)
        || !read_daf_double_at_address(kernel, segment.end_address - 1, &record_size)
        || !read_daf_double_at_address(kernel, segment.end_address, &record_count)
        || !double_to_positive_int(record_size, &directory.record_size_doubles)
        || !double_to_positive_int(record_count, &directory.record_count)
        || !valid_chebyshev_directory_for_segment(segment, directory)) {
        return false;
    }

    *out = directory;
    return true;
}

bool valid_type20_directory_for_segment(const SpkSegment& segment, const SpkType20Directory& directory) noexcept {
    if (!std::isfinite(directory.distance_scale_km)
        || !std::isfinite(directory.time_scale_seconds)
        || !std::isfinite(directory.init_et_seconds)
        || !std::isfinite(directory.interval_seconds)
        || directory.distance_scale_km <= 0.0
        || directory.time_scale_seconds <= 0.0
        || directory.interval_seconds <= 0.0
        || directory.record_size_doubles <= 3
        || directory.record_count <= 0) {
        return false;
    }
    const int coefficient_count = (directory.record_size_doubles - 3) / 3;
    if (coefficient_count <= 0 || coefficient_count > 128 || 3 + 3 * coefficient_count != directory.record_size_doubles) {
        return false;
    }
    const int64_t payload_doubles = static_cast<int64_t>(directory.record_size_doubles) * directory.record_count;
    const int64_t available_doubles = static_cast<int64_t>(segment.end_address) - segment.start_address + 1 - 7;
    return payload_doubles > 0 && payload_doubles <= available_doubles;
}

bool read_spk_type20_directory(const SpkKernel& kernel, const SpkSegment& segment, SpkType20Directory* out) noexcept {
    if (!out || segment.spk_type != 20 || segment.end_address - segment.start_address + 1 < 8) {
        return false;
    }

    SpkType20Directory directory;
    double init_jd_integer = 0.0;
    double init_jd_fraction = 0.0;
    double interval_days = 0.0;
    double record_size = 0.0;
    double record_count = 0.0;
    if (!read_daf_double_at_address(kernel, segment.end_address - 6, &directory.distance_scale_km)
        || !read_daf_double_at_address(kernel, segment.end_address - 5, &directory.time_scale_seconds)
        || !read_daf_double_at_address(kernel, segment.end_address - 4, &init_jd_integer)
        || !read_daf_double_at_address(kernel, segment.end_address - 3, &init_jd_fraction)
        || !read_daf_double_at_address(kernel, segment.end_address - 2, &interval_days)
        || !read_daf_double_at_address(kernel, segment.end_address - 1, &record_size)
        || !read_daf_double_at_address(kernel, segment.end_address, &record_count)
        || !double_to_positive_int(record_size, &directory.record_size_doubles)
        || !double_to_positive_int(record_count, &directory.record_count)) {
        return false;
    }

    // INITJD and INITFR are separate DAF fields; adding them as a full
    // double JD moves the entire record grid at fractional start dates.
    SplitJulianDate initial_day;
    if (std::floor(init_jd_integer) != init_jd_integer
        || !split_julian_date_from_double(init_jd_integer, &initial_day)
        || !add_days_to_split_jd(initial_day, init_jd_fraction, &directory.init_jd)) {
        return false;
    }
    directory.init_et_seconds = days_between_split_jd(SPLIT_JD_J2000, directory.init_jd) * SECONDS_PER_DAY;
    directory.interval_seconds = interval_days * SECONDS_PER_DAY;
    if (!valid_type20_directory_for_segment(segment, directory)) {
        return false;
    }

    *out = directory;
    return true;
}

// Record layouts are checked before evaluating their coefficients. Uncached
// records still contain DAF bytes; the compiled pool already holds native
// doubles decoded when the block was loaded.
double spk_record_word(const uint8_t* bytes, size_t index) noexcept {
    double word = 0.0;
    read_f64_le(bytes + index * 8, 8, 0, &word);
    return word;
}

double spk_record_word(const double* words, size_t index) noexcept {
    return words[index];
}

template <typename Word>
bool eval_chebyshev_record(
    int spk_type,
    const Word* record,
    int record_size_doubles,
    double et_seconds,
    const SplitJulianDate* jd_tdb,
    bool compute_velocity,
    CartesianState* out,
    bool compute_acceleration
) noexcept {
    if (!record || !out || record_size_doubles < 3) {
        return false;
    }

    const int component_count = chebyshev_component_count_for_type(spk_type);
    const int coefficient_count = component_count == 0 ? 0 : (record_size_doubles - 2) / component_count;
    if (component_count == 0
        || coefficient_count <= 0
        || 2 + component_count * coefficient_count != record_size_doubles
        || coefficient_count > 128) {
        return false;
    }

    const double midpoint = spk_record_word(record, 0);
    const double radius = spk_record_word(record, 1);
    if (!std::isfinite(midpoint)
        || !std::isfinite(radius)
        || radius <= 0.0) {
        return false;
    }

    const double scaled_time = precise_et_offset_seconds(
        jd_tdb, midpoint, et_seconds) / radius;
    if (!std::isfinite(scaled_time) || scaled_time < -1.0 - 1e-12 || scaled_time > 1.0 + 1e-12) {
        return false;
    }

    const bool type3 = spk_type == 3;
    const bool need_first = type3 ? compute_acceleration : compute_velocity || compute_acceleration;
    const bool need_second = !type3 && compute_acceleration;
    double p_terms[128];
    double v_terms[128];
    double a_terms[128];
    p_terms[0] = 1.0;
    v_terms[0] = 0.0;
    a_terms[0] = 0.0;
    if (coefficient_count > 1) {
        p_terms[1] = scaled_time;
        v_terms[1] = 1.0;
        a_terms[1] = 0.0;
    }
    const double doubled_time = 2.0 * scaled_time;
    for (int i = 2; i < coefficient_count; ++i) {
        p_terms[i] = doubled_time * p_terms[i - 1] - p_terms[i - 2];
        if (need_first) {
            v_terms[i] = 2.0 * p_terms[i - 1] + doubled_time * v_terms[i - 1] - v_terms[i - 2];
        }
        if (need_second) {
            a_terms[i] = 4.0 * v_terms[i - 1] + doubled_time * a_terms[i - 1] - a_terms[i - 2];
        }
    }

    double components[6] = { 0.0, 0.0, 0.0, 0.0, 0.0, 0.0 };
    double derivatives[6] = { 0.0, 0.0, 0.0, 0.0, 0.0, 0.0 };
    double second_derivatives[3] = { 0.0, 0.0, 0.0 };
    const int used_components = type3 && (compute_velocity || compute_acceleration) ? 6 : 3;
    for (int component = 0; component < used_components; ++component) {
        // Type 3 stores velocity as its own series; its derivative is
        // acceleration. Type 2 differentiates the position series.
        const bool sum_first = type3 ? (compute_acceleration && component >= 3) : compute_velocity;
        double position_sum = 0.0;
        double velocity_sum = 0.0;
        double acceleration_sum = 0.0;
        const size_t axis_offset = 2 + static_cast<size_t>(component) * coefficient_count;
        for (int i = 0; i < coefficient_count; ++i) {
            const double coefficient = spk_record_word(record, axis_offset + i);
            position_sum += coefficient * p_terms[i];
            if (sum_first) velocity_sum += coefficient * v_terms[i];
            if (need_second) acceleration_sum += coefficient * a_terms[i];
        }
        components[component] = position_sum;
        if (sum_first) derivatives[component] = velocity_sum / radius;
        if (need_second) second_derivatives[component] = acceleration_sum / (radius * radius);
    }

    out->position_au.x = components[0] / TAIYIN_AU_KM;
    out->position_au.y = components[1] / TAIYIN_AU_KM;
    out->position_au.z = components[2] / TAIYIN_AU_KM;
    if (compute_velocity) {
        if (spk_type == 3) {
            out->velocity_au_per_day.x = components[3] * SECONDS_PER_DAY / TAIYIN_AU_KM;
            out->velocity_au_per_day.y = components[4] * SECONDS_PER_DAY / TAIYIN_AU_KM;
            out->velocity_au_per_day.z = components[5] * SECONDS_PER_DAY / TAIYIN_AU_KM;
        } else {
            out->velocity_au_per_day.x = derivatives[0] * SECONDS_PER_DAY / TAIYIN_AU_KM;
            out->velocity_au_per_day.y = derivatives[1] * SECONDS_PER_DAY / TAIYIN_AU_KM;
            out->velocity_au_per_day.z = derivatives[2] * SECONDS_PER_DAY / TAIYIN_AU_KM;
        }
    } else {
        out->velocity_au_per_day.x = 0.0;
        out->velocity_au_per_day.y = 0.0;
        out->velocity_au_per_day.z = 0.0;
    }
    if (!compute_acceleration) {
        out->acceleration_au_per_day2 = Vector3();
    } else if (spk_type == 3) {
        out->acceleration_au_per_day2.x = derivatives[3] * SECONDS_PER_DAY * SECONDS_PER_DAY / TAIYIN_AU_KM;
        out->acceleration_au_per_day2.y = derivatives[4] * SECONDS_PER_DAY * SECONDS_PER_DAY / TAIYIN_AU_KM;
        out->acceleration_au_per_day2.z = derivatives[5] * SECONDS_PER_DAY * SECONDS_PER_DAY / TAIYIN_AU_KM;
    } else {
        out->acceleration_au_per_day2.x = second_derivatives[0] * SECONDS_PER_DAY * SECONDS_PER_DAY / TAIYIN_AU_KM;
        out->acceleration_au_per_day2.y = second_derivatives[1] * SECONDS_PER_DAY * SECONDS_PER_DAY / TAIYIN_AU_KM;
        out->acceleration_au_per_day2.z = second_derivatives[2] * SECONDS_PER_DAY * SECONDS_PER_DAY / TAIYIN_AU_KM;
    }
    return true;
}

template <typename Word>
bool eval_type20_record(
    const Word* record,
    int record_size_doubles,
    const SplitJulianDate& jd_tdb,
    const SpkType20Directory& directory,
    int record_index,
    bool compute_velocity,
    CartesianState* out,
    bool compute_acceleration
) noexcept {
    if (!record || !out || record_size_doubles < 6 || record_index < 0) {
        return false;
    }

    const int coefficient_count = (record_size_doubles - 3) / 3;
    if (record_size_doubles != directory.record_size_doubles
        || coefficient_count <= 0
        || coefficient_count > 128
        || 3 + 3 * coefficient_count != record_size_doubles) {
        return false;
    }

    const double radius_seconds = 0.5 * directory.interval_seconds;
    SplitJulianDate midpoint;
    if (!add_spk_split_seconds(directory.init_jd,
            (record_index + 0.5) * directory.interval_seconds, &midpoint)) {
        return false;
    }
    const double scaled_time = days_between_split_jd(midpoint, jd_tdb) * SECONDS_PER_DAY / radius_seconds;
    if (!std::isfinite(scaled_time) || scaled_time < -1.0 - 1e-12
        || scaled_time > 1.0 + 1e-12) {
        return false;
    }

    double terms[129];
    terms[0] = 1.0;
    if (coefficient_count + 1 > 1) {
        terms[1] = scaled_time;
    }
    const double doubled_time = 2.0 * scaled_time;
    for (int i = 2; i <= coefficient_count; ++i) {
        terms[i] = doubled_time * terms[i - 1] - terms[i - 2];
    }

    double derivative_terms[128];
    if (compute_acceleration) {
        derivative_terms[0] = 0.0;
        if (coefficient_count > 1) {
            derivative_terms[1] = 1.0;
        }
        for (int i = 2; i < coefficient_count; ++i) {
            derivative_terms[i] = 2.0 * terms[i - 1] + doubled_time * derivative_terms[i - 1] - derivative_terms[i - 2];
        }
    }

    double terms_at_zero[129];
    terms_at_zero[0] = 1.0;
    if (coefficient_count + 1 > 1) {
        terms_at_zero[1] = 0.0;
    }
    for (int i = 2; i <= coefficient_count; ++i) {
        terms_at_zero[i] = -terms_at_zero[i - 2];
    }

    double integrals[128];
    integrals[0] = scaled_time;
    if (coefficient_count > 1) {
        integrals[1] = 0.5 * scaled_time * scaled_time;
    }
    for (int i = 2; i < coefficient_count; ++i) {
        const double antiderivative =
            terms[i + 1] / (2.0 * static_cast<double>(i + 1))
            - terms[i - 1] / (2.0 * static_cast<double>(i - 1));
        const double antiderivative_at_zero =
            terms_at_zero[i + 1] / (2.0 * static_cast<double>(i + 1))
            - terms_at_zero[i - 1] / (2.0 * static_cast<double>(i - 1));
        integrals[i] = antiderivative - antiderivative_at_zero;
    }

    const double velocity_scale_km_per_second = directory.distance_scale_km / directory.time_scale_seconds;
    double position_km[3] = { 0.0, 0.0, 0.0 };
    double velocity_km_per_second[3] = { 0.0, 0.0, 0.0 };
    double acceleration_km_per_second2[3] = { 0.0, 0.0, 0.0 };
    for (int axis = 0; axis < 3; ++axis) {
        // Each NAIF Type 20 axis has its own velocity terms followed by its
        // midpoint position (the constant of integration).
        const size_t coefficients_offset = static_cast<size_t>(axis) * (coefficient_count + 1);
        double velocity_sum = 0.0;
        double acceleration_sum = 0.0;
        double position_integral_sum = 0.0;
        for (int i = 0; i < coefficient_count; ++i) {
            const double coefficient = spk_record_word(record, coefficients_offset + i);
            if (compute_velocity) velocity_sum += coefficient * terms[i];
            if (compute_acceleration) acceleration_sum += coefficient * derivative_terms[i];
            position_integral_sum += coefficient * integrals[i];
        }

        const double midpoint_position_scaled = spk_record_word(record, coefficients_offset + coefficient_count);
        if (compute_velocity) velocity_km_per_second[axis] = velocity_sum * velocity_scale_km_per_second;
        if (compute_acceleration) {
            acceleration_km_per_second2[axis] = acceleration_sum * velocity_scale_km_per_second / radius_seconds;
        }
        position_km[axis] =
            midpoint_position_scaled * directory.distance_scale_km
            + radius_seconds * velocity_scale_km_per_second * position_integral_sum;
    }

    out->position_au.x = position_km[0] / TAIYIN_AU_KM;
    out->position_au.y = position_km[1] / TAIYIN_AU_KM;
    out->position_au.z = position_km[2] / TAIYIN_AU_KM;
    if (compute_velocity) {
        out->velocity_au_per_day.x = velocity_km_per_second[0] * SECONDS_PER_DAY / TAIYIN_AU_KM;
        out->velocity_au_per_day.y = velocity_km_per_second[1] * SECONDS_PER_DAY / TAIYIN_AU_KM;
        out->velocity_au_per_day.z = velocity_km_per_second[2] * SECONDS_PER_DAY / TAIYIN_AU_KM;
    } else {
        out->velocity_au_per_day.x = 0.0;
        out->velocity_au_per_day.y = 0.0;
        out->velocity_au_per_day.z = 0.0;
    }
    out->acceleration_au_per_day2.x = acceleration_km_per_second2[0] * SECONDS_PER_DAY * SECONDS_PER_DAY / TAIYIN_AU_KM;
    out->acceleration_au_per_day2.y = acceleration_km_per_second2[1] * SECONDS_PER_DAY * SECONDS_PER_DAY / TAIYIN_AU_KM;
    out->acceleration_au_per_day2.z = acceleration_km_per_second2[2] * SECONDS_PER_DAY * SECONDS_PER_DAY / TAIYIN_AU_KM;
    return true;
}

bool eval_type21_record(
    double et_seconds,
    const SplitJulianDate* jd_tdb,
    const double* record,
    size_t record_words,
    int maxdim,
    bool compute_velocity,
    CartesianState* out
) noexcept {
    if (!out || !record || maxdim <= 0 || maxdim > SPK_TYPE21_MAX_TERMS
        || record_words < static_cast<size_t>(4 * maxdim + 11)) {
        return false;
    }

    const double tl = record[0];
    const double delta = type21_et_offset_seconds(jd_tdb, tl, et_seconds);
    if (!std::isfinite(delta)) {
        return false;
    }
    double g[SPK_TYPE21_MAX_TERMS] = { 0.0 };
    double refpos[3] = { 0.0, 0.0, 0.0 };
    double refvel[3] = { 0.0, 0.0, 0.0 };
    double dt[SPK_TYPE21_MAX_TERMS][3];
    int kq[3] = { 0, 0, 0 };

    for (int i = 0; i < maxdim; ++i) {
        g[i] = record[1 + i];
    }
    refpos[0] = record[maxdim + 1];
    refvel[0] = record[maxdim + 2];
    refpos[1] = record[maxdim + 3];
    refvel[1] = record[maxdim + 4];
    refpos[2] = record[maxdim + 5];
    refvel[2] = record[maxdim + 6];

    for (int axis = 0; axis < 3; ++axis) {
        for (int j = 0; j < maxdim; ++j) {
            dt[j][axis] = record[maxdim + 7 + j + axis * maxdim];
        }
    }

    const int kqmax1 = static_cast<int>(std::floor(record[4 * maxdim + 7] + 0.5));
    kq[0] = static_cast<int>(std::floor(record[4 * maxdim + 8] + 0.5));
    kq[1] = static_cast<int>(std::floor(record[4 * maxdim + 9] + 0.5));
    kq[2] = static_cast<int>(std::floor(record[4 * maxdim + 10] + 0.5));
    if (kqmax1 < 2 || kqmax1 > SPK_TYPE21_MAX_TERMS + 1) {
        return false;
    }
    for (int axis = 0; axis < 3; ++axis) {
        if (kq[axis] <= 0 || kq[axis] > maxdim) {
            return false;
        }
    }

    double fc[SPK_TYPE21_MAX_TERMS + 2] = { 0.0 };
    double wc[SPK_TYPE21_MAX_TERMS + 2] = { 0.0 };
    double w[SPK_TYPE21_MAX_TERMS + 3] = { 0.0 };
    fc[0] = 1.0;

    double tp = delta;
    const int mq2 = kqmax1 - 2;
    int ks = kqmax1 - 1;
    for (int j = 1; j <= mq2; ++j) {
        if (g[j - 1] == 0.0) {
            return false;
        }
        fc[j] = tp / g[j - 1];
        wc[j - 1] = delta / g[j - 1];
        tp = delta + g[j - 1];
    }

    for (int j = 1; j <= kqmax1; ++j) {
        w[j - 1] = 1.0 / static_cast<double>(j);
    }

    int jx = 0;
    int ks1 = ks - 1;
    while (ks >= 2) {
        ++jx;
        for (int j = 1; j <= jx; ++j) {
            w[j + ks - 1] = fc[j] * w[j + ks1 - 1] - wc[j - 1] * w[j + ks - 1];
        }
        ks = ks1;
        ks1 = ks1 - 1;
    }

    double position_km[3] = { 0.0, 0.0, 0.0 };
    double velocity_km_per_second[3] = { 0.0, 0.0, 0.0 };
    for (int axis = 0; axis < 3; ++axis) {
        double sum = 0.0;
        for (int j = kq[axis]; j >= 1; --j) {
            sum += dt[j - 1][axis] * w[j + ks - 1];
        }
        position_km[axis] = refpos[axis] + delta * (refvel[axis] + delta * sum);
    }

    if (compute_velocity) {
        for (int j = 1; j <= jx; ++j) {
            w[j + ks - 1] = fc[j] * w[j + ks1 - 1] - wc[j - 1] * w[j + ks - 1];
        }
        ks = ks - 1;

        for (int axis = 0; axis < 3; ++axis) {
            double sum = 0.0;
            for (int j = kq[axis]; j >= 1; --j) {
                sum += dt[j - 1][axis] * w[j + ks - 1];
            }
            velocity_km_per_second[axis] = refvel[axis] + delta * sum;
        }
    }

    out->position_au.x = position_km[0] / TAIYIN_AU_KM;
    out->position_au.y = position_km[1] / TAIYIN_AU_KM;
    out->position_au.z = position_km[2] / TAIYIN_AU_KM;
    out->velocity_au_per_day.x = velocity_km_per_second[0] * SECONDS_PER_DAY / TAIYIN_AU_KM;
    out->velocity_au_per_day.y = velocity_km_per_second[1] * SECONDS_PER_DAY / TAIYIN_AU_KM;
    out->velocity_au_per_day.z = velocity_km_per_second[2] * SECONDS_PER_DAY / TAIYIN_AU_KM;
    out->acceleration_au_per_day2.x = 0.0;
    out->acceleration_au_per_day2.y = 0.0;
    out->acceleration_au_per_day2.z = 0.0;
    return true;
}

struct SpkType21Directory {
    int maxdim;
    int count;
    int record_words;
    int epoch_address;
    int directory_count;
};

bool read_spk_type21_directory(
    const SpkKernel& kernel, const SpkSegment& segment, SpkType21Directory* out
) noexcept {
    double maxdim = 0.0;
    double count = 0.0;
    if (!read_daf_double_at_address(kernel, segment.end_address - 1, &maxdim)
        || !read_daf_double_at_address(kernel, segment.end_address, &count)
        || !double_to_positive_int(maxdim, &out->maxdim)
        || !double_to_positive_int(count, &out->count)
        || maxdim != out->maxdim || count != out->count
        || out->maxdim > SPK_TYPE21_MAX_TERMS) {
        return false;
    }
    out->record_words = 4 * out->maxdim + 11;
    out->directory_count = out->count / 100;
    const int64_t record_words = static_cast<int64_t>(out->record_words) * out->count;
    const int64_t expected = record_words + out->count + out->directory_count + 2;
    if (expected != static_cast<int64_t>(segment.end_address) - segment.start_address + 1) {
        return false;
    }
    out->epoch_address = segment.start_address + static_cast<int>(record_words);
    return true;
}

// Return the zero-based insertion point of ET among the record end epochs.
// The equality case belongs to the record that ends here, not the next one.
bool lower_type21_epoch(
    const double* epochs,
    size_t count,
    double et_seconds,
    const SplitJulianDate* jd_tdb,
    size_t* out_index
) noexcept {
    size_t lo = 0;
    size_t hi = count;
    while (lo < hi) {
        const size_t mid = lo + (hi - lo) / 2;
        const double dt = type21_et_offset_seconds(jd_tdb, epochs[mid], et_seconds);
        if (!std::isfinite(dt)) return false;
        if (dt > 0.0) lo = mid + 1;
        else hi = mid;
    }
    *out_index = lo;
    return true;
}

bool eval_spk_segment_type21(
    const SpkKernel& kernel,
    const SpkSegment& segment,
    double et_seconds,
    const SplitJulianDate* jd_tdb,
    bool compute_velocity,
    CartesianState* out
) noexcept {
    if (!out || segment.spk_type != 21
        || !segment_contains_time(segment, et_seconds, jd_tdb)) {
        return false;
    }

    SpkType21Directory directory;
    if (!read_spk_type21_directory(kernel, segment, &directory)) {
        return false;
    }

    size_t block = 0;
    if (directory.directory_count != 0) {
        std::vector<double> epoch_dir;
        if (!read_daf_doubles_at_address(kernel, directory.epoch_address + directory.count,
                directory.directory_count, &epoch_dir)
            || !lower_type21_epoch(epoch_dir.data(), epoch_dir.size(), et_seconds, jd_tdb, &block)) {
            return false;
        }
    }
    const int first_record = static_cast<int>(block) * 100;
    const int block_count = std::min(directory.count - first_record, 100);

    std::vector<double> epoch_table;
    size_t index_in_block = 0;
    if (block_count <= 0
        || !read_daf_doubles_at_address(kernel, directory.epoch_address + first_record, block_count, &epoch_table)
        || !lower_type21_epoch(epoch_table.data(), epoch_table.size(), et_seconds, jd_tdb, &index_in_block)
        || index_in_block >= epoch_table.size()) {
        return false;
    }

    std::vector<double> record;
    const int index = first_record + static_cast<int>(index_in_block);
    const int record_start = segment.start_address + index * directory.record_words;
    if (!read_daf_doubles_at_address(kernel, record_start, directory.record_words, &record)) {
        return false;
    }

    return eval_type21_record(
        et_seconds, jd_tdb, record.data(), record.size(), directory.maxdim, compute_velocity, out);
}

void subtract_state(const CartesianState& lhs, const CartesianState& rhs, CartesianState* out) noexcept {
    out->position_au.x = lhs.position_au.x - rhs.position_au.x;
    out->position_au.y = lhs.position_au.y - rhs.position_au.y;
    out->position_au.z = lhs.position_au.z - rhs.position_au.z;
    out->velocity_au_per_day.x = lhs.velocity_au_per_day.x - rhs.velocity_au_per_day.x;
    out->velocity_au_per_day.y = lhs.velocity_au_per_day.y - rhs.velocity_au_per_day.y;
    out->velocity_au_per_day.z = lhs.velocity_au_per_day.z - rhs.velocity_au_per_day.z;
    out->acceleration_au_per_day2.x = lhs.acceleration_au_per_day2.x - rhs.acceleration_au_per_day2.x;
    out->acceleration_au_per_day2.y = lhs.acceleration_au_per_day2.y - rhs.acceleration_au_per_day2.y;
    out->acceleration_au_per_day2.z = lhs.acceleration_au_per_day2.z - rhs.acceleration_au_per_day2.z;
}

void add_state_in_place(CartesianState* lhs, const CartesianState& rhs) noexcept {
    lhs->position_au.x += rhs.position_au.x;
    lhs->position_au.y += rhs.position_au.y;
    lhs->position_au.z += rhs.position_au.z;
    lhs->velocity_au_per_day.x += rhs.velocity_au_per_day.x;
    lhs->velocity_au_per_day.y += rhs.velocity_au_per_day.y;
    lhs->velocity_au_per_day.z += rhs.velocity_au_per_day.z;
    lhs->acceleration_au_per_day2.x += rhs.acceleration_au_per_day2.x;
    lhs->acceleration_au_per_day2.y += rhs.acceleration_au_per_day2.y;
    lhs->acceleration_au_per_day2.z += rhs.acceleration_au_per_day2.z;
}

void subtract_state_in_place(CartesianState* lhs, const CartesianState& rhs) noexcept {
    lhs->position_au.x -= rhs.position_au.x;
    lhs->position_au.y -= rhs.position_au.y;
    lhs->position_au.z -= rhs.position_au.z;
    lhs->velocity_au_per_day.x -= rhs.velocity_au_per_day.x;
    lhs->velocity_au_per_day.y -= rhs.velocity_au_per_day.y;
    lhs->velocity_au_per_day.z -= rhs.velocity_au_per_day.z;
    lhs->acceleration_au_per_day2.x -= rhs.acceleration_au_per_day2.x;
    lhs->acceleration_au_per_day2.y -= rhs.acceleration_au_per_day2.y;
    lhs->acceleration_au_per_day2.z -= rhs.acceleration_au_per_day2.z;
}

bool eval_direct_state(
    const SpkKernel& kernel,
    int target_id,
    int center_id,
    double et_seconds,
    const SplitJulianDate* jd_tdb,
    bool compute_velocity,
    CartesianState* out
) noexcept {
    const SpkSegment* segment = jd_tdb
        ? find_spk_segment(kernel, target_id, center_id, *jd_tdb)
        : find_spk_segment(kernel, target_id, center_id, et_seconds);
    return segment && eval_spk_segment(
        kernel, *segment, et_seconds, jd_tdb, compute_velocity, out);
}

bool spk_segment_is_supported(const SpkSegment& segment) noexcept {
    return segment.spk_type == 2 || segment.spk_type == 3 || segment.spk_type == 20 || segment.spk_type == 21;
}

bool spk_direct_covers_et_range(
    const SpkKernel& kernel,
    int target_id,
    int center_id,
    double start_et_seconds,
    double end_et_seconds
) noexcept {
    if (!std::isfinite(start_et_seconds)
        || !std::isfinite(end_et_seconds)
        || end_et_seconds < start_et_seconds) {
        return false;
    }
    if (target_id == center_id) {
        return true;
    }

    const double epsilon_seconds = 1e-6;
    double covered_until = start_et_seconds;
    for (size_t guard = 0; guard <= kernel.index.segments.size(); ++guard) {
        double best_end = covered_until;
        for (size_t i = 0; i < kernel.index.segments.size(); ++i) {
            const SpkSegment& segment = kernel.index.segments[i];
            if (segment.target_id == target_id
                && segment.center_id == center_id
                && spk_segment_is_supported(segment)
                && segment.start_et_seconds <= covered_until + epsilon_seconds
                && segment.end_et_seconds > best_end) {
                best_end = segment.end_et_seconds;
            }
        }
        if (best_end >= end_et_seconds - epsilon_seconds) {
            return true;
        }
        if (best_end <= covered_until + epsilon_seconds) {
            return false;
        }
        covered_until = best_end;
    }
    return false;
}

bool find_spk_pair_path_for_et_range(
    const SpkKernel& kernel,
    int target_id,
    int center_id,
    double start_et_seconds,
    double end_et_seconds,
    std::vector<SpkPathStep>* out
) noexcept;

bool spk_relative_covers_jd_range(
    const SpkKernel& kernel,
    int target_id,
    int center_id,
    const SpkCompileRange& range
) noexcept {
    if (!range.enabled) {
        return true;
    }
    if (!std::isfinite(range.jd_tdb_start)
        || !std::isfinite(range.jd_tdb_end)
        || range.jd_tdb_end < range.jd_tdb_start) {
        return false;
    }

    const double start_et_seconds = (range.jd_tdb_start - JD_J2000) * SECONDS_PER_DAY;
    const double end_et_seconds = (range.jd_tdb_end - JD_J2000) * SECONDS_PER_DAY;
    std::vector<SpkPathStep> path;
    return find_spk_pair_path_for_et_range(kernel, target_id, center_id, start_et_seconds, end_et_seconds, &path);
}

bool spk_path_contains_node(const std::vector<SpkPathStep>& steps, int node_id) noexcept {
    for (size_t i = 0; i < steps.size(); ++i) {
        if (steps[i].node_id == node_id) {
            return true;
        }
    }
    return false;
}

bool spk_pair_in_path(const std::vector<SpkPathStep>& steps, int target_id, int center_id) noexcept {
    for (size_t i = 0; i < steps.size(); ++i) {
        if (steps[i].parent_index >= 0
            && steps[i].edge_target_id == target_id
            && steps[i].edge_center_id == center_id) {
            return true;
        }
    }
    return false;
}

bool finite_ordered_range(double start, double end) noexcept {
    return std::isfinite(start) && std::isfinite(end) && end >= start;
}

bool find_spk_pair_path_for_et_range(
    const SpkKernel& kernel,
    int target_id,
    int center_id,
    double start_et_seconds,
    double end_et_seconds,
    std::vector<SpkPathStep>* out
) noexcept {
    if (!out
        || !finite_ordered_range(start_et_seconds, end_et_seconds)
        || target_id == center_id) {
        if (out) {
            out->clear();
        }
        return out != 0 && target_id == center_id;
    }

    std::vector<SpkPathStep> queue;
    SpkPathStep root;
    root.node_id = target_id;
    queue.push_back(root);

    for (size_t cursor = 0; cursor < queue.size(); ++cursor) {
        const int current_id = queue[cursor].node_id;
        for (size_t i = 0; i < kernel.index.segments.size(); ++i) {
            const SpkSegment& segment = kernel.index.segments[i];
            if (!spk_segment_is_supported(segment)
                || !spk_direct_covers_et_range(
                    kernel,
                    segment.target_id,
                    segment.center_id,
                    start_et_seconds,
                    end_et_seconds)) {
                continue;
            }

            bool reversed = false;
            int next_id = 0;
            if (segment.target_id == current_id) {
                next_id = segment.center_id;
                reversed = false;
            } else if (segment.center_id == current_id) {
                next_id = segment.target_id;
                reversed = true;
            } else {
                continue;
            }

            if (spk_path_contains_node(queue, next_id)
                || spk_pair_in_path(queue, segment.target_id, segment.center_id)) {
                continue;
            }

            SpkPathStep step;
            step.node_id = next_id;
            step.parent_index = static_cast<int>(cursor);
            step.edge_target_id = segment.target_id;
            step.edge_center_id = segment.center_id;
            step.edge_reversed = reversed;
            queue.push_back(step);

            if (next_id == center_id) {
                std::vector<SpkPathStep> path;
                int index = static_cast<int>(queue.size()) - 1;
                while (index >= 0) {
                    path.push_back(queue[static_cast<size_t>(index)]);
                    index = queue[static_cast<size_t>(index)].parent_index;
                }
                out->clear();
                for (std::vector<SpkPathStep>::reverse_iterator it = path.rbegin(); it != path.rend(); ++it) {
                    out->push_back(*it);
                }
                return true;
            }
        }
    }

    out->clear();
    return false;
}

double jd_tdb_to_et_seconds(double jd_tdb) noexcept {
    return (jd_tdb - JD_J2000) * SECONDS_PER_DAY;
}

double jd_tdb_to_et_seconds(const SplitJulianDate& jd_tdb) noexcept {
    return days_between_split_jd(SPLIT_JD_J2000, jd_tdb) * SECONDS_PER_DAY;
}

double split_days_from_double(const SplitJulianDate& jd, double epoch_jd) noexcept {
    SplitJulianDate epoch;
    if (!split_julian_date_from_double(epoch_jd, &epoch)) {
        return std::numeric_limits<double>::quiet_NaN();
    }
    return days_between_split_jd(epoch, jd);
}

bool intervals_overlap(double a_start, double a_end, double b_start, double b_end) noexcept {
    return a_start <= b_end && b_start <= a_end;
}

bool append_daf_doubles(
    const SpkKernel& kernel,
    int start_address,
    size_t count,
    std::vector<double>* pool,
    size_t* out_offset
) noexcept {
    if (!pool || !out_offset) {
        return false;
    }
    std::vector<double> values;
    if (!read_daf_doubles_at_address(kernel, start_address, count, &values)) {
        return false;
    }
    *out_offset = pool->size();
    pool->insert(pool->end(), values.begin(), values.end());
    return true;
}

bool pool_has_range(const SpkEphemerisData& data, size_t offset, size_t count) noexcept {
    return offset <= data.double_pool.size() && count <= data.double_pool.size() - offset;
}

bool select_fixed_record_window(
    double init_et_seconds,
    double interval_seconds,
    int record_count,
    double start_et_seconds,
    double end_et_seconds,
    int* first_record_index,
    int* selected_record_count
) noexcept {
    if (!first_record_index
        || !selected_record_count
        || !std::isfinite(init_et_seconds)
        || !std::isfinite(interval_seconds)
        || interval_seconds <= 0.0
        || record_count <= 0
        || !finite_ordered_range(start_et_seconds, end_et_seconds)) {
        return false;
    }

    int first = static_cast<int>(std::floor((start_et_seconds - init_et_seconds) / interval_seconds));
    int last = static_cast<int>(std::floor((end_et_seconds - init_et_seconds) / interval_seconds));
    first = clamp_int(first, 0, record_count - 1);
    last = clamp_int(last, 0, record_count - 1);
    // Preserve adjacent records so an exact Split-JD evaluation at a compiled
    // window edge can correct a scalar-ET record estimate in either direction.
    if (first > 0) --first;
    if (last < record_count - 1) ++last;
    if (last < first) {
        return false;
    }
    *first_record_index = first;
    *selected_record_count = last - first + 1;
    return true;
}

bool compile_spk_segment_type2_or_3(
    const SpkKernel& kernel,
    const SpkSegment& segment,
    double required_start_et_seconds,
    double required_end_et_seconds,
    SpkEphemerisData* out
) noexcept {
    SpkChebyshevDirectory directory;
    if (!read_spk_chebyshev_directory(kernel, segment, &directory)) {
        return false;
    }

    const double start_et_seconds =
        segment.start_et_seconds > required_start_et_seconds ? segment.start_et_seconds : required_start_et_seconds;
    const double end_et_seconds =
        segment.end_et_seconds < required_end_et_seconds ? segment.end_et_seconds : required_end_et_seconds;

    int first_record_index = 0;
    int selected_record_count = 0;
    if (!select_fixed_record_window(
            directory.init_et_seconds,
            directory.interval_seconds,
            directory.record_count,
            start_et_seconds,
            end_et_seconds,
            &first_record_index,
            &selected_record_count)) {
        return false;
    }

    SpkCompiledSegment compiled;
    compiled.start_et_seconds = start_et_seconds;
    compiled.end_et_seconds = end_et_seconds;
    compiled.target_id = segment.target_id;
    compiled.center_id = segment.center_id;
    compiled.frame_id = segment.frame_id;
    compiled.spk_type = segment.spk_type;
    compiled.record_count = selected_record_count;
    compiled.record_size_doubles = directory.record_size_doubles;
    compiled.first_record_index = first_record_index;
    compiled.init_et_seconds = directory.init_et_seconds;
    compiled.interval_seconds = directory.interval_seconds;

    const int start_address = segment.start_address + first_record_index * directory.record_size_doubles;
    const size_t copy_count =
        static_cast<size_t>(selected_record_count) * static_cast<size_t>(directory.record_size_doubles);
    if (!append_daf_doubles(kernel, start_address, copy_count, &out->double_pool, &compiled.record_offset)) {
        return false;
    }

    out->segments.push_back(compiled);
    return true;
}

bool compile_spk_segment_type20(
    const SpkKernel& kernel,
    const SpkSegment& segment,
    double required_start_et_seconds,
    double required_end_et_seconds,
    SpkEphemerisData* out
) noexcept {
    SpkType20Directory directory;
    if (!read_spk_type20_directory(kernel, segment, &directory)) {
        return false;
    }

    const double start_et_seconds =
        segment.start_et_seconds > required_start_et_seconds ? segment.start_et_seconds : required_start_et_seconds;
    const double end_et_seconds =
        segment.end_et_seconds < required_end_et_seconds ? segment.end_et_seconds : required_end_et_seconds;

    int first_record_index = 0;
    int selected_record_count = 0;
    if (!select_fixed_record_window(
            directory.init_et_seconds,
            directory.interval_seconds,
            directory.record_count,
            start_et_seconds,
            end_et_seconds,
            &first_record_index,
            &selected_record_count)) {
        return false;
    }

    SpkCompiledSegment compiled;
    compiled.start_et_seconds = start_et_seconds;
    compiled.end_et_seconds = end_et_seconds;
    compiled.target_id = segment.target_id;
    compiled.center_id = segment.center_id;
    compiled.frame_id = segment.frame_id;
    compiled.spk_type = segment.spk_type;
    compiled.record_count = selected_record_count;
    compiled.record_size_doubles = directory.record_size_doubles;
    compiled.first_record_index = first_record_index;
    compiled.init_et_seconds = directory.init_et_seconds;
    compiled.interval_seconds = directory.interval_seconds;
    compiled.distance_scale_km = directory.distance_scale_km;
    compiled.time_scale_seconds = directory.time_scale_seconds;
    compiled.type20_init_jd = directory.init_jd;

    const int start_address = segment.start_address + first_record_index * directory.record_size_doubles;
    const size_t copy_count =
        static_cast<size_t>(selected_record_count) * static_cast<size_t>(directory.record_size_doubles);
    if (!append_daf_doubles(kernel, start_address, copy_count, &out->double_pool, &compiled.record_offset)) {
        return false;
    }

    out->segments.push_back(compiled);
    return true;
}

bool compile_spk_segment_type21(
    const SpkKernel& kernel,
    const SpkSegment& segment,
    double required_start_et_seconds,
    double required_end_et_seconds,
    SpkEphemerisData* out
) noexcept {
    SpkType21Directory directory;
    if (!read_spk_type21_directory(kernel, segment, &directory)) {
        return false;
    }

    std::vector<double> epoch_table;
    if (!read_daf_doubles_at_address(kernel, directory.epoch_address, directory.count, &epoch_table)
        || epoch_table.back() < segment.end_et_seconds) {
        return false;
    }
    double last_epoch = -std::numeric_limits<double>::infinity();
    for (const double epoch : epoch_table) {
        if (!std::isfinite(epoch) || epoch <= last_epoch) return false;
        last_epoch = epoch;
    }

    const double start_et_seconds =
        segment.start_et_seconds > required_start_et_seconds ? segment.start_et_seconds : required_start_et_seconds;
    const double end_et_seconds =
        segment.end_et_seconds < required_end_et_seconds ? segment.end_et_seconds : required_end_et_seconds;
    const double* epochs = epoch_table.data();
    const double* epochs_end = epochs + directory.count;
    const int first = static_cast<int>(std::lower_bound(epochs, epochs_end, start_et_seconds) - epochs);
    const int last = static_cast<int>(std::lower_bound(epochs, epochs_end, end_et_seconds) - epochs);
    // The compile window uses scalar ET. Retain adjacent records so a
    // split-JD query on either side of an exact tag can still select it.
    const int first_record_index = std::max(0, first - 1);
    const int last_record_index = std::min(directory.count - 1, last + 1);

    SpkCompiledSegment compiled;
    compiled.start_et_seconds = segment.start_et_seconds;
    compiled.end_et_seconds = segment.end_et_seconds;
    compiled.target_id = segment.target_id;
    compiled.center_id = segment.center_id;
    compiled.frame_id = segment.frame_id;
    compiled.spk_type = segment.spk_type;
    compiled.record_count = last_record_index - first_record_index + 1;
    compiled.record_size_doubles = directory.record_words;
    compiled.first_record_index = first_record_index;
    compiled.type21_maxdim = directory.maxdim;
    compiled.type21_entry_count = directory.count;

    const int record_start_address = segment.start_address + first_record_index * directory.record_words;
    const size_t record_doubles =
        static_cast<size_t>(compiled.record_count) * static_cast<size_t>(compiled.record_size_doubles);
    if (!append_daf_doubles(kernel, record_start_address, record_doubles, &out->double_pool, &compiled.record_offset)) {
        return false;
    }

    compiled.type21_epoch_table_offset = out->double_pool.size();
    out->double_pool.insert(out->double_pool.end(), epoch_table.begin(), epoch_table.end());

    compiled.type21_epoch_dir_count = directory.directory_count;
    if (compiled.type21_epoch_dir_count > 0) {
        if (!append_daf_doubles(
                kernel,
                directory.epoch_address + directory.count,
                static_cast<size_t>(compiled.type21_epoch_dir_count),
                &out->double_pool,
                &compiled.type21_epoch_dir_offset)) {
            return false;
        }
    }

    out->segments.push_back(compiled);
    return true;
}

bool compile_spk_segment_for_range(
    const SpkKernel& kernel,
    const SpkSegment& segment,
    double required_start_et_seconds,
    double required_end_et_seconds,
    SpkEphemerisData* out
) noexcept {
    if (!out
        || !spk_segment_is_supported(segment)
        || !intervals_overlap(
            segment.start_et_seconds,
            segment.end_et_seconds,
            required_start_et_seconds,
            required_end_et_seconds)) {
        return true;
    }
    if (segment.spk_type == 2 || segment.spk_type == 3) {
        return compile_spk_segment_type2_or_3(kernel, segment, required_start_et_seconds, required_end_et_seconds, out);
    }
    if (segment.spk_type == 20) {
        return compile_spk_segment_type20(kernel, segment, required_start_et_seconds, required_end_et_seconds, out);
    }
    if (segment.spk_type == 21) {
        return compile_spk_segment_type21(kernel, segment, required_start_et_seconds, required_end_et_seconds, out);
    }
    return false;
}

bool compile_spk_pair_for_range(
    const SpkKernel& kernel,
    int target_id,
    int center_id,
    double required_start_et_seconds,
    double required_end_et_seconds,
    SpkEphemerisData* out
) noexcept {
    for (size_t i = 0; i < kernel.index.segments.size(); ++i) {
        const SpkSegment& segment = kernel.index.segments[i];
        if (segment.target_id == target_id
            && segment.center_id == center_id
            && !compile_spk_segment_for_range(
                kernel,
                segment,
                required_start_et_seconds,
                required_end_et_seconds,
                out)) {
            return false;
        }
    }
    return true;
}

bool compile_spk_path_for_range(
    const SpkKernel& kernel,
    const std::vector<SpkPathStep>& path,
    double required_start_et_seconds,
    double required_end_et_seconds,
    SpkEphemerisData* out
) noexcept {
    for (size_t i = 0; i < path.size(); ++i) {
        const SpkPathStep& step = path[i];
        if (step.parent_index < 0) {
            continue;
        }
        if (!compile_spk_pair_for_range(
                kernel,
                step.edge_target_id,
                step.edge_center_id,
                required_start_et_seconds,
                required_end_et_seconds,
                out)) {
            return false;
        }
    }
    return true;
}

const SpkCompiledSegment* find_compiled_spk_segment(
    const SpkEphemerisData& data,
    int target_id,
    int center_id,
    double et_seconds,
    const SplitJulianDate* jd_tdb
) noexcept {
    if (!jd_tdb && !std::isfinite(et_seconds)) {
        return 0;
    }
    for (size_t i = 0; i < data.segments.size(); ++i) {
        const SpkCompiledSegment& segment = data.segments[i];
        if (segment.target_id == target_id
            && segment.center_id == center_id
            && segment_contains_time(segment, et_seconds, jd_tdb)) {
            return &segment;
        }
    }
    return 0;
}

bool eval_compiled_spk_segment(
    const SpkEphemerisData& data,
    const SpkCompiledSegment& segment,
    double et_seconds,
    const SplitJulianDate* jd_tdb,
    bool compute_velocity,
    CartesianState* out,
    bool compute_acceleration
) noexcept {
    // The caller has already selected a covering segment.
    if (segment.spk_type == 21) {
        if (segment.type21_entry_count <= 0 || segment.record_size_doubles <= 0
            || !pool_has_range(data, segment.type21_epoch_table_offset, static_cast<size_t>(segment.type21_entry_count))) {
            return false;
        }
        const double* epoch_table = &data.double_pool[segment.type21_epoch_table_offset];
        size_t record_index = 0;
        if (!lower_type21_epoch(epoch_table, static_cast<size_t>(segment.type21_entry_count),
                et_seconds, jd_tdb, &record_index)
            || record_index >= static_cast<size_t>(segment.type21_entry_count)) {
            return false;
        }
        const int local_index = static_cast<int>(record_index) - segment.first_record_index;
        if (local_index < 0 || local_index >= segment.record_count) {
            return false;
        }
        const size_t record_offset =
            segment.record_offset + static_cast<size_t>(local_index) * static_cast<size_t>(segment.record_size_doubles);
        if (!pool_has_range(data, record_offset, static_cast<size_t>(segment.record_size_doubles))) {
            return false;
        }
        return eval_type21_record(
            et_seconds, jd_tdb, data.double_pool.data() + record_offset,
            static_cast<size_t>(segment.record_size_doubles), segment.type21_maxdim, compute_velocity, out);
    }

    if (segment.spk_type != 2 && segment.spk_type != 3 && segment.spk_type != 20) {
        return false;
    }
    if (segment.interval_seconds <= 0.0 || segment.record_count <= 0 || segment.record_size_doubles <= 0) {
        return false;
    }

    int record_index = 0;
    const int total_record_count = segment.first_record_index + segment.record_count;
    const bool type20 = segment.spk_type == 20;
    SplitJulianDate scalar_type20_epoch;
    if (type20 && !jd_tdb) {
        if (!add_spk_split_seconds(SPLIT_JD_J2000, et_seconds, &scalar_type20_epoch)) {
            return false;
        }
        jd_tdb = &scalar_type20_epoch;
    }
    if (!select_fixed_record_index(
            segment.init_et_seconds,
            segment.interval_seconds,
            total_record_count,
            et_seconds,
            jd_tdb,
            type20 ? &segment.type20_init_jd : nullptr,
            &record_index)) {
        return false;
    }
    record_index = clamp_int(
        record_index,
        segment.first_record_index,
        segment.first_record_index + segment.record_count - 1);
    const int local_index = record_index - segment.first_record_index;
    const size_t record_offset =
        segment.record_offset + static_cast<size_t>(local_index) * static_cast<size_t>(segment.record_size_doubles);
    const size_t record_doubles = static_cast<size_t>(segment.record_size_doubles);
    if (!pool_has_range(data, record_offset, record_doubles)) {
        return false;
    }

    const double* record = data.double_pool.data() + record_offset;

    if (type20) {
        SpkType20Directory directory;
        directory.distance_scale_km = segment.distance_scale_km;
        directory.time_scale_seconds = segment.time_scale_seconds;
        directory.init_et_seconds = segment.init_et_seconds;
        directory.init_jd = segment.type20_init_jd;
        directory.interval_seconds = segment.interval_seconds;
        directory.record_size_doubles = segment.record_size_doubles;
        directory.record_count = segment.first_record_index + segment.record_count;
        return eval_type20_record(
            record, segment.record_size_doubles, *jd_tdb, directory,
            record_index, compute_velocity, out, compute_acceleration);
    }

    return eval_chebyshev_record(
        segment.spk_type, record, segment.record_size_doubles, et_seconds, jd_tdb,
        compute_velocity, out, compute_acceleration);
}

bool eval_compiled_direct_state(
    const SpkEphemerisData& data,
    int target_id,
    int center_id,
    double et_seconds,
    const SplitJulianDate* jd_tdb,
    bool compute_velocity,
    CartesianState* out,
    bool compute_acceleration
) noexcept {
    const SpkCompiledSegment* segment = find_compiled_spk_segment(
        data, target_id, center_id, et_seconds, jd_tdb);
    return segment && eval_compiled_spk_segment(
        data, *segment, et_seconds, jd_tdb, compute_velocity, out, compute_acceleration);
}

bool compiled_path_contains_node(const std::vector<SpkPathStep>& steps, int node_id) noexcept {
    for (size_t i = 0; i < steps.size(); ++i) {
        if (steps[i].node_id == node_id) {
            return true;
        }
    }
    return false;
}

bool find_compiled_spk_path(
    const SpkEphemerisData& data,
    int target_id,
    int center_id,
    double et_seconds,
    const SplitJulianDate* jd_tdb,
    std::vector<SpkPathStep>* out
) noexcept {
    if (!out) {
        return false;
    }
    out->clear();
    if (target_id == center_id) {
        SpkPathStep root;
        root.node_id = target_id;
        out->push_back(root);
        return true;
    }

    std::vector<SpkPathStep> queue;
    SpkPathStep root;
    root.node_id = target_id;
    queue.push_back(root);

    for (size_t cursor = 0; cursor < queue.size(); ++cursor) {
        const int current_id = queue[cursor].node_id;
        for (size_t i = 0; i < data.segments.size(); ++i) {
            const SpkCompiledSegment& segment = data.segments[i];
            if (!segment_contains_time(segment, et_seconds, jd_tdb)) {
                continue;
            }

            bool reversed = false;
            int next_id = 0;
            if (segment.target_id == current_id) {
                next_id = segment.center_id;
                reversed = false;
            } else if (segment.center_id == current_id) {
                next_id = segment.target_id;
                reversed = true;
            } else {
                continue;
            }
            if (compiled_path_contains_node(queue, next_id)) {
                continue;
            }

            SpkPathStep step;
            step.node_id = next_id;
            step.parent_index = static_cast<int>(cursor);
            step.edge_target_id = segment.target_id;
            step.edge_center_id = segment.center_id;
            step.edge_reversed = reversed;
            queue.push_back(step);

            if (next_id == center_id) {
                std::vector<SpkPathStep> path;
                int index = static_cast<int>(queue.size()) - 1;
                while (index >= 0) {
                    path.push_back(queue[static_cast<size_t>(index)]);
                    index = queue[static_cast<size_t>(index)].parent_index;
                }
                for (std::vector<SpkPathStep>::reverse_iterator it = path.rbegin(); it != path.rend(); ++it) {
                    out->push_back(*it);
                }
                return true;
            }
        }
    }
    return false;
}

bool eval_compiled_relative_state(
    const SpkEphemerisData& data,
    int target_id,
    int center_id,
    double et_seconds,
    const SplitJulianDate* jd_tdb,
    bool compute_velocity,
    CartesianState* out,
    bool compute_acceleration
) noexcept {
    if (!out) {
        return false;
    }
    if (target_id == center_id) {
        *out = CartesianState();
        return true;
    }

    // A one-edge path wins the graph search regardless of other edges.
    // Take the first covering edge in the same order (including reversed
    // edges). A failure to evaluate that edge is not a reason to change routes.
    for (const auto& segment : data.segments) {
        const bool forward = segment.target_id == target_id && segment.center_id == center_id;
        const bool reversed = segment.target_id == center_id && segment.center_id == target_id;
        if ((!forward && !reversed) || !segment_contains_time(segment, et_seconds, jd_tdb)) continue;
        CartesianState edge;
        if (!eval_compiled_spk_segment(data, segment, et_seconds, jd_tdb, compute_velocity,
                &edge, compute_acceleration)) return false;
        *out = CartesianState();
        if (reversed) subtract_state_in_place(out, edge);
        else add_state_in_place(out, edge);
        return true;
    }

    std::vector<SpkPathStep> path;
    if (!find_compiled_spk_path(
            data, target_id, center_id, et_seconds, jd_tdb, &path)) {
        return false;
    }

    CartesianState result = CartesianState();
    for (size_t i = 1; i < path.size(); ++i) {
        const SpkPathStep& step = path[i];
        CartesianState edge_state;
        if (!eval_compiled_direct_state(
                data,
                step.edge_target_id,
                step.edge_center_id,
                et_seconds,
                jd_tdb,
                compute_velocity,
                &edge_state,
                compute_acceleration)) {
            return false;
        }
        if (step.edge_reversed) {
            subtract_state_in_place(&result, edge_state);
        } else {
            add_state_in_place(&result, edge_state);
        }
    }

    *out = result;
    return true;
}

bool compiled_spk_data_has_type21(const SpkEphemerisData& data) noexcept {
    for (size_t i = 0; i < data.segments.size(); ++i) {
        if (data.segments[i].spk_type == 21) {
            return true;
        }
    }
    return false;
}

bool finite_difference_spk_acceleration(
    const SpkEphemerisData& data,
    const SplitJulianDate& jd_tdb,
    Vector3* out
) noexcept {
    const double available_before = split_days_from_double(jd_tdb, data.jd_tdb_start);
    const double available_after = -split_days_from_double(jd_tdb, data.jd_tdb_end);
    if (!out || !split_julian_date_is_finite(jd_tdb)
        || !std::isfinite(available_before) || !std::isfinite(available_after)
        || available_before < 0.0 || available_after < 0.0) {
        return false;
    }
    if (data.target_id == data.center_id) {
        *out = Vector3();
        return true;
    }

    double dt = SPK_ACCELERATION_STEP_DAYS;
    if (available_before >= dt && available_after >= dt) {
        SplitJulianDate before_jd;
        SplitJulianDate after_jd;
        if (!add_days_to_split_jd(jd_tdb, -dt, &before_jd)
            || !add_days_to_split_jd(jd_tdb, dt, &after_jd)) {
            return false;
        }
        CartesianState before;
        CartesianState after;
        if (!eval_compiled_relative_state(
                data,
                data.target_id,
                data.center_id,
                jd_tdb_to_et_seconds(before_jd),
                &before_jd,
                true,
                &before, false)
            || !eval_compiled_relative_state(
                data,
                data.target_id,
                data.center_id,
                jd_tdb_to_et_seconds(after_jd),
                &after_jd,
                true,
                &after, false)) {
            return false;
        }
        const double scale = 1.0 / (2.0 * dt);
        out->x = (after.velocity_au_per_day.x - before.velocity_au_per_day.x) * scale;
        out->y = (after.velocity_au_per_day.y - before.velocity_au_per_day.y) * scale;
        out->z = (after.velocity_au_per_day.z - before.velocity_au_per_day.z) * scale;
        return true;
    }

    if (available_after > 0.0 && available_before <= available_after) {
        dt = std::min(dt, available_after);
        SplitJulianDate after_jd;
        if (!add_days_to_split_jd(jd_tdb, dt, &after_jd)) {
            return false;
        }
        CartesianState current;
        CartesianState after;
        if (dt <= 0.0
            || !eval_compiled_relative_state(
                data,
                data.target_id,
                data.center_id,
                jd_tdb_to_et_seconds(jd_tdb),
                &jd_tdb,
                true,
                &current, false)
            || !eval_compiled_relative_state(
                data,
                data.target_id,
                data.center_id,
                jd_tdb_to_et_seconds(after_jd),
                &after_jd,
                true,
                &after, false)) {
            return false;
        }
        const double scale = 1.0 / dt;
        out->x = (after.velocity_au_per_day.x - current.velocity_au_per_day.x) * scale;
        out->y = (after.velocity_au_per_day.y - current.velocity_au_per_day.y) * scale;
        out->z = (after.velocity_au_per_day.z - current.velocity_au_per_day.z) * scale;
        return true;
    }

    if (available_before > 0.0) {
        dt = std::min(dt, available_before);
        SplitJulianDate before_jd;
        if (!add_days_to_split_jd(jd_tdb, -dt, &before_jd)) {
            return false;
        }
        CartesianState before;
        CartesianState current;
        if (dt <= 0.0
            || !eval_compiled_relative_state(
                data,
                data.target_id,
                data.center_id,
                jd_tdb_to_et_seconds(before_jd),
                &before_jd,
                true,
                &before, false)
            || !eval_compiled_relative_state(
                data,
                data.target_id,
                data.center_id,
                jd_tdb_to_et_seconds(jd_tdb),
                &jd_tdb,
                true,
                &current, false)) {
            return false;
        }
        const double scale = 1.0 / dt;
        out->x = (current.velocity_au_per_day.x - before.velocity_au_per_day.x) * scale;
        out->y = (current.velocity_au_per_day.y - before.velocity_au_per_day.y) * scale;
        out->z = (current.velocity_au_per_day.z - before.velocity_au_per_day.z) * scale;
        return true;
    }

    return false;
}

}  // namespace

bool load_spk_kernel_from_source(SpkByteSource source, SpkKernel* out) noexcept {
    if (!out || !source.read || source.byte_count < DAF_RECORD_BYTES) {
        return false;
    }

    SpkKernel parsed;
    parsed.source = source;

    uint8_t first_record[DAF_RECORD_BYTES];
    if (!read_record(parsed, 1, first_record)) {
        return false;
    }

    if (std::memcmp(first_record, "DAF/SPK", 7) != 0) {
        return false;
    }

    int32_t nd = 0;
    int32_t ni = 0;
    int32_t first_summary_record = 0;
    int32_t last_summary_record = 0;
    int32_t free_address = 0;
    if (!read_i32_le(first_record, sizeof(first_record), 8, &nd)
        || !read_i32_le(first_record, sizeof(first_record), 12, &ni)
        || !read_i32_le(first_record, sizeof(first_record), 76, &first_summary_record)
        || !read_i32_le(first_record, sizeof(first_record), 80, &last_summary_record)
        || !read_i32_le(first_record, sizeof(first_record), 84, &free_address)) {
        return false;
    }
    if (nd != 2 || ni != 6 || first_summary_record <= 0 || last_summary_record <= 0 || free_address <= 0) {
        return false;
    }
    if (!record_number_in_source(first_summary_record, source.byte_count)
        || !record_number_in_source(last_summary_record, source.byte_count)) {
        return false;
    }

    char binary_format[9] = { 0 };
    std::memcpy(binary_format, first_record + 88, 8);
    if (std::memcmp(binary_format, "BIG-IEEE", 8) == 0) {
        return false;
    }

    parsed.index.little_endian = true;
    parsed.index.first_summary_record = first_summary_record;
    parsed.index.last_summary_record = last_summary_record;
    parsed.index.free_address = free_address;

    const int integer_word_count = (ni + 1) / 2;
    const int summary_size_bytes = (nd + integer_word_count) * 8;
    if (summary_size_bytes <= 0 || summary_size_bytes > DAF_RECORD_BYTES - 24) {
        return false;
    }

    int record_number = first_summary_record;
    int guard = 0;
    while (record_number != 0) {
        if (!record_number_in_source(record_number, source.byte_count)
            || ++guard > static_cast<int>(source.byte_count / DAF_RECORD_BYTES) + 1) {
            return false;
        }

        uint8_t record[DAF_RECORD_BYTES];
        if (!read_record(parsed, record_number, record)) {
            return false;
        }

        double next_record_double = 0.0;
        double summary_count_double = 0.0;
        if (!read_f64_le(record, sizeof(record), 0, &next_record_double)
            || !read_f64_le(record, sizeof(record), 16, &summary_count_double)) {
            return false;
        }

        int next_record = 0;
        int summary_count = 0;
        if (!double_to_nonnegative_int(summary_count_double, &summary_count)
            || !double_to_nonnegative_int(next_record_double, &next_record)
            || summary_count < 0
            || 24 + summary_count * summary_size_bytes > DAF_RECORD_BYTES) {
            return false;
        }

        for (int summary_index = 0; summary_index < summary_count; ++summary_index) {
            const size_t offset = 24 + static_cast<size_t>(summary_index) * summary_size_bytes;
            SpkSegment segment;
            int32_t target_id = 0;
            int32_t center_id = 0;
            int32_t frame_id = 0;
            int32_t spk_type = 0;
            int32_t start_address = 0;
            int32_t end_address = 0;
            if (!read_f64_le(record, sizeof(record), offset, &segment.start_et_seconds)
                || !read_f64_le(record, sizeof(record), offset + 8, &segment.end_et_seconds)
                || !read_i32_le(record, sizeof(record), offset + 16, &target_id)
                || !read_i32_le(record, sizeof(record), offset + 20, &center_id)
                || !read_i32_le(record, sizeof(record), offset + 24, &frame_id)
                || !read_i32_le(record, sizeof(record), offset + 28, &spk_type)
                || !read_i32_le(record, sizeof(record), offset + 32, &start_address)
                || !read_i32_le(record, sizeof(record), offset + 36, &end_address)) {
                return false;
            }

            segment.target_id = target_id;
            segment.center_id = center_id;
            segment.frame_id = frame_id;
            segment.spk_type = spk_type;
            segment.start_address = start_address;
            segment.end_address = end_address;
            segment.summary_record = record_number;
            segment.summary_index = summary_index;

            if (!std::isfinite(segment.start_et_seconds)
                || !std::isfinite(segment.end_et_seconds)
                || segment.end_et_seconds < segment.start_et_seconds
                || segment.start_address <= 0
                || segment.end_address < segment.start_address) {
                return false;
            }
            const uint64_t segment_offset = static_cast<uint64_t>(segment.start_address - 1) * 8u;
            const uint64_t segment_bytes = static_cast<uint64_t>(segment.end_address - segment.start_address + 1) * 8u;
            if (segment_bytes > static_cast<uint64_t>(std::numeric_limits<size_t>::max())
                || !checked_source_range(source.byte_count, segment_offset, static_cast<size_t>(segment_bytes))) {
                return false;
            }
            parsed.index.segments.push_back(segment);
        }

        record_number = next_record;
    }

    *out = parsed;
    return true;
}

SpkByteSource make_file_source(const std::string& path) noexcept {
    SpkByteSource source;
    uint64_t size = 0;
    if (path.empty() || !file_size_bytes(path, &size)) {
        return source;
    }

    SpkFileSource* file_source = new (std::nothrow) SpkFileSource();
    if (!file_source) {
        return source;
    }
    file_source->path = path;

    source.user_data = file_source;
    source.byte_count = size;
    source.read = read_file_source_range;
    source.destroy = destroy_file_source;
    return source;
}

SpkByteSource make_memory_source(const void* bytes, size_t byte_count) noexcept {
    SpkByteSource source;
    if (!bytes || byte_count == 0) {
        return source;
    }

    SpkMemorySource* memory_source = new (std::nothrow) SpkMemorySource();
    if (!memory_source) {
        return source;
    }
    memory_source->bytes = static_cast<const uint8_t*>(bytes);
    memory_source->byte_count = byte_count;

    source.user_data = memory_source;
    source.byte_count = byte_count;
    source.read = read_memory_source_range;
    source.destroy = destroy_memory_source;
    return source;
}

bool load_spk_kernel(const std::string& path, SpkKernel* out) noexcept {
    if (!out) {
        return false;
    }
    destroy_spk_source(&out->source);
    *out = SpkKernel();

    SpkByteSource source = make_file_source(path);
    if (!source.read) {
        return false;
    }
    if (!load_spk_kernel_from_source(source, out)) {
        destroy_spk_source(&source);
        return false;
    }
    return true;
}

bool compile_spk_kernel(SpkByteSource source, SpkKernel** out) noexcept {
    if (!out) {
        destroy_spk_source(&source);
        return false;
    }
    *out = 0;

    SpkKernel* kernel = new (std::nothrow) SpkKernel();
    if (!kernel) {
        destroy_spk_source(&source);
        return false;
    }
    if (!load_spk_kernel_from_source(source, kernel)) {
        destroy_spk_source(&source);
        delete kernel;
        return false;
    }
    *out = kernel;
    return true;
}

bool compile_spk_kernel_from_file(const std::string& path, SpkKernel** out) noexcept {
    return compile_spk_kernel(make_file_source(path), out);
}

bool compile_spk_kernel_from_memory(const void* bytes, size_t byte_count, SpkKernel** out) noexcept {
    return compile_spk_kernel(make_memory_source(bytes, byte_count), out);
}

void spk_kernel_destroy(SpkKernel* data) noexcept {
    if (data) {
        destroy_spk_source(&data->source);
    }
    delete data;
}

void spk_kernel_destroy_void(void* data) noexcept {
    spk_kernel_destroy(static_cast<SpkKernel*>(data));
}

bool compile_spk_ephemeris_data_from_source(
    SpkByteSource source,
    int target_id,
    int center_id,
    double jd_tdb_start,
    double jd_tdb_end,
    SpkEphemerisData** out
) noexcept {
    if (!out) {
        destroy_spk_source(&source);
        return false;
    }
    *out = 0;
    if (!finite_ordered_range(jd_tdb_start, jd_tdb_end)) {
        destroy_spk_source(&source);
        return false;
    }

    SpkKernel* kernel = 0;
    if (!compile_spk_kernel(source, &kernel)) {
        return false;
    }
    const bool ok = compile_spk_ephemeris_data_from_kernel(
        *kernel,
        target_id,
        center_id,
        jd_tdb_start,
        jd_tdb_end,
        out);
    spk_kernel_destroy(kernel);
    return ok;
}

bool compile_spk_ephemeris_data_from_kernel(
    const SpkKernel& kernel,
    int target_id,
    int center_id,
    double jd_tdb_start,
    double jd_tdb_end,
    SpkEphemerisData** out
) noexcept {
    if (!out) {
        return false;
    }
    *out = 0;
    if (!finite_ordered_range(jd_tdb_start, jd_tdb_end)) {
        return false;
    }

    const SpkCompileRange range(jd_tdb_start, jd_tdb_end);
    if (!spk_relative_covers_jd_range(kernel, target_id, center_id, range)) {
        return false;
    }

    SpkEphemerisData* data = new (std::nothrow) SpkEphemerisData();
    if (!data) {
        return false;
    }
    data->target_id = target_id;
    data->center_id = center_id;
    data->jd_tdb_start = jd_tdb_start;
    data->jd_tdb_end = jd_tdb_end;

    const double start_et_seconds = jd_tdb_to_et_seconds(jd_tdb_start);
    const double end_et_seconds = jd_tdb_to_et_seconds(jd_tdb_end);
    std::vector<SpkPathStep> path;
    const bool ok =
        find_spk_pair_path_for_et_range(kernel, target_id, center_id, start_et_seconds, end_et_seconds, &path)
        && compile_spk_path_for_range(kernel, path, start_et_seconds, end_et_seconds, data);

    if (!ok || (target_id != center_id && data->segments.empty())) {
        delete data;
        return false;
    }

    *out = data;
    return true;
}

bool compile_spk_ephemeris_data_from_file(
    const std::string& path,
    int target_id,
    int center_id,
    double jd_tdb_start,
    double jd_tdb_end,
    SpkEphemerisData** out
) noexcept {
    if (!out) {
        return false;
    }
    return compile_spk_ephemeris_data_from_source(
        make_file_source(path),
        target_id,
        center_id,
        jd_tdb_start,
        jd_tdb_end,
        out);
}

bool calc_spk_state_void(const SplitJulianDate& jd_tdb, const void* data, CartesianState* out) noexcept;

bool calc_spk_position_void(const SplitJulianDate& jd_tdb, const void* data, Vector3* out) noexcept {
    const SpkEphemerisData* spk_data = static_cast<const SpkEphemerisData*>(data);
    if (!out || !spk_data || !split_julian_date_is_finite(jd_tdb)
        || split_days_from_double(jd_tdb, spk_data->jd_tdb_start) < 0.0
        || split_days_from_double(jd_tdb, spk_data->jd_tdb_end) > 0.0) {
        return false;
    }
    CartesianState state;
    if (!eval_compiled_relative_state(
            *spk_data,
            spk_data->target_id,
            spk_data->center_id,
            jd_tdb_to_et_seconds(jd_tdb),
            &jd_tdb,
            false,
            &state, false)) {
        return false;
    }
    *out = state.position_au;
    return true;
}

bool calc_spk_velocity_void(const SplitJulianDate& jd_tdb, const void* data, Vector3* out) noexcept {
    const SpkEphemerisData* spk_data = static_cast<const SpkEphemerisData*>(data);
    if (!out || !spk_data || !split_julian_date_is_finite(jd_tdb)
        || split_days_from_double(jd_tdb, spk_data->jd_tdb_start) < 0.0
        || split_days_from_double(jd_tdb, spk_data->jd_tdb_end) > 0.0) {
        return false;
    }
    CartesianState state;
    if (!eval_compiled_relative_state(
            *spk_data,
            spk_data->target_id,
            spk_data->center_id,
            jd_tdb_to_et_seconds(jd_tdb),
            &jd_tdb,
            true,
            &state, false)) {
        return false;
    }
    *out = state.velocity_au_per_day;
    return true;
}

bool calc_spk_position_velocity_void(
    const SplitJulianDate& jd_tdb, const void* data,
    Vector3* position, Vector3* velocity
) noexcept {
    const SpkEphemerisData* spk_data = static_cast<const SpkEphemerisData*>(data);
    if (!position || !velocity || !spk_data || !split_julian_date_is_finite(jd_tdb)
        || split_days_from_double(jd_tdb, spk_data->jd_tdb_start) < 0.0
        || split_days_from_double(jd_tdb, spk_data->jd_tdb_end) > 0.0) {
        return false;
    }
    CartesianState state;
    if (!eval_compiled_relative_state(
            *spk_data, spk_data->target_id, spk_data->center_id,
            jd_tdb_to_et_seconds(jd_tdb), &jd_tdb, true, &state, false)) {
        return false;
    }
    *position = state.position_au;
    *velocity = state.velocity_au_per_day;
    return true;
}

bool calc_spk_acceleration_void(const SplitJulianDate& jd_tdb, const void* data, Vector3* out) noexcept {
    const SpkEphemerisData* spk_data = static_cast<const SpkEphemerisData*>(data);
    if (!out || !spk_data || !split_julian_date_is_finite(jd_tdb)
        || split_days_from_double(jd_tdb, spk_data->jd_tdb_start) < 0.0
        || split_days_from_double(jd_tdb, spk_data->jd_tdb_end) > 0.0) {
        return false;
    }
    if (compiled_spk_data_has_type21(*spk_data)) {
        return finite_difference_spk_acceleration(*spk_data, jd_tdb, out);
    }
    CartesianState state;
    if (!eval_compiled_relative_state(
            *spk_data,
            spk_data->target_id,
            spk_data->center_id,
            jd_tdb_to_et_seconds(jd_tdb),
            &jd_tdb,
            false,
            &state, true)) {
        return false;
    }
    *out = state.acceleration_au_per_day2;
    return true;
}

bool compiled_spk_data_supports_acceleration(const SpkEphemerisData* data) noexcept {
    if (!data) {
        return false;
    }
    return true;
}

bool compile_spk_ephemeris_block_from_source(
    SpkByteSource source,
    int target_id,
    int center_id,
    double jd_tdb_start,
    double jd_tdb_end,
    StorageEphemerisBlock* out
) noexcept {
    if (!out) {
        destroy_spk_source(&source);
        return false;
    }
    *out = StorageEphemerisBlock();

    SpkEphemerisData* data = 0;
    if (!compile_spk_ephemeris_data_from_source(
            source,
            target_id,
            center_id,
            jd_tdb_start,
            jd_tdb_end,
            &data)) {
        return false;
    }

    out->cache_id = 0;
    out->format = EphemerisBlockFormat::Spk;
    out->position = calc_spk_position_void;
    out->velocity = calc_spk_velocity_void;
    out->position_velocity = calc_spk_position_velocity_void;
    out->acceleration = compiled_spk_data_supports_acceleration(data)
        ? calc_spk_acceleration_void
        : 0;
    out->state = calc_spk_state_void;
    out->destroy_element = spk_ephemeris_data_destroy_void;
    out->data_vector.push_back(data);
    out->total_bytes = sizeof(SpkEphemerisData)
        + data->segments.capacity() * sizeof(SpkCompiledSegment)
        + data->double_pool.capacity() * sizeof(double);
    return true;
}

bool compile_spk_ephemeris_block_from_kernel(
    const SpkKernel& kernel,
    int target_id,
    int center_id,
    double jd_tdb_start,
    double jd_tdb_end,
    StorageEphemerisBlock* out
) noexcept {
    if (!out) {
        return false;
    }
    *out = StorageEphemerisBlock();

    SpkEphemerisData* data = 0;
    if (!compile_spk_ephemeris_data_from_kernel(
            kernel,
            target_id,
            center_id,
            jd_tdb_start,
            jd_tdb_end,
            &data)) {
        return false;
    }

    out->cache_id = 0;
    out->format = EphemerisBlockFormat::Spk;
    out->position = calc_spk_position_void;
    out->velocity = calc_spk_velocity_void;
    out->position_velocity = calc_spk_position_velocity_void;
    out->acceleration = compiled_spk_data_supports_acceleration(data)
        ? calc_spk_acceleration_void
        : 0;
    out->state = calc_spk_state_void;
    out->destroy_element = spk_ephemeris_data_destroy_void;
    out->data_vector.push_back(data);
    out->total_bytes = sizeof(SpkEphemerisData)
        + data->segments.capacity() * sizeof(SpkCompiledSegment)
        + data->double_pool.capacity() * sizeof(double);
    return true;
}

bool compile_spk_ephemeris_block_from_file(
    const std::string& path,
    int target_id,
    int center_id,
    double jd_tdb_start,
    double jd_tdb_end,
    StorageEphemerisBlock* out
) noexcept {
    if (!out) {
        return false;
    }
    return compile_spk_ephemeris_block_from_source(
        make_file_source(path),
        target_id,
        center_id,
        jd_tdb_start,
        jd_tdb_end,
        out);
}

bool calc_spk_state(const SplitJulianDate& jd_tdb, const SpkEphemerisData* data, CartesianState* out) noexcept {
    if (!data || !out || !split_julian_date_is_finite(jd_tdb)) {
        return false;
    }
    if (split_days_from_double(jd_tdb, data->jd_tdb_start) < 0.0
        || split_days_from_double(jd_tdb, data->jd_tdb_end) > 0.0) {
        return false;
    }
    if (data->target_id == data->center_id) {
        *out = CartesianState();
        return true;
    }

    const double et_seconds = jd_tdb_to_et_seconds(jd_tdb);
    if (!eval_compiled_relative_state(
            *data, data->target_id, data->center_id, et_seconds, &jd_tdb,
            true, out, true)) {
        return false;
    }
    if (compiled_spk_data_has_type21(*data)) {
        finite_difference_spk_acceleration(*data, jd_tdb, &out->acceleration_au_per_day2);
    }
    return true;
}

bool calc_spk_state_void(const SplitJulianDate& jd_tdb, const void* data, CartesianState* out) noexcept {
    return calc_spk_state(jd_tdb, static_cast<const SpkEphemerisData*>(data), out);
}

void spk_ephemeris_data_destroy(SpkEphemerisData* data) noexcept {
    delete data;
}

void spk_ephemeris_data_destroy_void(void* data) noexcept {
    spk_ephemeris_data_destroy(static_cast<SpkEphemerisData*>(data));
}

const SpkSegment* find_spk_segment(
    const SpkKernel& kernel,
    int target_id,
    int center_id,
    double et_seconds
) noexcept {
    if (!std::isfinite(et_seconds)) {
        return 0;
    }
    for (size_t i = 0; i < kernel.index.segments.size(); ++i) {
        const SpkSegment& segment = kernel.index.segments[i];
        if (segment.target_id == target_id
            && segment.center_id == center_id
            && spk_segment_is_supported(segment)
            && et_seconds >= segment.start_et_seconds
            && et_seconds <= segment.end_et_seconds) {
            return &segment;
        }
    }
    return 0;
}

const SpkSegment* find_spk_segment(
    const SpkKernel& kernel,
    int target_id,
    int center_id,
    const SplitJulianDate& jd_tdb
) noexcept {
    if (!split_julian_date_is_finite(jd_tdb)) return 0;
    const double et_seconds = jd_tdb_to_et_seconds(jd_tdb);
    for (size_t i = 0; i < kernel.index.segments.size(); ++i) {
        const SpkSegment& segment = kernel.index.segments[i];
        if (segment.target_id == target_id
            && segment.center_id == center_id
            && spk_segment_is_supported(segment)
            && segment_contains_time(segment, et_seconds, &jd_tdb)) {
            return &segment;
        }
    }
    return 0;
}

bool eval_spk_segment_type2(
    const SpkKernel& kernel,
    const SpkSegment& segment,
    double et_seconds,
    bool compute_velocity,
    CartesianState* out
) noexcept {
    if (!out || segment.spk_type != 2 || et_seconds < segment.start_et_seconds || et_seconds > segment.end_et_seconds) {
        return false;
    }

    return eval_spk_segment(kernel, segment, et_seconds, compute_velocity, out);
}

bool eval_spk_segment(
    const SpkKernel& kernel,
    const SpkSegment& segment,
    double et_seconds,
    bool compute_velocity,
    CartesianState* out
) noexcept {
    return eval_spk_segment(
        kernel, segment, et_seconds, nullptr, compute_velocity, out);
}

bool eval_spk_segment(
    const SpkKernel& kernel,
    const SpkSegment& segment,
    double et_seconds,
    const SplitJulianDate* jd_tdb,
    bool compute_velocity,
    CartesianState* out
) noexcept {
    if (!out || !segment_contains_time(segment, et_seconds, jd_tdb)) {
        return false;
    }
    if (segment.spk_type == 21) {
        return eval_spk_segment_type21(
            kernel, segment, et_seconds, jd_tdb, compute_velocity, out);
    }
    if (segment.spk_type == 20) {
        SpkType20Directory directory;
        if (!read_spk_type20_directory(kernel, segment, &directory)) {
            return false;
        }
        SplitJulianDate scalar_epoch;
        if (!jd_tdb) {
            if (!add_spk_split_seconds(SPLIT_JD_J2000, et_seconds, &scalar_epoch)) {
                return false;
            }
            jd_tdb = &scalar_epoch;
        }

        int record_index = 0;
        if (!select_fixed_record_index(
                directory.init_et_seconds,
                directory.interval_seconds,
                directory.record_count,
                et_seconds,
                jd_tdb,
                &directory.init_jd,
                &record_index)) {
            return false;
        }
        const int record_start_address = segment.start_address + record_index * directory.record_size_doubles;
        const uint64_t record_offset = static_cast<uint64_t>(record_start_address - 1) * 8u;
        const size_t record_byte_count = static_cast<size_t>(directory.record_size_doubles) * 8u;
        if (!checked_source_range(kernel.source.byte_count, record_offset, record_byte_count)) {
            return false;
        }

        std::vector<uint8_t> record(record_byte_count);
        if (!read_spk_range(kernel, record_offset, &record[0], record.size())) {
            return false;
        }
        return eval_type20_record(
            record.data(), directory.record_size_doubles, *jd_tdb, directory,
            record_index, compute_velocity, out, true);
    }
    if (segment.spk_type != 2 && segment.spk_type != 3) {
        return false;
    }

    SpkChebyshevDirectory directory;
    if (!read_spk_chebyshev_directory(kernel, segment, &directory)) {
        return false;
    }
    if (!et_interval_contains_time(
            directory.init_et_seconds,
            directory.init_et_seconds
                + directory.interval_seconds * directory.record_count,
            et_seconds,
            jd_tdb)) {
        return false;
    }

    int record_index = 0;
    if (!select_spk_fixed_record_index(
            directory.init_et_seconds,
            directory.interval_seconds,
            directory.record_count,
            et_seconds,
            jd_tdb,
            &record_index)) {
        return false;
    }
    const int record_start_address = segment.start_address + record_index * directory.record_size_doubles;
    const uint64_t record_offset = static_cast<uint64_t>(record_start_address - 1) * 8u;
    const size_t record_byte_count = static_cast<size_t>(directory.record_size_doubles) * 8u;
    if (!checked_source_range(kernel.source.byte_count, record_offset, record_byte_count)) {
        return false;
    }

    std::vector<uint8_t> record(record_byte_count);
    if (!read_spk_range(kernel, record_offset, &record[0], record.size())) {
        return false;
    }
    return eval_chebyshev_record(
        segment.spk_type, record.data(), directory.record_size_doubles, et_seconds, jd_tdb,
        compute_velocity, out, true);
}

bool eval_spk_relative_state(
    const SpkKernel& kernel,
    int target_id,
    int center_id,
    const SplitJulianDate& jd_tdb,
    bool compute_velocity,
    CartesianState* out
) noexcept {
    if (!out || !split_julian_date_is_finite(jd_tdb)) {
        return false;
    }
    if (target_id == center_id) {
        *out = CartesianState();
        return true;
    }

    const double et_seconds = jd_tdb_to_et_seconds(jd_tdb);
    if (eval_direct_state(
            kernel, target_id, center_id, et_seconds, &jd_tdb,
            compute_velocity, out)) {
        return true;
    }

    CartesianState target_state;
    CartesianState center_state;
    if (eval_direct_state(
            kernel, target_id, 0, et_seconds, &jd_tdb, compute_velocity,
            &target_state)
        && eval_direct_state(
            kernel, center_id, 0, et_seconds, &jd_tdb, compute_velocity,
            &center_state)) {
        subtract_state(target_state, center_state, out);
        return true;
    }

    return false;
}

}  // namespace internal
}  // namespace taiyin
