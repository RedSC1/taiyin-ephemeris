"""Small tests that do not require downloading a BSP."""
import pathlib
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import patch

import numpy as np

import codec
from lunar import fit_positions
from common import fresh_output
from dense import errors, raw_states
from fit import Source, widths_for
from validate import prepare_specs, tt_epochs


class OfflineToolsTest(unittest.TestCase):
    def test_lunar_position_fit_preserves_rotated_polynomial(self):
        start, period = 2451545., 27.5
        model = SimpleNamespace(
            ephe=SimpleNamespace(body_id=301, center_id=399),
            grid=SimpleNamespace(origin_jd=start, period_days=period, first_segment_index=0,
                                 segment_count=3),
            domain=SimpleNamespace(expansion_fraction=.01),
            lunar_coeff_ref=SimpleNamespace(frame_time_origin_jd=start, frame_time_unit_days=365.25,
                frame_period_years=18.6, u_coeff=[.05, .002, 0., 0.], v_coeff=[-.07, .003, 0., 0.],
                angle_coeff=[.65, -.015, 0., 0.]),
        )

        def moon(t):
            x = (t-start)/period
            return np.column_stack((380000 + x*x, -.3*x**3, 20*x))

        earth = lambda t: np.broadcast_to([30., -7., 2.], (len(t), 3))
        position = fit_positions(model, SimpleNamespace(evaluate=moon),
                                 SimpleNamespace(evaluate=earth), 4)
        for j, (u, v, angle) in enumerate(codec.lunar_frame_params(model)):
            a = start + j*period
            tau = np.linspace(-1., 1., 11)
            t = a + period/2 + .51*period*tau
            x, y, z = np.polynomial.chebyshev.chebval(tau, position[j].T)
            c, s = np.cos(angle), np.sin(angle)
            world = np.column_stack((c*x - s*y, s*x + c*y, z)) @ codec.plane_frame(u, v).T
            np.testing.assert_allclose(world, moon(t)-earth(t), rtol=0, atol=1e-8)

    def test_rcof_round_trip(self):
        q = np.array([[[0, -32], [-1, 63], [0, 0]], [[-1, 32], [1, 0], [3, 1]]])
        widths = widths_for(q)
        payload = codec.build_rcof_section_from_qcoeffs(q, widths)
        unpacked_widths, values = codec.parse_rcof(payload, 2)
        np.testing.assert_array_equal(unpacked_widths, widths)
        np.testing.assert_array_equal(values, q)
        with self.assertRaises(ValueError):
            codec.parse_rcof(payload[:-1], 2)

    def test_spk_fit_uses_later_overlapping_block(self):
        def block(start, end, value):
            return SimpleNamespace(
                center=0, target=2, data_type=2, frame=1,
                start_jd=2451545 + start, end_jd=2451545 + end,
                _data=(86400 * start, 86400 * (end - start), np.full((1, 3, 1), value)),
            )

        source = Source(SimpleNamespace(segments=[block(0, 2, 1.), block(1, 3, 2.)]), 0, 2)
        values = source.quadrature(2451545., np.array([.25, 1.25, 2.25]),
                                   np.array([.75, 1.75, 2.75]), np.array([0.]))
        np.testing.assert_array_equal(values[:, 0, 0], [1., 2., 2.])
        with self.assertRaisesRegex(ValueError, "coverage gap"):
            source.quadrature(2451545., np.array([3.25]), np.array([3.75]), np.array([0.]))

    def test_release_tt_grid_count(self):
        self.assertEqual(len(tt_epochs(2289434.5, 2687684.5, 1.3171, -3027215.5)), 302367)

    def test_heliocentric_earth_and_moon_use_separate_spk_edges(self):
        class Edge:
            def __init__(self, x, v):
                self.x = x
                self.v = v

            def evaluate(self, epochs, derivative=False):
                return np.broadcast_to([self.v if derivative else self.x, 0., 0.], (len(epochs), 3))

        raw = {(0, 10): Edge(1., .1), (0, 3): Edge(20., 2.),
               (3, 399): Edge(-.1, -.01), (3, 301): Edge(4., .4),
               (0, 2): Edge(22., 2.2)}
        states = raw_states(raw, np.array([2451545.]), 10, [399, 301, 3])
        np.testing.assert_allclose(states[0, :, 0], [18.9, 23., 19.])
        np.testing.assert_allclose(states[0, :, 3], [1.89, 2.3, 1.9])

        geocentric = raw_states(raw, np.array([2451545.]), 399, [301, 2])
        np.testing.assert_allclose(geocentric[0, :, 0], [4.1, 2.1])
        np.testing.assert_allclose(geocentric[0, :, 3], [.41, .21])

        def probe(_path, _epochs, _bodies, _center):
            shifted = states[:, :1, :].copy()
            shifted[:, :, 1] = 1e-6
            return shifted

        epoch = np.array([2451545.])
        native = errors(probe, ("candidate",), raw, epoch, 399, 10, False)
        angle = errors(probe, ("candidate",), raw, epoch, 399, 10, True)
        self.assertAlmostEqual(native[0, 0, 0], .001)
        self.assertAlmostEqual(angle[0, 0, 0], np.arctan2(1e-6, 18.9) * 180 / np.pi * 3600000)

    def test_heliocentric_specs_skip_sun_and_include_derived_earth(self):
        def model(target, center):
            return SimpleNamespace(
                ephe=SimpleNamespace(body_id=target, center_id=center,
                                     coverage_start_jd=2451545., coverage_end_jd=2451547.),
                grid=SimpleNamespace(origin_jd=2451545., period_days=1., first_segment_index=0,
                                     segment_count=2),
            )

        bundles = {"sun": model(10, 0), "emb": model(3, 0),
                   "moon": model(301, 399), "venus": model(2, 10)}
        files = {name: name for name in bundles}
        with patch("validate.codec.read_opm2", side_effect=bundles.__getitem__):
            *_, requests = prepare_specs(files, None, "heliocentric", "plain")
            self.assertEqual([(name, target, center, len(deps)) for name, target, center, deps in requests],
                             [("emb", 3, 10, 2), ("moon", 301, 10, 3), ("venus", 2, 10, 1),
                              ("earth", 399, 10, 3)])
            with self.assertRaisesRegex(ValueError, "Sun has no heliocentric direction"):
                prepare_specs(files, ["sun"], "heliocentric", "plain")

    def test_output_refuses_input_and_overwrite(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = pathlib.Path(temporary)
            source = root / "bundle"
            source.mkdir()
            with self.assertRaises(ValueError):
                fresh_output(source / "subdirectory", source)
            output = root / "output"
            fresh_output(output, source)
            with self.assertRaises(FileExistsError):
                fresh_output(output, source)


if __name__ == "__main__":
    unittest.main()
