#include "taiyin/physical_constants.h"
#include "taiyin/body_id.h"
#include "taiyin/internal/ephemeris_block.h"
#include "taiyin/internal/kepler_catalog_tkc1.h"
#include "taiyin/internal/kepler_file.h"
#include "taiyin/internal/opc_catalog_persistent.h"
#include "taiyin/internal/tkc1_catalog_discovery.h"
#include "taiyin/runtime/runtime.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <limits>
#include <string>
#include <unistd.h>
#include <vector>

namespace {

const double JD0 = taiyin::JD_J2000;

void expect_true(bool value, const char* label, int* failures) {
    if (!value) {
        std::cerr << "FAIL: expected true: " << label << "\n";
        ++(*failures);
    }
}

void expect_false(bool value, const char* label, int* failures) {
    if (value) {
        std::cerr << "FAIL: expected false: " << label << "\n";
        ++(*failures);
    }
}

void expect_near(double actual, double expected, double tolerance, const char* label, int* failures) {
    if (std::fabs(actual - expected) > tolerance) {
        std::cerr << "FAIL: " << label << ": actual=" << actual << " expected=" << expected
                  << " tolerance=" << tolerance << "\n";
        ++(*failures);
    }
}

std::string temp_path(const char* suffix) {
    char templ[] = "/tmp/taiyin-kepler-file-XXXXXX";
    int fd = mkstemp(templ);
    if (fd >= 0) {
        close(fd);
        std::remove(templ);
    }
    return std::string(templ) + suffix;
}

void write_text_file(const std::string& path, const char* text) {
    FILE* file = std::fopen(path.c_str(), "wb");
    if (!file) {
        return;
    }
    std::fwrite(text, 1, std::strlen(text), file);
    std::fclose(file);
}

taiyin::internal::KeplerElements make_element() {
    taiyin::internal::KeplerElements element;
    taiyin::internal::make_elliptic_kepler_elements(
        2000001,
        10,
        JD0 - 1000.0,
        JD0 + 1000.0,
        JD0,
        taiyin::TAIYIN_SOLAR_MU_AU3_DAY2,
        2.0,
        0.25,
        0.1,
        0.2,
        0.3,
        0.4,
        &element);
    return element;
}

bool eval_storage(
    taiyin::internal::StorageEphemerisBlock* storage,
    double jd_tdb,
    taiyin::CartesianState* out
) {
    taiyin::internal::CompiledEphemerisBlock block;
    if (!taiyin::internal::get_compiled_block_from_storage(storage, 2000001, &block)) {
        return false;
    }
    taiyin::SplitJulianDate split_jd;
    return taiyin::split_julian_date_from_double(jd_tdb, &split_jd)
        && taiyin::internal::eval_compiled_ephemeris_block(split_jd, &block, out);
}

void test_save_load_compile_roundtrip(int* failures) {
    using namespace taiyin::internal;

    const std::string path = temp_path(".tke1");
    KeplerElements element = make_element();
    expect_true(
        save_kepler_file(
            path,
            &element,
            1,
            TAIYIN_KEPLER_FILE_METHOD_ID,
            EphemerisFrame::IcrfJ2000Equatorial,
            JD0 - 500.0,
            JD0 + 500.0),
        "save Kepler file",
        failures);

    std::vector<KeplerElements> loaded;
    EphemerisBlockDescriptor descriptor;
    expect_true(load_kepler_file(path, &loaded, &descriptor), "load Kepler file", failures);
    expect_true(loaded.size() == 1, "loaded one element", failures);
    expect_true(descriptor.target_id == 2000001, "descriptor target", failures);
    expect_true(descriptor.center_id == 10, "descriptor center", failures);
    expect_true(descriptor.method_id == TAIYIN_KEPLER_FILE_METHOD_ID, "descriptor method", failures);
    expect_true(descriptor.format == EphemerisBlockFormat::Kepler, "descriptor format", failures);
    expect_true(descriptor.path == path, "descriptor path", failures);
    expect_near(loaded[0].semi_major_axis_au, 2.0, 0.0, "loaded semi-major axis", failures);

    StorageEphemerisBlock direct;
    StorageEphemerisBlock from_file;
    expect_true(compile_kepler_ephemeris_block(&element, 1, JD0 - 500.0, JD0 + 500.0, &direct), "compile direct", failures);
    expect_true(compile_kepler_file(path, JD0 - 500.0, JD0 + 500.0, &from_file), "compile file", failures);

    taiyin::CartesianState direct_state;
    taiyin::CartesianState file_state;
    expect_true(eval_storage(&direct, JD0 + 10.0, &direct_state), "eval direct", failures);
    expect_true(eval_storage(&from_file, JD0 + 10.0, &file_state), "eval file", failures);
    expect_near(file_state.position_au.x, direct_state.position_au.x, 1e-14, "position x roundtrip", failures);
    expect_near(file_state.position_au.y, direct_state.position_au.y, 1e-14, "position y roundtrip", failures);
    expect_near(file_state.velocity_au_per_day.z, direct_state.velocity_au_per_day.z, 1e-14, "velocity z roundtrip", failures);

    destroy_storage_ephemeris_block(&direct);
    destroy_storage_ephemeris_block(&from_file);
    std::remove(path.c_str());
}

void test_save_user_kepler_default_directory(int* failures) {
    using namespace taiyin::internal;

    const std::string data_root = temp_path("");
    const std::string expected_dir = data_root + "/kepler/user";
    const std::string expected_path = expected_dir + "/2000001_user_custom_orbit.tke1";
    KeplerElements element = make_element();
    std::string saved_path;
    expect_true(
        save_user_kepler_file(
            data_root,
            "User Custom Orbit",
            &element,
            1,
            EphemerisFrame::IcrfJ2000Equatorial,
            JD0 - 500.0,
            JD0 + 500.0,
            &saved_path),
        "save user Kepler file to default directory",
        failures);
    expect_true(make_user_kepler_directory(data_root) == expected_dir, "user Kepler default directory", failures);
    expect_true(saved_path == expected_path, "user Kepler default file path", failures);

    std::vector<KeplerElements> loaded;
    EphemerisBlockDescriptor descriptor;
    expect_true(load_kepler_file(saved_path, &loaded, &descriptor), "load saved user Kepler default file", failures);
    expect_true(loaded.size() == 1, "loaded saved user element", failures);
    expect_true(descriptor.path == saved_path, "saved user descriptor path", failures);

    std::remove(saved_path.c_str());
    rmdir(expected_dir.c_str());
    rmdir((data_root + "/kepler").c_str());
    rmdir(data_root.c_str());
}

void test_rejects_bad_files(int* failures) {
    using namespace taiyin::internal;

    const std::string bad_magic = temp_path(".tke1");
    write_text_file(bad_magic, "NOPE\nversion=1\n");
    std::vector<KeplerElements> loaded;
    EphemerisBlockDescriptor descriptor;
    expect_false(load_kepler_file(bad_magic, &loaded, &descriptor), "reject bad magic", failures);
    std::remove(bad_magic.c_str());

    const std::string missing = temp_path(".tke1");
    write_text_file(
        missing,
        "TKE1\nversion=1\ntarget_id=1\ncenter_id=10\nmethod_id=3001\nframe_id=1\njd_tdb_start=1\njd_tdb_end=2\nelement_count=1\n");
    expect_false(load_kepler_file(missing, &loaded, &descriptor), "reject missing element fields", failures);
    std::remove(missing.c_str());
}

bool write_sun_spk_fixture(const std::string& path) {
    // One type-2 Sun/SSB record, with nonzero derivatives and a one-day radius.
    const double radius_seconds = taiyin::SECONDS_PER_DAY;
    const double data[] = {0.0, radius_seconds,
                           800000.0, 900.0, 1.0, 300000.0, 600.0, 2.0, 100000.0, 300.0, 3.0,
                           -radius_seconds, 2.0 * radius_seconds, 11.0, 1.0};
    const int first_word = 385;
    const int free_word = first_word + sizeof(data) / sizeof(data[0]);
    unsigned char bytes[4096] = {};
    const auto word = [&](size_t offset, uint64_t bits, size_t size) {
        for (size_t i = 0; i < size; ++i) bytes[offset + i] = static_cast<unsigned char>(bits >> (8 * i));
    };
    const auto number = [&](size_t offset, double value) {
        uint64_t bits = 0;
        std::memcpy(&bits, &value, sizeof(bits));
        word(offset, bits, 8);
    };
    std::memcpy(bytes, "DAF/SPK ", 8);
    std::memcpy(bytes + 88, "LTL-IEEE", 8);
    word(8, 2, 4); word(12, 6, 4); word(76, 2, 4); word(80, 2, 4); word(84, free_word, 4);
    number(1024 + 16, 1.0);
    number(1024 + 24, -radius_seconds); number(1024 + 32, radius_seconds);
    word(1024 + 40, taiyin::TAIYIN_BODY_SUN, 4);
    word(1024 + 48, 1, 4); word(1024 + 52, 2, 4);
    word(1024 + 56, first_word, 4); word(1024 + 60, free_word - 1, 4);
    for (size_t i = 0; i < sizeof(data) / sizeof(data[0]); ++i) number(3072 + 8 * i, data[i]);
    std::ofstream file(path.c_str(), std::ios::binary);
    file.write(reinterpret_cast<const char*>(bytes), sizeof(bytes));
    file.close();
    return static_cast<bool>(file);
}

void test_hamburg_neely(const std::string& path, int* failures) {
    using namespace taiyin;
    using namespace taiyin::internal;
    const char* names[] = {"cupido", "hades", "zeus", "kronos", "apollon", "admetos", "vulkanus", "poseidon"};
    const double axes[] = {40.99837, 50.66744, 59.21436, 64.81690, 70.29949, 73.62765, 77.25568, 83.66907};
    const double epochs[] = {-10000000.0, 2415020.0, JD0, 10000000.0};
    const double infinity = std::numeric_limits<double>::infinity();
    Tkc1Catalog catalog;
    const bool loaded = tkc1_catalog_load_from_file(&catalog, path);
    expect_true(loaded, "read Hamburg TKC1 catalog", failures);
    if (!loaded) return;
    expect_true(catalog.header->object_count == 8 && catalog.header->element_count == 8,
                "all eight orbits are in one catalog", failures);
    expect_true(catalog.header->catalog_jd_tdb_start == -infinity
                && catalog.header->catalog_jd_tdb_end == infinity, "catalog has open bounds", failures);
    runtime::Runtime runtime;
    runtime::EphemerisRequest request;
    request.target_id = 2100000000;
    request.center_id = 10;
    request.frame = IcrfJ2000Equatorial;
    request.jd_tdb = SplitJulianDate(2451545, 0.0);
    runtime::EphemerisResult result;
    expect_false(runtime.eval_ephemeris_state(request, &result, nullptr) == TAIYIN_STATUS_OK,
                 "Hamburg preset is not loaded by default", failures);
    expect_true(runtime.add_ephemeris_source_path(path.c_str(), true),
                "explicitly load one Hamburg file", failures);
    for (int i = 0; i < 8; ++i) {
        const int target = 2100000000 + i;
        request.target_id = target;
        expect_true(runtime.eval_ephemeris_state(request, &result, nullptr) == TAIYIN_STATUS_OK,
                    "evaluate explicitly loaded Hamburg target", failures);
        uint32_t index = 0;
        const bool found = tkc1_catalog_find_object_index_by_alias(&catalog, names[i], &index);
        expect_true(found && index == static_cast<uint32_t>(i), "Hamburg name lookup", failures);
        const auto* object = tkc1_catalog_object(&catalog, index);
        if (!found || !object) continue;
        expect_true(object->target_id == target && object->center_id == 10,
                    "Hamburg target and solar center", failures);
        const auto* e = tkc1_catalog_element(&catalog, object->element_start_index);
        expect_true(e && object->element_count == 1, "one element set per target", failures);
        if (!e) continue;
        expect_near(e->semi_major_axis_au, axes[i], 1e-13, "Neely semi-major axis", failures);
        for (double jd : epochs) {
            const bool ok = split_julian_date_from_double(jd, &request.jd_tdb)
                && runtime.eval_ephemeris_state(request, &result, nullptr) == TAIYIN_STATUS_OK;
            expect_true(ok, "evaluate Hamburg orbit", failures);
            if (!ok) continue;
            const Vector3& p = result.state.position_au;
            const Vector3& v = result.state.velocity_au_per_day;
            const double r = std::sqrt(p.x * p.x + p.y * p.y + p.z * p.z);
            const double v2 = v.x * v.x + v.y * v.y + v.z * v.z;
            expect_true(std::isfinite(r) && std::isfinite(v2), "finite Hamburg state", failures);
            expect_true(r >= axes[i] * (1 - e->eccentricity) - 1e-12
                        && r <= axes[i] * (1 + e->eccentricity) + 1e-12,
                        "Hamburg radius in orbital bounds", failures);
            expect_near(v2, e->mu_au3_day2 * (2 / r - 1 / axes[i]), 1e-17,
                        "Hamburg velocity obeys vis-viva", failures);
        }
        request.jd_tdb = SplitJulianDate(2451545, 0.0);
    }
    tkc1_catalog_destroy(&catalog);
}

void test_hamburg_barycentric_route(const std::string& catalog_path, int* failures) {
    using namespace taiyin;
    using namespace taiyin::runtime;
    char fixture_directory[] = "/tmp/taiyin-hamburg-route-XXXXXX";
    const bool made_directory = mkdtemp(fixture_directory) != nullptr;
    expect_true(made_directory, "create temporary SPK fixture directory", failures);
    if (!made_directory) return;
    const std::string external = std::string(fixture_directory) + "/external.bsp";
    const std::string de441 = std::string(fixture_directory) + "/de441.bsp";
    const std::string de440 = std::string(fixture_directory) + "/de440.bsp";
    const bool wrote_fixture = write_sun_spk_fixture(external) && write_sun_spk_fixture(de441)
        && write_sun_spk_fixture(de440);
    expect_true(wrote_fixture, "write Sun SPK fixtures", failures);
    if (wrote_fixture) {
        Runtime runtime;
        EphemerisRequest request;
        request.target_id = 2100000000;
        request.center_id = TAIYIN_BODY_SSB;
        request.frame = internal::IcrfJ2000Equatorial;
        request.jd_tdb = SplitJulianDate(2451545, 0.0);
        EphemerisResult result;
        expect_true(runtime.add_ephemeris_source_path(de441.c_str(), true), "load DE441 Sun", failures);
        expect_true(runtime.eval_ephemeris_state(request, &result, nullptr) == TAIYIN_EPHEMERIS_ERROR_NO_ROUTE,
                    "DE441 does not implicitly load the Hamburg preset", failures);

        // A loaded Kepler orbit must not get an arbitrary SPK as its Sun.
        Runtime without_de;
        expect_true(without_de.add_ephemeris_source_path(catalog_path.c_str(), true), "load Hamburg catalog", failures);
        expect_true(without_de.add_ephemeris_source_path(external.c_str(), true), "load external Sun", failures);
        expect_true(without_de.eval_ephemeris_state(request, &result, nullptr) == TAIYIN_EPHEMERIS_ERROR_NO_ROUTE,
                    "do not substitute a generic SPK for the exact named DE leg", failures);
        expect_true(without_de.add_ephemeris_source_path(de440.c_str(), true), "load DE440 Sun without DE441", failures);
        expect_true(without_de.eval_ephemeris_state(request, &result, nullptr) == TAIYIN_STATUS_OK,
                    "an explicitly loaded named DE other than DE441 also anchors the route", failures);
        expect_true(runtime.add_ephemeris_source_path(catalog_path.c_str(), true), "mount Hamburg with DE441", failures);
        std::vector<RegisteredDataSource> sources;
        expect_true(runtime.get_registered_data_sources(&sources), "inspect registered coverage", failures);
        bool open_coverage = false;
        for (const RegisteredDataSource& source : sources) {
            if (source.format == TAIYIN_RUNTIME_DATA_FORMAT_TKC1
                && (source.flags & TAIYIN_RUNTIME_DATA_SOURCE_HAS_COVERAGE) != 0
                && source.jd_start == -std::numeric_limits<double>::infinity()
                && source.jd_end == std::numeric_limits<double>::infinity()) {
                open_coverage = source.item_count == 8;
            }
        }
        expect_true(open_coverage, "one eight-object source reports open coverage", failures);

        EphemerisRequest sun_request = request;
        sun_request.target_id = TAIYIN_BODY_SUN;
        EphemerisResult sun;
        expect_true(runtime.eval_ephemeris_state(sun_request, &sun, nullptr) == TAIYIN_STATUS_OK,
                    "query DE441 Sun/SSB", failures);
        for (int i = 0; i < 8; ++i) {
            request.target_id = 2100000000 + i;
            EphemerisRequest heliocentric = request;
            heliocentric.center_id = TAIYIN_BODY_SUN;
            EphemerisResult orbit;
            expect_true(runtime.eval_ephemeris_state(heliocentric, &orbit, nullptr) == TAIYIN_STATUS_OK,
                        "query Hamburg/Sun", failures);
            expect_true(runtime.eval_ephemeris_state(request, &result, nullptr) == TAIYIN_STATUS_OK,
                        "compose Hamburg/SSB in AUTO", failures);
            const CartesianState sum = cartesian_state_add(orbit.state, sun.state);
            expect_near(vector3_norm(vector3_subtract(result.state.position_au, sum.position_au)), 0.0, 1e-13,
                        "barycentric position adds Sun position", failures);
            expect_near(vector3_norm(vector3_subtract(result.state.velocity_au_per_day, sum.velocity_au_per_day)),
                        0.0, 1e-15, "barycentric velocity adds Sun velocity", failures);
            expect_near(vector3_norm(vector3_subtract(result.state.acceleration_au_per_day2, sum.acceleration_au_per_day2)),
                        0.0, 1e-15, "barycentric acceleration adds Sun acceleration", failures);
            expect_near(result.descriptor.jd_tdb_start, JD0 - 1.0, 0.0, "bounded by start of DE441", failures);
            expect_near(result.descriptor.jd_tdb_end, JD0 + 1.0, 0.0, "bounded by end of DE441", failures);
            expect_true(result.descriptor.jd_tdb_start_split == SplitJulianDate(2451544, 0.0)
                        && result.descriptor.jd_tdb_end_split == SplitJulianDate(2451546, 0.0),
                        "split coverage also reflects the intersection", failures);
        }
        EphemerisRequest strict_spk = request;
        strict_spk.route_rule_id = TAIYIN_EPHEMERIS_ROUTE_SPK;
        expect_true(runtime.eval_ephemeris_state(strict_spk, &result, nullptr) == TAIYIN_EPHEMERIS_ERROR_NO_ROUTE,
                    "SPK-only still disallows TKC1", failures);
        request.jd_tdb = SplitJulianDate(2451547, 0.0);
        expect_false(runtime.eval_ephemeris_state(request, &result, nullptr) == TAIYIN_STATUS_OK,
                     "missing Sun coverage is an error", failures);
    }
    std::remove(external.c_str());
    std::remove(de441.c_str());
    std::remove(de440.c_str());
    rmdir(fixture_directory);
}

void test_hamburg_open_coverage_opc(const std::string& catalog_path, int* failures) {
    using namespace taiyin::internal;
    char root[] = "/tmp/taiyin-hamburg-opc-XXXXXX";
    const bool made_root = mkdtemp(root) != nullptr;
    expect_true(made_root, "create temp OPC directory", failures);
    if (!made_root) return;
    const std::string copy = std::string(root) + "/hamburg-neely.tkc1";
    const std::string opc = std::string(root) + "/index.opc";
    std::ifstream in(catalog_path, std::ios::binary);
    std::ofstream out(copy, std::ios::binary);
    out << in.rdbuf();
    out.close();
    std::vector<EphemerisBlockDescriptor> descriptors;
    const bool written = out && discover_tkc1_file(copy, EphemerisDiscoveryOptions(), &descriptors) == DiscoveryOk
        && write_opc_persistent_catalog(opc, root, descriptors);
    expect_true(written, "write an OPC for the open-coverage catalog", failures);
    if (written) {
        std::vector<EphemerisBlockDescriptor> restored;
        const bool loaded = load_opc_persistent_catalog(opc, root, &restored);
        expect_true(loaded && restored.size() == 8, "read all eight open-coverage OPC entries", failures);
        if (loaded) {
            const double inf = std::numeric_limits<double>::infinity();
            for (const auto& row : restored) {
                expect_true(row.jd_tdb_start == -inf && row.jd_tdb_end == inf,
                            "OPC retains both infinite bounds", failures);
            }
        }
    }
    std::remove(opc.c_str());
    std::remove(copy.c_str());
    rmdir(root);
}

}  // namespace

int main(int argc, char** argv) {
    int failures = 0;
    test_save_load_compile_roundtrip(&failures);
    test_save_user_kepler_default_directory(&failures);
    test_rejects_bad_files(&failures);
    if (argc == 2) {
        test_hamburg_neely(argv[1], &failures);
        test_hamburg_barycentric_route(argv[1], &failures);
        test_hamburg_open_coverage_opc(argv[1], &failures);
    }

    if (failures == 0) {
        std::cout << "test_kepler_file: ALL TESTS PASSED\n";
        return 0;
    }
    std::cerr << failures << " test_kepler_file failure(s)\n";
    return 1;
}
