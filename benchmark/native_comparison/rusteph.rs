use rust_eph::{
    ApparentCorrections, ApparentFrame, Ephemeris, JplRelease, JulianDate, LunarEclipseKind,
    SolarEclipseKind,
};
use std::{hint::black_box, path::PathBuf, time::Instant};

const N: usize = 4096;
const START: f64 = 2451545.0;
const END: f64 = START + 30.0 * 365.25;
const ADVANCE: f64 = 1.0 / 86400.0;
const BODIES: [i32; 10] = [10, 301, 1, 2, 4, 5, 6, 7, 8, 9];
const AU: f64 = 149597870.7;

fn jd(t: f64) -> JulianDate {
    JulianDate::from_jd(t).unwrap()
}
fn val(t: JulianDate) -> f64 {
    let (d, f) = t.parts();
    d as f64 + f
}
fn epoch(i: usize, spread: bool) -> f64 {
    START
        + if spread {
            (i * 7919 % N) as f64 * (END - START) / N as f64
        } else {
            i as f64 / 96.0
        }
}
fn bench(name: &str, n: usize, mut f: impl FnMut() -> f64) {
    black_box(f());
    let mut rounds = [0.0; 7];
    let mut sum = 0.0;
    for t in &mut rounds {
        let a = Instant::now();
        sum = black_box(f());
        *t = a.elapsed().as_secs_f64() * 1e6 / n as f64;
    }
    rounds.sort_by(f64::total_cmp);
    assert!(sum.is_finite());
    println!("timing|{name}|{n}|{:.6}|{sum:.6}", rounds[3]);
}
fn position(eph: &mut Ephemeris, body: i32, tt: f64) -> f64 {
    let x = eph
        .apparent_kinematics_tt(
            body,
            jd(tt),
            ApparentFrame::TrueEclipticOfDate,
            ApparentCorrections::default(),
        )
        .unwrap();
    (x.position_km.iter().sum::<f64>() + x.velocity_km_s.iter().sum::<f64>() * 86400.0) / AU
}
fn solar(eph: &mut Ephemeris, report: bool) -> f64 {
    let mut cursor = START;
    let mut sum = 0.0;
    for i in 0..68 {
        let e = eph
            .search_solar_eclipse_ut1(jd(cursor), jd(END))
            .unwrap()
            .unwrap();
        let t = val(e.maximum);
        assert!(t > cursor && t < END);
        assert!(val(e.contacts.p1) < t && val(e.contacts.p4) > t);
        let kind = match e.kind {
            SolarEclipseKind::Partial => 2,
            SolarEclipseKind::Total => 4,
            SolarEclipseKind::Annular => 8,
            SolarEclipseKind::Hybrid => 16,
        };
        if report {
            println!("solar|{i}|{t:.15}|{kind}");
        }
        sum += t;
        cursor = t + ADVANCE;
    }
    sum
}
fn lunar(eph: &mut Ephemeris, report: bool) -> f64 {
    let mut cursor = START;
    let mut sum = 0.0;
    for i in 0..69 {
        let e = eph
            .search_lunar_eclipse_ut1(jd(cursor), jd(END))
            .unwrap()
            .unwrap();
        let t = val(e.maximum);
        assert!(t > cursor && t < END);
        assert!(val(e.contacts.p1) < t && val(e.contacts.p4) > t);
        let kind = match e.kind {
            LunarEclipseKind::Penumbral => 1,
            LunarEclipseKind::Partial => 2,
            LunarEclipseKind::Total => 4,
        };
        if report {
            println!("lunar|{i}|{t:.15}|{kind}");
        }
        sum += t;
        cursor = t + ADVANCE;
    }
    sum
}
fn local_solar(eph: &mut Ephemeris, report: bool) -> f64 {
    let observer = rust_eph::GeodeticObserver::wgs84(
        (-96.7970_f64).to_radians(),
        32.7767_f64.to_radians(),
        131.0,
    );
    let mut sum = 0.0;
    for i in 0..30 {
        let start = START + f64::from(i) * 365.25;
        let e = eph
            .search_next_local_solar_eclipse_ut1(jd(start), jd(start + 3652.5), observer)
            .unwrap()
            .unwrap();
        let t = val(e.geometric.maximum);
        assert!(t > start && t < start + 3652.5);
        let kind = match e.geometric.kind {
            SolarEclipseKind::Partial => 2,
            SolarEclipseKind::Total => 4,
            SolarEclipseKind::Annular => 8,
            SolarEclipseKind::Hybrid => 16,
        };
        if report {
            println!("local-solar|{i}|{t:.15}|{kind}");
        }
        sum += t;
    }
    sum
}
fn main() {
    let dir = PathBuf::from(std::env::args_os().nth(1).expect("OPM2 shard directory"));
    let names = [
        "sun", "emb", "moon", "mercury", "venus", "mars", "jupiter", "saturn", "uranus", "neptune",
        "pluto",
    ];
    let mut eph = Ephemeris::load_opm2_parts(
        names.map(|f| dir.join(format!("{f}.opm2"))),
        JplRelease::De441,
    )
    .unwrap();
    for spread in [false, true] {
        bench(
            if spread {
                "sun-spread"
            } else {
                "sun-sequential"
            },
            N,
            || {
                let mut sum = 0.0;
                for i in 0..N {
                    sum += position(&mut eph, 10, epoch(i, spread));
                }
                sum
            },
        );
        bench(
            if spread {
                "chart-spread"
            } else {
                "chart-sequential"
            },
            N,
            || {
                let mut sum = 0.0;
                for i in 0..N {
                    for b in BODIES {
                        sum += position(&mut eph, b, epoch(i, spread));
                    }
                }
                sum
            },
        );
    }
    solar(&mut eph, true);
    lunar(&mut eph, true);
    bench("solar-consecutive", 68, || solar(&mut eph, false));
    bench("lunar-consecutive", 69, || lunar(&mut eph, false));
    local_solar(&mut eph, true);
    bench("local-solar-dallas", 30, || local_solar(&mut eph, false));
}
