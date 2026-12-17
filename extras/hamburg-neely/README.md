# Hamburg hypothetical planets (Neely)

Eight fictional heliocentric orbits used in Uranian astrology, not observed
objects or Uranian moons. [`hamburg-neely.tkc1`](hamburg-neely.tkc1) is one
**opt-in** catalog outside Taiyin's packaged data root. RustEph reads the
same file.

| Preset | Taiyin / RustEph target ID | Swiss body number |
| --- | ---: | ---: |
| Cupido | 2100000000 | 40 |
| Hades | 2100000001 | 41 |
| Zeus | 2100000002 | 42 |
| Kronos | 2100000003 | 43 |
| Apollon | 2100000004 | 44 |
| Admetos | 2100000005 | 45 |
| Vulkanus | 2100000006 | 46 |
| Poseidon | 2100000007 | 47 |

These target IDs are local to this preset, not NAIF IDs. In C++, pass the
catalog file as an explicit `EphemerisRuntimeConfig::source_paths` entry, or use
`Runtime::add_ephemeris_source_path(path, true)` on an existing runtime.
Heliocentric position and velocity need only the catalog. For geocentric
apparent position, explicitly load a recognized JPL DE BSP (e.g. DE441) that
covers the Sun and Earth, and use the default AUTO route. The runtime joins
the heliocentric orbit to the selected DE product's Sun/SSB state at the
emission epoch. It does not substitute a Sun from another product or load
any source automatically.

The initial elements come from James Neely, *Orbital Elements for the
Transneptunian Planets*, Matrix Magazine VII (1980), Table I, p. 8. The
generator uses the fixed mean ecliptic at JD 2415020 (J1900), rotates the
orbital plane and phase once into ICRF using Taiyin's Vondrák 2011 model, and
uses the Gaussian mean motion from the semi-major axis, like Swiss. The
printed time-varying node term is precession, not an additional orbital
motion. The catalog, objects and elements encode open coverage with IEEE
754 `-∞` at the start and `+∞` at the end. Queries still take finite
epochs, geocentric calculations still need DE coverage, and open orbit
coverage makes no claim about astronomical accuracy in the far past or future.
Older TKC1 readers that require both bounds to be finite cannot load this preset.

In a check of all eight targets at five dates between 1800 and 2200, the
largest heliocentric ICRF direction difference against Swiss Ephemeris
2.10.03 (with its shipped element file) was 0.024 arcseconds when rounded
up. The different frame rotations do not promise bitwise Swiss agreement.

To regenerate with a built Taiyin library:

```sh
c++ -std=c++11 -O2 -I include extras/hamburg-neely/generate.cpp \
    build/libtaiyin_ephemeris.a -o /tmp/taiyin-hamburg-neely
/tmp/taiyin-hamburg-neely extras/hamburg-neely/hamburg-neely.tkc1
```
