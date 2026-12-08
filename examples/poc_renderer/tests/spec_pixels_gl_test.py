"""Check the GL renderer against the pixel models (tests/spec_models).

The models predict the colour of sampled pixels from the clause equations; the
CPU rasterizer is the reference renderer they are proven on. Extra arguments
go to `spec_oracle.py run`.
"""
import pathlib
import sys

from gl_test_helpers import software_gl

renderer = pathlib.Path(sys.argv[1])
oracle = pathlib.Path(__file__).resolve().parents[3] / 'scripts' / 'spec_oracle.py'
# One display for the whole run: the oracle starts the renderer once per case.
sys.exit(software_gl([sys.executable, str(oracle), 'run', '--renderer', str(renderer),
                      *sys.argv[2:]]).returncode)
