#include "common.hpp"
#include "taiyin/runtime/runtime.h"
#include "taiyin/runtime/native_position.h"
#include "taiyin/runtime/eclipse_search.h"
#include "taiyin/dispatch.h"
#include "taiyin/corrections.h"
#include "taiyin/body_id.h"
#include "taiyin/time.h"
#include <vector>

using namespace taiyin;
using namespace taiyin::runtime;
static SplitJulianDate jd(double t) {
    const auto d = static_cast<int64_t>(std::floor(t));
    return SplitJulianDate(d, t - d);
}
static double val(SplitJulianDate t) { return split_julian_date_to_double(t); }
static const int bodies[] = {10,301,1,2,4,5,6,7,8,9};
static constexpr uint64_t contacts = TAIYIN_ECLIPSE_INCLUDE_CONTACTS;
int main(int argc, char** argv) {
    require(argc == 2, "expected OPM2 shard directory");
    std::vector<std::string> names;
    for (auto f : {"sun","emb","moon","mercury","venus","mars","jupiter","saturn","uranus","neptune","pluto"})
        names.push_back(std::string(argv[1]) + "/" + f + ".opm2");
    std::vector<const char*> paths;
    for (const auto& p : names) paths.push_back(p.c_str());
    EphemerisRuntimeConfig cfg;
    cfg.source_paths = paths.data();
    cfg.source_path_count = paths.size();
    cfg.load_packaged_data = false;
    cfg.load_builtin_eop = false;
    cfg.strict_discovery = true;
    require(initialize_global_ephemeris_runtime(cfg), "initialize OPM2");
    NativeCalcContext ctx;
    require(native_context_set_geocentric_observer(&ctx, TAIYIN_BODY_EARTH, TAIYIN_BODY_SSB) == TAIYIN_STATUS_OK, "observer");
    require(native_context_set_route_rule(&ctx, TAIYIN_EPHEMERIS_ROUTE_OPM2) == TAIYIN_STATUS_OK, "OPM2 route");
    require(native_context_set_delta_t_model(&ctx, dispatch::DELTA_T_ESTIMATED_DE441, dispatch::EPHEMERIS_FAMILY_DE441) == TAIYIN_STATUS_OK, "Delta T");
    require(native_context_use_solar_deflector(&ctx) == TAIYIN_STATUS_OK, "deflector");
    ctx.model_context.precession_model_id = dispatch::PRECESSION_VONDRAK2011;
    ctx.model_context.nutation_model_id = dispatch::NUTATION_IAU2000B;
    ctx.model_context.tdb_model_id = dispatch::TDB_FAST_PERIODIC;
    ctx.apparent_options.deflection_model_id = TAIYIN_DEFLECTION_MODEL_ERFA;
    ctx.eclipse_shadow_model_id = dispatch::ECLIPSE_SHADOW_NASA_DANJON;
    ctx.eclipse_moon_radius_model_id = dispatch::ECLIPSE_MOON_MEAN;
    uint32_t flags = TAIYIN_NATIVE_POSITION_XYZ | TAIYIN_NATIVE_POSITION_SPEED;
    const auto position = [&](int body, double tt) {
        double x[6];
        require(calc_position_tt(&ctx, body, jd(tt), flags, x, nullptr) == TAIYIN_STATUS_OK, "position");
        return x[0] + x[1] + x[2] + x[3] + x[4] + x[5];
    };
    const auto chart_batch = [&](double tt) {
        double x[60];
        require(calc_positions_tt(&ctx, bodies, 10, jd(tt), flags, x, nullptr) == TAIYIN_STATUS_OK, "batch");
        double sum = 0;
        for (double v : x) sum += v;
        return sum;
    };
    for (bool spread : {false,true}) {
        bench(spread ? "sun-spread" : "sun-sequential", N, [&] {
            double sum = 0; for (int i=0;i<N;++i) sum += position(10,epoch(i,spread)); return sum;
        });
        bench(spread ? "chart-spread" : "chart-sequential", N, [&] {
            double sum = 0; for (int i=0;i<N;++i) for (int b : bodies) sum += position(b,epoch(i,spread)); return sum;
        });
        bench(spread ? "batch-spread" : "batch-sequential", N, [&] {
            double sum = 0; for (int i=0;i<N;++i) sum += chart_batch(epoch(i,spread)); return sum;
        });
    }
    const auto samples = random_samples(4 * N);
    bench("random-single", samples.size(), [&] {
        double sum = 0; for (const auto& s : samples) sum += position(bodies[s.body], s.tt); return sum;
    });
    bench("random-chart", N, [&] {
        double sum = 0; for (int i=0;i<N;++i) for (int b : bodies) sum += position(b,samples[i].tt); return sum;
    });
    bench("random-batch", N, [&] {
        double sum = 0; for (int i=0;i<N;++i) sum += chart_batch(samples[i].tt); return sum;
    });
    ctx.apparent_options.output_frame_id = TAIYIN_APPARENT_FRAME_ICRF;
    const uint32_t base = flags;
    for (uint32_t mode : {TAIYIN_NATIVE_POSITION_TRUEPOS, TAIYIN_NATIVE_POSITION_ASTROMETRIC, 0u}) {
        flags = base | mode;
        const std::string prefix = mode == TAIYIN_NATIVE_POSITION_TRUEPOS ? "geometry" :
            mode == TAIYIN_NATIVE_POSITION_ASTROMETRIC ? "astrometric" : "apparent-icrf";
        bench((prefix + "-chart").c_str(), N, [&] {
            double sum = 0; for (int i=0;i<N;++i) for (int b : bodies) sum += position(b,epoch(i,false)); return sum;
        });
        bench((prefix + "-batch").c_str(), N, [&] {
            double sum = 0; for (int i=0;i<N;++i) sum += chart_batch(epoch(i,false)); return sum;
        });
        for (int i=0;i<101;++i) {
            const double t = samples[i].tt;
            double x[60];
            require(calc_positions_tt(&ctx,bodies,10,jd(t),flags,x,nullptr)==TAIYIN_STATUS_OK,"parity batch");
            for (size_t j=0;j<10;++j) {
                double single[6];
                require(calc_position_tt(&ctx,bodies[j],jd(t),flags,single,nullptr)==TAIYIN_STATUS_OK,"parity single");
                for (size_t k=0;k<6;++k) require(x[6*j+k]==single[k],"batch differs from single");
                std::cout<<"state|"<<prefix<<'|'<<i<<'|'<<j<<std::scientific<<std::setprecision(17);
                for (double v : single) std::cout<<'|'<<v;
                std::cout<<'\n';
            }
        }
    }
    flags = base;
    ctx.apparent_options.output_frame_id = TAIYIN_APPARENT_FRAME_TRUE_ECLIPTIC_OF_DATE;
    const auto solar = [&](bool report) {
        double cursor=START, sum=0;
        for (int i=0;i<SOLAR_COUNT;++i) {
            SolarEclipseResultUt e;
            require(search_next_solar_eclipse_ut(&ctx,jd(cursor),0,contacts,&e,nullptr)==TAIYIN_STATUS_OK,"solar search");
            double t=val(e.maximum_jd_ut);
            require(t>cursor && t<END,"solar bounds");
            require(val(e.contact_jd_ut[0]) < t && val(e.contact_jd_ut[4]) > t,"solar contacts");
            if(report) std::cout<<"solar|"<<i<<'|'<<std::setprecision(15)<<t<<'|'<<(e.kind & 31)<<'\n';
            sum += t; cursor=t+ADVANCE;
        }
        return sum;
    };
    const auto lunar = [&](bool report) {
        double cursor=START, sum=0;
        for (int i=0;i<LUNAR_COUNT;++i) {
            LunarEclipseResultUt e;
            require(search_next_lunar_eclipse_ut(&ctx,jd(cursor),0,contacts,&e,nullptr)==TAIYIN_STATUS_OK,"lunar search");
            double t=val(e.maximum_jd_ut);
            require(t>cursor && t<END,"lunar bounds");
            require(val(e.contact_jd_ut[0]) < t && val(e.contact_jd_ut[6]) > t,"lunar contacts");
            if(report) std::cout<<"lunar|"<<i<<'|'<<std::setprecision(15)<<t<<'|'<<(e.kind&31)<<'\n';
            sum += t; cursor=t+ADVANCE;
        }
        return sum;
    };
    solar(true); lunar(true);
    bench("solar-consecutive",SOLAR_COUNT,[&]{return solar(false);});
    bench("lunar-consecutive",LUNAR_COUNT,[&]{return lunar(false);});
    NativeCalcContext local=ctx;
    require(native_context_set_observer_location(&local,native_observer_location_degrees(-96.7970,32.7767,131.0))==TAIYIN_STATUS_OK,"Dallas");
    const auto local_solar = [&](bool report) {
        double sum=0;
        for(int i=0;i<30;++i) {
            double start=START+i*365.25;
            LocalSolarEclipseResultUt e;
            require(search_next_local_solar_eclipse_ut(&local,jd(start),0,contacts,&e,nullptr)==TAIYIN_STATUS_OK,"local solar");
            double t=val(e.maximum_jd_ut);
            require(t>start&&t<start+3652.5,"local solar bounds");
            if(report) std::cout<<"local-solar|"<<i<<'|'<<std::setprecision(15)<<t<<'|'<<(e.kind&31)<<'\n';
            sum+=t;
        }
        return sum;
    };
    local_solar(true);
    bench("local-solar-dallas",30,[&]{return local_solar(false);});
}
