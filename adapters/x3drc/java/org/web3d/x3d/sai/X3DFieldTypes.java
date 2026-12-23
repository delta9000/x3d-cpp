package org.web3d.x3d.sai;

/**
 * Access and type constants, numbered as in the Xj3D binding so classes compiled against it
 * (which inline these values) see the same numbers. Types that binding lacks are numbered
 * from 33.
 */
public interface X3DFieldTypes {
  /** Access type: receives events and holds no value. */
  int INPUT_ONLY = 1;
  /** Access type: a value set when the node is made. */
  int INITIALIZE_ONLY = 2;
  /** Access type: receives and sends events, and holds a value. */
  int INPUT_OUTPUT = 3;
  /** Access type: sends events. */
  int OUTPUT_ONLY = 4;

  /** Not a known type. */
  int UNKNOWN = 0;
  /** SFBool. */
  int SFBOOL = 1;
  /** MFBool. */
  int MFBOOL = 2;
  /** MFInt32. */
  int MFINT32 = 3;
  /** SFInt32. */
  int SFINT32 = 4;
  /** Xj3D only; no X3D field has this type. */
  int SFLONG = 5;
  /** Xj3D only; no X3D field has this type. */
  int MFLONG = 6;
  /** SFFloat. */
  int SFFLOAT = 7;
  /** MFFloat. */
  int MFFLOAT = 8;
  /** SFDouble. */
  int SFDOUBLE = 9;
  /** MFDouble. */
  int MFDOUBLE = 10;
  /** SFTime. */
  int SFTIME = 11;
  /** MFTime. */
  int MFTIME = 12;
  /** SFNode. */
  int SFNODE = 13;
  /** MFNode. */
  int MFNODE = 14;
  /** SFVec2f. */
  int SFVEC2F = 15;
  /** MFVec2f. */
  int MFVEC2F = 16;
  /** SFVec2d. */
  int SFVEC2D = 17;
  /** MFVec2d. */
  int MFVEC2D = 18;
  /** SFVec3f. */
  int SFVEC3F = 19;
  /** MFVec3f. */
  int MFVEC3F = 20;
  /** SFVec3d. */
  int SFVEC3D = 21;
  /** MFVec3d. */
  int MFVEC3D = 22;
  /** MFRotation. */
  int MFROTATION = 23;
  /** SFRotation. */
  int SFROTATION = 24;
  /** MFColor. */
  int MFCOLOR = 25;
  /** SFColor. */
  int SFCOLOR = 26;
  /** MFColorRGBA. */
  int MFCOLORRGBA = 27;
  /** SFColorRGBA. */
  int SFCOLORRGBA = 28;
  /** SFImage. */
  int SFIMAGE = 29;
  /** MFImage. */
  int MFIMAGE = 30;
  /** SFString. */
  int SFSTRING = 31;
  /** MFString. */
  int MFSTRING = 32;
  /** SFVec4f. */
  int SFVEC4F = 33;
  /** MFVec4f. */
  int MFVEC4F = 34;
  /** SFVec4d. */
  int SFVEC4D = 35;
  /** MFVec4d. */
  int MFVEC4D = 36;
  /** SFMatrix3f. */
  int SFMATRIX3F = 37;
  /** MFMatrix3f. */
  int MFMATRIX3F = 38;
  /** SFMatrix3d. */
  int SFMATRIX3D = 39;
  /** MFMatrix3d. */
  int MFMATRIX3D = 40;
  /** SFMatrix4f. */
  int SFMATRIX4F = 41;
  /** MFMatrix4f. */
  int MFMATRIX4F = 42;
  /** SFMatrix4d. */
  int SFMATRIX4D = 43;
  /** MFMatrix4d. */
  int MFMATRIX4D = 44;
}
