#include "common.hpp"
#include "swephexp.h"
static const int bodies[] = {SE_SUN,SE_MOON,SE_MERCURY,SE_VENUS,SE_MARS,SE_JUPITER,SE_SATURN,SE_URANUS,SE_NEPTUNE,SE_PLUTO};
static int type(int f) {
    if (f & SE_ECL_TOTAL) return 4;
    if (f & SE_ECL_ANNULAR) return 8;
    if (f & SE_ECL_ANNULAR_TOTAL) return 16;
    if (f & SE_ECL_PARTIAL) return 2;
    if (f & SE_ECL_PENUMBRAL) return 1;
    return 0;
}
int main(int argc, char** argv) {
    require(argc==2,"expected Swiss ephemeris directory");
    swe_set_ephe_path(argv[1]);
    char version[256]={};
    std::cout<<"version|"<<swe_version(version)<<'\n';
    char err[AS_MAXCH];
    int flags = SEFLG_SWIEPH|SEFLG_XYZ|SEFLG_SPEED;
    const auto position = [&](int b, double tt) {
        double x[6];
        err[0]=0;
        auto f=swe_calc(tt,b,flags,x,err);
        if (f<0 || !(f&SEFLG_SWIEPH)) {
            std::cerr<<err<<" returned flags "<<f<<'\n'; std::exit(1);
        }
        return x[0]+x[1]+x[2]+x[3]+x[4]+x[5];
    };
    for(bool spread:{false,true}) {
        bench(spread?"sun-spread":"sun-sequential",N,[&]{
            double sum=0; for(int i=0;i<N;++i) sum+=position(SE_SUN,epoch(i,spread)); return sum;
        });
        bench(spread?"chart-spread":"chart-sequential",N,[&]{
            double sum=0; for(int i=0;i<N;++i) for(int b:bodies) sum+=position(b,epoch(i,spread)); return sum;
        });
    }
    const auto samples = random_samples(4*N);
    bench("random-single",samples.size(),[&]{
        double sum=0; for(const auto& s:samples) sum+=position(bodies[s.body],s.tt); return sum;
    });
    bench("random-chart",N,[&]{
        double sum=0; for(int i=0;i<N;++i) for(int b:bodies) sum+=position(b,samples[i].tt); return sum;
    });
    const int base=flags;
    for(int mode:{SEFLG_TRUEPOS,SEFLG_NOABERR|SEFLG_NOGDEFL,0}) {
        flags=base|SEFLG_J2000|SEFLG_EQUATORIAL|SEFLG_ICRS|mode;
        const std::string prefix=mode==SEFLG_TRUEPOS?"geometry":mode?"astrometric":"apparent-icrf";
        bench((prefix+"-chart").c_str(),N,[&]{
            double sum=0; for(int i=0;i<N;++i) for(int b:bodies) sum+=position(b,epoch(i,false)); return sum;
        });
        for(int i=0;i<101;++i) for(int j=0;j<10;++j) {
            double x[6];
            auto f=swe_calc(samples[i].tt,bodies[j],flags,x,err);
            require(f>=0&&(f&SEFLG_SWIEPH),"Swiss parity state");
            std::cout<<"state|"<<prefix<<'|'<<i<<'|'<<j<<std::scientific<<std::setprecision(17);
            for(double v:x) std::cout<<'|'<<v;
            std::cout<<'\n';
        }
    }
    flags=base;
    double first,last; int de;
    const char* file=swe_get_current_file_data(0,&first,&last,&de);
    require(file!=nullptr,"Swiss file data");
    std::cout<<"file|"<<file<<"|DE"<<de<<'\n';
    auto solar=[&](bool report){
        double cursor=START,sum=0;
        for(int i=0;i<SOLAR_COUNT;++i){
            double t[10]={};
            int f=swe_sol_eclipse_when_glob(cursor,SEFLG_SWIEPH,0,t,0,err);
            require(f>0&&t[0]>cursor&&t[0]<END,"solar search");
            require(t[2]<t[0]&&t[3]>t[0]&&t[2]>START-1,"solar contacts");
            if(report) std::cout<<"solar|"<<i<<'|'<<std::setprecision(15)<<t[0]<<'|'<<type(f)<<'\n';
            sum+=t[0]; cursor=t[0]+ADVANCE;
        }
        return sum;
    };
    auto lunar=[&](bool report){
        double cursor=START,sum=0;
        for(int i=0;i<LUNAR_COUNT;++i){
            double t[10]={};
            int f=swe_lun_eclipse_when(cursor,SEFLG_SWIEPH,0,t,0,err);
            require(f>0&&t[0]>cursor&&t[0]<END,"lunar search");
            require(t[6]<t[0]&&t[7]>t[0]&&t[6]>START-1,"lunar contacts");
            if(report) std::cout<<"lunar|"<<i<<'|'<<std::setprecision(15)<<t[0]<<'|'<<type(f)<<'\n';
            sum+=t[0]; cursor=t[0]+ADVANCE;
        }
        return sum;
    };
    solar(true);lunar(true);
    bench("solar-consecutive",SOLAR_COUNT,[&]{return solar(false);});
    bench("lunar-consecutive",LUNAR_COUNT,[&]{return lunar(false);});
    auto local_solar=[&](bool report){
        double sum=0;
        for(int i=0;i<30;++i){
            double start=START+i*365.25;
            double t[10]={}, attr[20]={}, site[3]={-96.7970,32.7767,131.0};
            int f=swe_sol_eclipse_when_loc(start,SEFLG_SWIEPH,site,t,attr,0,err);
            require(f>0&&t[0]>start&&t[0]<start+3652.5,"local solar");
            if(report) std::cout<<"local-solar|"<<i<<'|'<<std::setprecision(15)<<t[0]<<'|'<<type(f)<<'\n';
            sum+=t[0];
        }
        return sum;
    };
    local_solar(true);
    bench("local-solar-dallas",30,[&]{return local_solar(false);});
    swe_close();
}
