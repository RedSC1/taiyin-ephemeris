#include "taiyin/internal/ephemeris_discovery.h"

#include "taiyin/internal/kepler_catalog_discovery.h"
#include "taiyin/internal/opm2.h"
#include "taiyin/internal/opm2_catalog_discovery.h"
#include "taiyin/internal/path_utils.h"
#include "taiyin/internal/spk_catalog_discovery.h"
#include "taiyin/internal/tkc1_catalog_discovery.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#if defined(_WIN32)
#include "taiyin/internal/win32_dirent.h"
#else
#include <dirent.h>
#endif
#include <limits>
#include <vector>

namespace taiyin {
namespace internal {
namespace {

double fixed_span_boundary(const EphemerisCachePolicy& grid, int64_t index) noexcept {
    return grid.origin_jd + static_cast<double>(index) * grid.span_days;
}

bool collect_file_paths_recursive(const std::string& root, std::vector<std::string>* out) {
    if (!out) {
        return false;
    }

    DIR* dir = opendir(root.c_str());
    if (!dir) {
        return false;
    }

    bool ok = true;
    while (dirent* entry = readdir(dir)) {
        const char* name = entry->d_name;
        if (std::strcmp(name, ".") == 0 || std::strcmp(name, "..") == 0) {
            continue;
        }

        const std::string path = join_path(root, name);
        if (directory_exists(path)) {
            if (!collect_file_paths_recursive(path, out)) {
                ok = false;
            }
        } else if (regular_file_exists(path)) {
            out->push_back(path);
        } else {
            ok = false;
        }
    }

    closedir(dir);
    return ok;
}

}  // namespace

void append_builtin_ephemeris_discoverers(
    std::vector<EphemerisDiscoverFileFn>* out
) noexcept {
    append_opm2_ephemeris_discoverer(out);
    append_spk_ephemeris_discoverer(out);
    append_kepler_ephemeris_discoverer(out);
    append_tkc1_ephemeris_discoverer(out);
}

bool cache_bucket_id_for_jd(
    const EphemerisBlockDescriptor& source,
    const SplitJulianDate& jd_tdb,
    int* out_bucket_id
) noexcept {
    if (!out_bucket_id
        || !split_julian_date_is_finite(jd_tdb)
        || !ephemeris_coverage_is_valid(source.format, source.jd_tdb_start, source.jd_tdb_end)
        || (std::isfinite(source.jd_tdb_start)
            && days_between_split_jd_and_double(jd_tdb, source.jd_tdb_start) > 0.0)
        || (std::isfinite(source.jd_tdb_end)
            && days_between_split_jd_and_double(jd_tdb, source.jd_tdb_end) <= 0.0)) {
        return false;
    }

    if (source.cache_policy.kind == CacheWholeEntry) {
        *out_bucket_id = 0;
        return true;
    }

    if (source.format == EphemerisBlockFormat::Opm2 && source.cache_policy.kind == CacheNaturalSegment) {
        const EphemerisCachePolicy& grid = source.cache_policy;
        int64_t index = 0;
        if (!opm2_grid_segment_at(jd_tdb, grid.origin_jd, grid.span_days, grid.first_index, grid.count, &index)
            || index < std::numeric_limits<int>::min()
            || index > std::numeric_limits<int>::max()) {
            return false;
        }
        *out_bucket_id = static_cast<int>(index);
        return true;
    }

    const EphemerisCachePolicy& grid = source.cache_policy;
    if (!std::isfinite(grid.origin_jd)
        || !std::isfinite(grid.span_days)
        || grid.span_days <= 0.0) {
        return false;
    }
    const double estimate = std::floor(
        -days_between_split_jd_and_double(jd_tdb, grid.origin_jd) / grid.span_days);
    const int min_bucket = std::numeric_limits<int>::min();
    const int max_bucket = std::numeric_limits<int>::max();
    if (!std::isfinite(estimate)
        || estimate < static_cast<double>(min_bucket) - 1.0
        || estimate > static_cast<double>(max_bucket) + 1.0) {
        return false;
    }

    // The broad JD offset can round to the seam before division. Use the
    // unchanged split request and the same boundaries as the compiled bucket.
    int64_t bucket = static_cast<int64_t>(estimate);
    double to_start = days_between_split_jd_and_double(jd_tdb, fixed_span_boundary(grid, bucket));
    double to_end = days_between_split_jd_and_double(jd_tdb, fixed_span_boundary(grid, bucket + 1));
    if (to_start > 0.0) {
        to_end = to_start;
        --bucket;
        to_start = days_between_split_jd_and_double(jd_tdb, fixed_span_boundary(grid, bucket));
    } else if (to_end <= 0.0) {
        to_start = to_end;
        ++bucket;
        to_end = days_between_split_jd_and_double(jd_tdb, fixed_span_boundary(grid, bucket + 1));
    }
    if (!(to_start <= 0.0 && to_end > 0.0)
        || bucket < min_bucket || bucket > max_bucket || bucket < grid.first_index
        || static_cast<uint64_t>(bucket) - static_cast<uint64_t>(grid.first_index) >= grid.count) {
        return false;
    }
    *out_bucket_id = static_cast<int>(bucket);
    return true;
}

bool make_cache_bucket_descriptor_for_jd(
    const EphemerisBlockDescriptor& source,
    const SplitJulianDate& jd_tdb,
    EphemerisBlockDescriptor* out
) noexcept {
    if (!out) {
        return false;
    }

    int bucket_id = 0;
    if (!cache_bucket_id_for_jd(source, jd_tdb, &bucket_id)) {
        return false;
    }

    if (source.cache_policy.kind == CacheWholeEntry) {
        *out = source;
        out->route_key = EphemerisRouteKey(
            source.target_id,
            source.center_id,
            source.method_id,
            bucket_id);
        return true;
    }

    const EphemerisCachePolicy& grid = source.cache_policy;
    const double bucket_days = grid.span_days;
    double bucket_start = fixed_span_boundary(grid, bucket_id);
    double bucket_end = fixed_span_boundary(grid, static_cast<int64_t>(bucket_id) + 1);
    if (source.format == EphemerisBlockFormat::Opm2 && source.cache_policy.kind == CacheNaturalSegment) {
        // Both sides of each interior seam must use the same rounded GRID
        // boundary. The first and last bucket use the file's EPHE bounds.
        const int64_t index = bucket_id;
        bucket_start = index == grid.first_index
            ? source.jd_tdb_start : opm2_grid_boundary(grid.origin_jd, bucket_days, index);
        bucket_end = static_cast<uint64_t>(index - grid.first_index) + 1 == grid.count
            ? source.jd_tdb_end : opm2_grid_boundary(grid.origin_jd, bucket_days, index + 1);
    }
    if (!std::isfinite(bucket_start) || !std::isfinite(bucket_end) || bucket_end <= bucket_start) {
        return false;
    }
    const double result_start = std::max(source.jd_tdb_start, bucket_start);
    const double result_end = std::min(source.jd_tdb_end, bucket_end);
    if (result_end <= result_start) {
        return false;
    }
    *out = source;
    out->jd_tdb_start = result_start;
    out->jd_tdb_end = result_end;
    if (!split_julian_date_from_double(result_start, &out->jd_tdb_start_split)
        || !split_julian_date_from_double(result_end, &out->jd_tdb_end_split)) {
        return false;
    }
    out->route_key = EphemerisRouteKey(
        source.target_id,
        source.center_id,
        source.method_id,
        bucket_id);
    return true;
}

bool discover_ephemeris_descriptors_from_directory(
    const std::string& root,
    const std::vector<EphemerisDiscoverFileFn>& discoverers,
    const EphemerisDiscoveryOptions& options,
    std::vector<EphemerisBlockDescriptor>* out
) noexcept {
    if (!out || root.empty() || !directory_exists(root)) {
        return false;
    }

    try {
        out->clear();

        std::vector<std::string> paths;
        if (!collect_file_paths_recursive(root, &paths)) {
            return false;
        }
        std::sort(paths.begin(), paths.end());

        for (size_t path_index = 0; path_index < paths.size(); ++path_index) {
            for (size_t discoverer_index = 0; discoverer_index < discoverers.size(); ++discoverer_index) {
                EphemerisDiscoverFileFn discoverer = discoverers[discoverer_index];
                if (!discoverer) {
                    continue;
                }

                const size_t before = out->size();
                const EphemerisDiscoveryStatus status = discoverer(paths[path_index], options, out);
                if (status == DiscoveryNotApplicable) {
                    continue;
                }
                if (status == DiscoveryOk) {
                    if (out->size() == before && options.strict) {
                        return false;
                    }
                    break;
                }

                out->resize(before);
                if (options.strict) {
                    return false;
                }
                break;
            }
        }
    } catch (...) {
        out->clear();
        return false;
    }

    return !out->empty();
}

bool discover_ephemeris_catalog_from_directory(
    const std::string& root,
    const std::vector<EphemerisDiscoverFileFn>& discoverers,
    const EphemerisDiscoveryOptions& options,
    EphemerisBlockCatalog* out
) noexcept {
    if (!out) {
        return false;
    }

    std::vector<EphemerisBlockDescriptor> descriptors;
    if (!discover_ephemeris_descriptors_from_directory(root, discoverers, options, &descriptors)) {
        return false;
    }

    for (size_t i = 0; i < descriptors.size(); ++i) {
        if (!out->add(descriptors[i])) {
            return false;
        }
    }
    return true;
}

}  // namespace internal
}  // namespace taiyin
