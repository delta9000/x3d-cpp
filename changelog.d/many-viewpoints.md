### Fixed

- Worlds with many viewpoints no longer stall the hosts that list them. The list took a scene walk for each
  viewpoint, and the C ABI made it anew for every viewpoint it returned: a world of 80 Inlines with 237
  viewpoints did not open in the wgpu host within 45 seconds, and now lists them in 2 ms. In a world of
  90,000 shapes with one viewpoint the list and the navigation state together went from 216 ms to 15 ms.
