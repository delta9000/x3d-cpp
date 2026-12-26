// A racing simulator draws a single horizon across two perpendicular panels.
#include "x3d/x3d_c.h"
#include <array>
#include <cmath>
#include <iostream>

using Point = std::array<float, 4>;
Point transform(const float *matrix, Point point) {
  Point result{};
  for (int row = 0; row < 4; ++row)
    for (int col = 0; col < 4; ++col)
      result[row] += matrix[4 * col + row] * point[col];
  return result;
}

int main() {
  // Each panel is 2 by 1.5 metres. Track the driver's off-centre eye.
  const float eye[]{0.2f, 1.25f, 0.4f};
  const float front[]{-1, 0.5f, -1}, corner[]{1, 0.5f, -1}, side[]{1, 0.5f, 1};
  const float topLeft[]{-1, 2, -1}, topCorner[]{1, 2, -1};
  float projection[16]{}, view[16]{};
  if (x3d_off_axis_projection(corner, front, corner, topLeft, 0.1f, 100, 1, 1,
                              projection, view) != X3D_ERR_ARGUMENT)
    return 1;
  // A distant track marker lies on the ray through the joint at eye height.
  Point marker{4.2f, 1.25f, -6.6f, 1};
  float heights[2]{};
  for (int i = 0; i < 2; ++i) {
    if (x3d_off_axis_projection(eye, i ? corner : front, i ? side : corner,
                                i ? topCorner : topLeft, 0.1f, 100, 1, 1,
                                projection, view) != X3D_OK)
      return 1;
    const auto clip = transform(projection, transform(view, marker));
    if (!(clip[3] > 0 && clip[2] >= 0 && clip[2] <= clip[3]))
      return 1;
    const float x = (1 + clip[0] / clip[3]) * 800;
    heights[i] = (1 + clip[1] / clip[3]) * 600;
    std::cout << (i ? "Side" : "Front") << " panel (" << x << ", " << heights[i]
              << ") px\n";
    if (!(std::abs(x - (i ? 0 : 1600)) < 0.001f &&
          std::abs(heights[i] - 600) < 0.001f))
      return 1;
  }
  return !(std::abs(heights[0] - heights[1]) < 0.001f);
}
