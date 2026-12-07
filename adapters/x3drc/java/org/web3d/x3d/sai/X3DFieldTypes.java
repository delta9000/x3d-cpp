package org.web3d.x3d.sai;

/**
 * Access and type constants, numbered as in the Xj3D binding so classes compiled against it
 * (which inline these values) see the same numbers. Types that binding lacks are numbered
 * from 33.
 */
public interface X3DFieldTypes {
  int INPUT_ONLY = 1;
  int INITIALIZE_ONLY = 2;
  int INPUT_OUTPUT = 3;
  int OUTPUT_ONLY = 4;

  int UNKNOWN = 0;
  int SFBOOL = 1, MFBOOL = 2, MFINT32 = 3, SFINT32 = 4, SFLONG = 5, MFLONG = 6, SFFLOAT = 7, MFFLOAT = 8,
      SFDOUBLE = 9, MFDOUBLE = 10, SFTIME = 11, MFTIME = 12, SFNODE = 13, MFNODE = 14, SFVEC2F = 15,
      MFVEC2F = 16, SFVEC2D = 17, MFVEC2D = 18, SFVEC3F = 19, MFVEC3F = 20, SFVEC3D = 21, MFVEC3D = 22,
      MFROTATION = 23, SFROTATION = 24, MFCOLOR = 25, SFCOLOR = 26, MFCOLORRGBA = 27, SFCOLORRGBA = 28,
      SFIMAGE = 29, MFIMAGE = 30, SFSTRING = 31, MFSTRING = 32;
  int SFVEC4F = 33, MFVEC4F = 34, SFVEC4D = 35, MFVEC4D = 36, SFMATRIX3F = 37, MFMATRIX3F = 38,
      SFMATRIX3D = 39, MFMATRIX3D = 40, SFMATRIX4F = 41, MFMATRIX4F = 42, SFMATRIX4D = 43, MFMATRIX4D = 44;
}
