"""Small tests that do not require downloading a BSP."""
import pathlib
import tempfile
from types import SimpleNamespace
import unittest

import numpy as np

import codec
from common import fresh_output
from fit import Source, widths_for
from validate import tt_epochs


class OfflineToolsTest(unittest.TestCase):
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
