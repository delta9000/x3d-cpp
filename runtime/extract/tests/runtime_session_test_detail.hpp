#pragma once

#include "X3DParse.hpp"

namespace runtime_session_test_detail {

// A Transform driven by a TimeSensor->PositionInterpolator ROUTE chain: renders
// from buildSceneGraph, but only animates if buildFrom resolved the ROUTEs.
inline const char *kScene = R"X3D(<?xml version="1.0" encoding="UTF-8"?>
<X3D profile="Interchange" version="4.0">
  <Scene>
    <Viewpoint DEF="VP" position="0 0 10"/>
    <Transform DEF="Mover">
      <Shape><Appearance><Material/></Appearance><Box size="1 1 1"/></Shape>
    </Transform>
    <TimeSensor DEF="Clock" cycleInterval="4" loop="true"/>
    <PositionInterpolator DEF="Path" key="0 1"
                          keyValue="0 0 0 10 0 0"/>
    <ROUTE fromNode="Clock" fromField="fraction_changed"
           toNode="Path" toField="set_fraction"/>
    <ROUTE fromNode="Path" fromField="value_changed"
           toNode="Mover" toField="translation"/>
  </Scene>
</X3D>)X3D";

inline x3d::runtime::X3DDocument parse() {
  return x3d::codec::parseDocument(kScene, x3d::codec::Encoding::XML);
}

} // namespace runtime_session_test_detail
