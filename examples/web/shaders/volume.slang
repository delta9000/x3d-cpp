// One X3D volume (ISO/IEC 19775-1 clause 41), marched front to back through its
// box to the depth already drawn (cpu_raster VolumeRender.hpp). MULTISAMPLED
// reads a multisampled depth buffer. SHADER_BLEND blends in the shader.
module volume;
import shared.buffers;
import shared.color;
import shared.fullscreen;
import shared.lighting;
__include "volume/data";
__include "volume/styles";
__include "volume/fragment";
