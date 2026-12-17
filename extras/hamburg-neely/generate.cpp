// Rebuild the optional Hamburg TKC1 catalog using Taiyin's frame.
#include "taiyin/apparent_position.h"
#include "taiyin/dispatch.h"
#include "taiyin/internal/kepler_catalog_tkc1.h"
#include "taiyin/physical_constants.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <limits>
#include <string>
#include <vector>

namespace {

// James Neely, Matrix Magazine VII (1980), printed p. 8, table I.
// For circular coplanar orbits the epoch longitude is in the perihelion column,
// as in print. Only the constant part of the ascending node is used here.
struct Orbit {
    const char* name;
    double a, e, i, perihelion, anomaly, node;
};
const Orbit orbits[] = {
    {"cupido",   40.99837, 0.00460, 1.0833, 171.4333, 163.7409, 129.8325},
    {"hades",    50.66744, 0.00245, 1.0500, 148.1796,  27.6496, 161.3339},
    {"zeus",     59.21436, 0.00120, 0.0000, 299.0440, 165.1232,   0.0000},
    {"kronos",   64.81690, 0.00305, 0.0000, 208.8801, 169.0193,   0.0000},
    {"apollon",  70.29949, 0.00000, 0.0000, 138.0533,   0.0000,   0.0000},
    {"admetos",  73.62765, 0.00000, 0.0000, 351.3350,   0.0000,   0.0000},
    {"vulkanus", 77.25568, 0.00000, 0.0000,  55.8983,   0.0000,   0.0000},
    {"poseidon", 83.66907, 0.00000, 0.0000, 165.5163,   0.0000,   0.0000},
};
constexpr double epoch = 2415020.0;
constexpr double start = -std::numeric_limits<double>::infinity();
constexpr double end = std::numeric_limits<double>::infinity();
const double rad = taiyin::TAIYIN_DEG_TO_RAD;

void to_icrf(const double m[9], const double v[3], double out[3]) {
    // The inverse of ICRF -> mean ecliptic of J1900 is its transpose.
    for (int j = 0; j < 3; ++j) out[j] = m[j] * v[0] + m[j + 3] * v[1] + m[j + 6] * v[2];
}

taiyin::internal::Tkc1ElementRecord element_at_j1900(const Orbit& o, const double m[9]) {
    const double node = o.node * rad, i = o.i * rad, w = o.perihelion * rad;
    const double c = std::cos(node), s = std::sin(node);
    const double ci = std::cos(i), si = std::sin(i);
    const double cw = std::cos(w), sw = std::sin(w);
    const double normal[3] = {s * si, -c * si, ci};
    const double perihelion[3] = {c * cw - s * sw * ci, s * cw + c * sw * ci, sw * si};
    double n[3], p[3];
    to_icrf(m, normal, n);
    to_icrf(m, perihelion, p);
    const double incl = std::atan2(std::hypot(n[0], n[1]), n[2]);
    const double asc = std::atan2(n[0], -n[1]);
    const double a = std::cos(asc), b = std::sin(asc);
    const double arg = std::atan2(-b * std::cos(incl) * p[0] + a * std::cos(incl) * p[1]
                                     + std::sin(incl) * p[2], a * p[0] + b * p[1]);
    // Historical Gaussian mean motion (matching Swiss), not the fitted
    // daily rates of the printed tables or the physical DE441 solar GM.
    const double k = 0.9856076686 * rad;
    return {start, end, epoch, k * k, o.a, o.e, incl, asc, arg, o.anomaly * rad};
}

bool write_catalog(const char* path, const double m[9]) {
    using namespace taiyin::internal;
    // These packed records are the exact little-endian TKC1 wire layout.
    const uint16_t endian = 1;
    if (*reinterpret_cast<const unsigned char*>(&endian) != 1) return false;
    std::vector<Tkc1ObjectRecord> objects;
    std::vector<Tkc1ElementRecord> elements;
    std::vector<Tkc1AliasRecord> aliases;
    std::string strings(1, '\0');
    const auto add_string = [&](const std::string& value) {
        const auto offset = static_cast<uint32_t>(strings.size());
        strings += value;
        strings.push_back('\0');
        return offset;
    };
    for (const Orbit& orbit : orbits) {
        const auto index = static_cast<uint32_t>(objects.size());
        const auto canonical = add_string(orbit.name);
        std::string display(orbit.name);
        display.front() = static_cast<char>(display.front() - 'a' + 'A');
        const auto name = add_string(display);
        objects.push_back({2100000000 + static_cast<int>(index), 10, TKC1_KEPLER_METHOD_ID,
            IcrfJ2000Equatorial, start, end, index, 1, canonical, name, 0, 0, TKC1_OBJECT_NAMED});
        elements.push_back(element_at_j1900(orbit, m));
        aliases.push_back({canonical, index, tkc1_fnv1a_64(orbit.name)});
        if (display == "Vulkanus") {
            aliases.push_back({add_string("vulcanus"), index, tkc1_fnv1a_64("vulcanus")});
        }
    }
    std::sort(aliases.begin(), aliases.end(), [&](const Tkc1AliasRecord& a, const Tkc1AliasRecord& b) {
        if (a.alias_hash != b.alias_hash) return a.alias_hash < b.alias_hash;
        return std::strcmp(strings.c_str() + a.alias_offset, strings.c_str() + b.alias_offset) < 0;
    });
    Tkc1Header header = {};
    header.magic[0] = 'T'; header.magic[1] = 'K'; header.magic[2] = 'C'; header.magic[3] = '1';
    header.version = TKC1_VERSION;
    header.object_count = static_cast<uint32_t>(objects.size());
    header.element_count = static_cast<uint32_t>(elements.size());
    header.alias_count = static_cast<uint32_t>(aliases.size());
    header.object_records_offset = sizeof(header);
    header.element_records_offset = header.object_records_offset + objects.size() * sizeof(Tkc1ObjectRecord);
    header.alias_records_offset = header.element_records_offset + elements.size() * sizeof(Tkc1ElementRecord);
    header.string_table_offset = header.alias_records_offset + aliases.size() * sizeof(Tkc1AliasRecord);
    header.string_table_size = strings.size();
    header.catalog_jd_tdb_start = start;
    header.catalog_jd_tdb_end = end;
    header.source_id = TKC1_SOURCE_ID;
    header.source_version = 1;
    header.generation = TKC1_GENERATION;
    std::ofstream out(path, std::ios::binary);
    const auto write = [&](const void* data, size_t bytes) {
        out.write(static_cast<const char*>(data), static_cast<std::streamsize>(bytes));
    };
    write(&header, sizeof(header));
    write(objects.data(), objects.size() * sizeof(Tkc1ObjectRecord));
    write(elements.data(), elements.size() * sizeof(Tkc1ElementRecord));
    write(aliases.data(), aliases.size() * sizeof(Tkc1AliasRecord));
    write(strings.data(), strings.size());
    out.close();
    return static_cast<bool>(out);
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        std::fprintf(stderr, "usage: %s OUTPUT.tkc1\n", argv[0]);
        return 2;
    }
    double m[9];
    if (!taiyin::calc_apparent_matrices(
            taiyin::SplitJulianDate(static_cast<long long>(epoch), 0.0),
            taiyin::TAIYIN_APPARENT_USE_MATRIX, taiyin::TAIYIN_APPARENT_FRAME_MEAN_ECLIPTIC_OF_DATE,
            taiyin::dispatch::PRECESSION_VONDRAK2011, 0, 0, 0, 0, 0, 0, 0, 0,
            nullptr, nullptr, m, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr)) return 1;
    return write_catalog(argv[1], m) ? 0 : 1;
}
