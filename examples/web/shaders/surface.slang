// The X3D lighting model (ISO/IEC 19775-1 clause 17) as cpu_raster evaluates it, for
// triangles, lines, points, shadow maps and capture views.
module surface;
import shared.buffers;
import shared.color;
import shared.cube;
import shared.lighting;
import shared.sh;
__include "surface/data";
__include "surface/textures";
__include "surface/vertex";
__include "surface/coverage";
__include "surface/lighting";
__include "surface/environment";
__include "surface/lines";
__include "surface/shade";
__include "surface/fragment";
__include "surface/capture";
