#include "taiyin/c/position.h"
#include "taiyin/c/runtime.h"
#include "taiyin/c/time.h"
#include <stdio.h>

int opm2_geometric_probe(const char* source, const double* epochs, int count,
                const int* bodies, int body_count, int observer, double* out) {
    taiyin_runtime_config config;
    taiyin_runtime_config_init(&config);
    config.source_paths = &source;
    config.source_path_count = 1;
    config.load_packaged_data = 0;
    config.load_builtin_eop = 0;
    config.segment_cache_max_entries = 256;
    taiyin_call_result rc = taiyin_runtime_initialize(&config);
    if (rc < 0) return taiyin_call_result_status(rc);
    taiyin_context* context = 0;
    rc = taiyin_context_create(&context);
    if (rc < 0) return taiyin_call_result_status(rc);
    rc = taiyin_context_set_geocentric_observer(context, observer, observer);
    if (rc >= 0) rc = taiyin_context_set_route_rule(context, 1); /* OPM2 only */
    taiyin_apparent_config apparent;
    taiyin_apparent_config_init(&apparent);
    apparent.flags = 0;
    apparent.output_frame_id = TAIYIN_FRAME_ICRF;
    if (rc >= 0) rc = taiyin_context_set_apparent_config(context, &apparent);
    const uint32_t flags = TAIYIN_POSITION_XYZ | TAIYIN_POSITION_TRUEPOS | TAIYIN_POSITION_SPEED;
    for (int i = 0; rc == 0 && i < count; ++i) {
        taiyin_split_julian_date jd;
        rc = taiyin_split_julian_date_from_double(epochs[i], &jd);
        for (int b = 0; rc == 0 && b < body_count; ++b) {
            rc = taiyin_calc_position_tdb(context, bodies[b], &jd, &jd, flags,
                                         out + ((size_t)i * body_count + b) * 6, 0);
            if (rc != 0) {
                fprintf(stderr, "probe %s epoch=%.16g target=%d status=%d flags=%u\n",
                        source, epochs[i], bodies[b], taiyin_call_result_status(rc),
                        taiyin_call_result_flags(rc));
            }
        }
    }
    taiyin_context_destroy(context);
    return rc < 0 ? taiyin_call_result_status(rc) : rc != 0;
}

int opm2_tt_probe(const char* source, const double* epochs, int count,
                         const int* bodies, int body_count, int route,
                         int apparent_mode, double* out) {
    taiyin_runtime_config config;
    taiyin_runtime_config_init(&config);
    config.source_paths = &source;
    config.source_path_count = 1;
    config.load_packaged_data = 0;
    config.load_builtin_eop = 0;
    config.segment_cache_max_entries = 256;
    taiyin_call_result rc = taiyin_runtime_initialize(&config);
    if (rc < 0) return taiyin_call_result_status(rc);
    taiyin_context* context = 0;
    rc = taiyin_context_create(&context);
    if (rc < 0) return taiyin_call_result_status(rc);
    rc = taiyin_context_set_geocentric_observer(context, 399, 399);
    if (rc >= 0) rc = taiyin_context_set_route_rule(context, route);
    taiyin_apparent_config apparent;
    taiyin_apparent_config_init(&apparent);
    apparent.flags = apparent_mode
        ? (TAIYIN_APPARENT_FLAG_LIGHT_TIME | TAIYIN_APPARENT_FLAG_ABERRATION
           | TAIYIN_APPARENT_FLAG_DEFLECTION) : 0u;
    apparent.deflection_model_id = TAIYIN_DEFLECTION_SOLAR_DISK;
    apparent.output_frame_id = TAIYIN_FRAME_TRUE_ECLIPTIC_OF_DATE;
    if (rc >= 0) rc = taiyin_context_set_apparent_config(context, &apparent);
    if (rc >= 0 && apparent_mode) rc = taiyin_context_use_solar_deflector(context);
    const uint32_t flags = TAIYIN_POSITION_XYZ | (apparent_mode ? 0u : TAIYIN_POSITION_TRUEPOS);
    for (int i = 0; rc == 0 && i < count; ++i) {
        taiyin_split_julian_date tt;
        rc = taiyin_split_julian_date_from_double(epochs[i], &tt);
        for (int b = 0; rc == 0 && b < body_count; ++b) {
            double state[6];
            rc = taiyin_calc_position_tt(context, bodies[b], &tt, flags, state, 0);
            if (rc != 0) {
                fprintf(stderr, "apparent probe %s epoch=%.16g target=%d status=%d\n",
                        source, epochs[i], bodies[b], taiyin_call_result_status(rc));
                break;
            }
            double* xyz = out + ((size_t)i * body_count + b) * 3;
            xyz[0] = state[0];
            xyz[1] = state[1];
            xyz[2] = state[2];
        }
    }
    taiyin_context_destroy(context);
    return rc < 0 ? taiyin_call_result_status(rc) : rc != 0;
}
