### Changed

- Scenes made mostly of numbers (meshes, animation keys) load two to four times
  faster from ClassicVRML and VRML97, and 1.7 to 3 times faster from JSON.
  Reading a JSON mesh no longer needs several times the file's size in memory.
