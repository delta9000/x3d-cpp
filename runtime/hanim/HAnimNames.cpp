#include "HAnimNames.hpp"

#include "FieldRead.hpp"
#include "x3d/nodes/HAnimHumanoid.hpp"
#include "x3d/nodes/HAnimJoint.hpp"
#include "x3d/nodes/HAnimSegment.hpp"
#include "x3d/nodes/HAnimSite.hpp"

#include <algorithm>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace x3d::runtime::hanim {

namespace {

using namespace x3d::nodes;

// ISO/IEC 19774-1:2019, Architecture hierarchy and feature points.
// Canonical names, parents and LOAs from the vendored X3D UOM's
// hanimJointNameValues, hanimSegmentNameValues and hanimFeaturePointNameValues.
constexpr HAnimName kJoints[] = {
  {"humanoid_root", "", 0},
  {"sacroiliac", "humanoid_root", 1},
  {"l_hip", "sacroiliac", 1},
  {"l_knee", "l_hip", 1},
  {"l_talocrural", "l_knee", 1},
  {"l_talocalcaneonavicular", "l_talocrural", 4},
  {"l_cuneonavicular_1", "l_talocalcaneonavicular", 4},
  {"l_tarsometatarsal_1", "l_cuneonavicular_1", 4},
  {"l_metatarsophalangeal_1", "l_tarsometatarsal_1", 4},
  {"l_tarsal_interphalangeal_1", "l_metatarsophalangeal_1", 4},
  {"l_cuneonavicular_2", "l_talocalcaneonavicular", 4},
  {"l_tarsometatarsal_2", "l_cuneonavicular_2", 2},
  {"l_metatarsophalangeal_2", "l_tarsometatarsal_2", 1},
  {"l_tarsal_proximal_interphalangeal_2", "l_metatarsophalangeal_2", 4},
  {"l_tarsal_distal_interphalangeal_2", "l_tarsal_proximal_interphalangeal_2", 2},
  {"l_cuneonavicular_3", "l_talocalcaneonavicular", 4},
  {"l_tarsometatarsal_3", "l_cuneonavicular_3", 4},
  {"l_metatarsophalangeal_3", "l_tarsometatarsal_3", 4},
  {"l_tarsal_proximal_interphalangeal_3", "l_metatarsophalangeal_3", 4},
  {"l_tarsal_distal_interphalangeal_3", "l_tarsal_proximal_interphalangeal_3", 4},
  {"l_calcaneocuboid", "l_talocrural", 4},
  {"l_transversetarsal", "l_calcaneocuboid", 4},
  {"l_tarsometatarsal_4", "l_transversetarsal", 4},
  {"l_metatarsophalangeal_4", "l_tarsometatarsal_4", 4},
  {"l_tarsal_proximal_interphalangeal_4", "l_metatarsophalangeal_4", 4},
  {"l_tarsal_distal_interphalangeal_4", "l_tarsal_proximal_interphalangeal_4", 4},
  {"l_tarsometatarsal_5", "l_transversetarsal", 4},
  {"l_metatarsophalangeal_5", "l_tarsometatarsal_5", 4},
  {"l_tarsal_proximal_interphalangeal_5", "l_metatarsophalangeal_5", 4},
  {"l_tarsal_distal_interphalangeal_5", "l_tarsal_proximal_interphalangeal_5", 4},
  {"r_hip", "sacroiliac", 1},
  {"r_knee", "r_hip", 1},
  {"r_talocrural", "r_knee", 1},
  {"r_talocalcaneonavicular", "r_talocrural", 4},
  {"r_cuneonavicular_1", "r_talocalcaneonavicular", 4},
  {"r_tarsometatarsal_1", "r_cuneonavicular_1", 4},
  {"r_metatarsophalangeal_1", "r_tarsometatarsal_1", 4},
  {"r_tarsal_interphalangeal_1", "r_metatarsophalangeal_1", 4},
  {"r_cuneonavicular_2", "r_talocalcaneonavicular", 4},
  {"r_tarsometatarsal_2", "r_cuneonavicular_2", 2},
  {"r_metatarsophalangeal_2", "r_tarsometatarsal_2", 1},
  {"r_tarsal_proximal_interphalangeal_2", "r_metatarsophalangeal_2", 4},
  {"r_tarsal_distal_interphalangeal_2", "r_tarsal_proximal_interphalangeal_2", 2},
  {"r_cuneonavicular_3", "r_talocalcaneonavicular", 4},
  {"r_tarsometatarsal_3", "r_cuneonavicular_3", 4},
  {"r_metatarsophalangeal_3", "r_tarsometatarsal_3", 4},
  {"r_tarsal_proximal_interphalangeal_3", "r_metatarsophalangeal_3", 4},
  {"r_tarsal_distal_interphalangeal_3", "r_tarsal_proximal_interphalangeal_3", 4},
  {"r_calcaneocuboid", "r_talocrural", 4},
  {"r_transversetarsal", "r_calcaneocuboid", 4},
  {"r_tarsometatarsal_4", "r_transversetarsal", 4},
  {"r_metatarsophalangeal_4", "r_tarsometatarsal_4", 4},
  {"r_tarsal_proximal_interphalangeal_4", "r_metatarsophalangeal_4", 4},
  {"r_tarsal_distal_interphalangeal_4", "r_tarsal_proximal_interphalangeal_4", 4},
  {"r_tarsometatarsal_5", "r_transversetarsal", 4},
  {"r_metatarsophalangeal_5", "r_tarsometatarsal_5", 4},
  {"r_tarsal_proximal_interphalangeal_5", "r_metatarsophalangeal_5", 4},
  {"r_tarsal_distal_interphalangeal_5", "r_tarsal_proximal_interphalangeal_5", 4},
  {"vl5", "humanoid_root", 1},
  {"vl4", "vl5", 3},
  {"vl3", "vl4", 2},
  {"vl2", "vl3", 3},
  {"vl1", "vl2", 2},
  {"vt12", "vl1", 3},
  {"vt11", "vt12", 3},
  {"vt10", "vt11", 2},
  {"vt9", "vt10", 3},
  {"vt8", "vt9", 3},
  {"vt7", "vt8", 3},
  {"vt6", "vt7", 2},
  {"vt5", "vt6", 3},
  {"vt4", "vt5", 3},
  {"vt3", "vt4", 3},
  {"vt2", "vt3", 3},
  {"vt1", "vt2", 2},
  {"vc7", "vt1", 3},
  {"vc6", "vc7", 3},
  {"vc5", "vc6", 3},
  {"vc4", "vc5", 2},
  {"vc3", "vc4", 3},
  {"vc2", "vc3", 2},
  {"vc1", "vc2", 3},
  {"skullbase", "vc1", 1},
  {"l_eyelid_joint", "skullbase", 3},
  {"r_eyelid_joint", "skullbase", 3},
  {"l_eyeball_joint", "skullbase", 3},
  {"r_eyeball_joint", "skullbase", 3},
  {"l_eyebrow_joint", "skullbase", 3},
  {"r_eyebrow_joint", "skullbase", 3},
  {"temporomandibular", "skullbase", 3},
  {"l_sternoclavicular", "vt1", 2},
  {"l_acromioclavicular", "l_sternoclavicular", 2},
  {"l_shoulder", "l_acromioclavicular", 1},
  {"l_elbow", "l_shoulder", 1},
  {"l_radiocarpal", "l_elbow", 1},
  {"l_midcarpal_1", "l_radiocarpal", 4},
  {"l_carpometacarpal_1", "l_midcarpal_1", 2},
  {"l_metacarpophalangeal_1", "l_carpometacarpal_1", 2},
  {"l_carpal_interphalangeal_1", "l_metacarpophalangeal_1", 2},
  {"l_midcarpal_2", "l_radiocarpal", 4},
  {"l_carpometacarpal_2", "l_midcarpal_2", 2},
  {"l_metacarpophalangeal_2", "l_carpometacarpal_2", 2},
  {"l_carpal_proximal_interphalangeal_2", "l_metacarpophalangeal_2", 2},
  {"l_carpal_distal_interphalangeal_2", "l_carpal_proximal_interphalangeal_2", 2},
  {"l_midcarpal_3", "l_radiocarpal", 4},
  {"l_carpometacarpal_3", "l_midcarpal_3", 2},
  {"l_metacarpophalangeal_3", "l_carpometacarpal_3", 2},
  {"l_carpal_proximal_interphalangeal_3", "l_metacarpophalangeal_3", 2},
  {"l_carpal_distal_interphalangeal_3", "l_carpal_proximal_interphalangeal_3", 2},
  {"l_midcarpal_4_5", "l_radiocarpal", 4},
  {"l_carpometacarpal_4", "l_midcarpal_4_5", 2},
  {"l_metacarpophalangeal_4", "l_carpometacarpal_4", 2},
  {"l_carpal_proximal_interphalangeal_4", "l_metacarpophalangeal_4", 2},
  {"l_carpal_distal_interphalangeal_4", "l_carpal_proximal_interphalangeal_4", 2},
  {"l_carpometacarpal_5", "l_midcarpal_4_5", 2},
  {"l_metacarpophalangeal_5", "l_carpometacarpal_5", 2},
  {"l_carpal_proximal_interphalangeal_5", "l_metacarpophalangeal_5", 2},
  {"l_carpal_distal_interphalangeal_5", "l_carpal_proximal_interphalangeal_5", 2},
  {"r_sternoclavicular", "vt1", 2},
  {"r_acromioclavicular", "r_sternoclavicular", 2},
  {"r_shoulder", "r_acromioclavicular", 1},
  {"r_elbow", "r_shoulder", 1},
  {"r_radiocarpal", "r_elbow", 1},
  {"r_midcarpal_1", "r_radiocarpal", 4},
  {"r_carpometacarpal_1", "r_midcarpal_1", 2},
  {"r_metacarpophalangeal_1", "r_carpometacarpal_1", 2},
  {"r_carpal_interphalangeal_1", "r_metacarpophalangeal_1", 2},
  {"r_midcarpal_2", "r_radiocarpal", 4},
  {"r_carpometacarpal_2", "r_midcarpal_2", 2},
  {"r_metacarpophalangeal_2", "r_carpometacarpal_2", 2},
  {"r_carpal_proximal_interphalangeal_2", "r_metacarpophalangeal_2", 2},
  {"r_carpal_distal_interphalangeal_2", "r_carpal_proximal_interphalangeal_2", 2},
  {"r_midcarpal_3", "r_radiocarpal", 4},
  {"r_carpometacarpal_3", "r_midcarpal_3", 2},
  {"r_metacarpophalangeal_3", "r_carpometacarpal_3", 2},
  {"r_carpal_proximal_interphalangeal_3", "r_metacarpophalangeal_3", 2},
  {"r_carpal_distal_interphalangeal_3", "r_carpal_proximal_interphalangeal_3", 2},
  {"r_midcarpal_4_5", "r_radiocarpal", 4},
  {"r_carpometacarpal_4", "r_midcarpal_4_5", 2},
  {"r_metacarpophalangeal_4", "r_carpometacarpal_4", 2},
  {"r_carpal_proximal_interphalangeal_4", "r_metacarpophalangeal_4", 2},
  {"r_carpal_distal_interphalangeal_4", "r_carpal_proximal_interphalangeal_4", 2},
  {"r_carpometacarpal_5", "r_midcarpal_4_5", 2},
  {"r_metacarpophalangeal_5", "r_carpometacarpal_5", 2},
  {"r_carpal_proximal_interphalangeal_5", "r_metacarpophalangeal_5", 2},
  {"r_carpal_distal_interphalangeal_5", "r_carpal_proximal_interphalangeal_5", 2},
};

constexpr HAnimName kSegments[] = {
  {"sacrum", "humanoid_root", 1},
  {"pelvis", "sacroiliac", 1},
  {"l_thigh", "l_hip", 1},
  {"l_calf", "l_knee", 1},
  {"l_talus", "l_talocrural", 1},
  {"l_navicular", "l_talocalcaneonavicular", 4},
  {"l_cuneiform_1", "l_cuneonavicular_1", 4},
  {"l_metatarsal_1", "l_tarsometatarsal_1", 4},
  {"l_tarsal_proximal_phalanx_1", "l_metatarsophalangeal_1", 4},
  {"l_tarsal_distal_phalanx_1", "l_tarsal_interphalangeal_1", 4},
  {"l_cuneiform_2", "l_cuneonavicular_2", 4},
  {"l_metatarsal_2", "l_tarsometatarsal_2", 2},
  {"l_tarsal_proximal_phalanx_2", "l_metatarsophalangeal_2", 1},
  {"l_tarsal_middle_phalanx_2", "l_tarsal_proximal_interphalangeal_2", 4},
  {"l_tarsal_distal_phalanx_2", "l_tarsal_distal_interphalangeal_2", 2},
  {"l_cuneiform_3", "l_cuneonavicular_3", 4},
  {"l_metatarsal_3", "l_tarsometatarsal_3", 4},
  {"l_tarsal_proximal_phalanx_3", "l_metatarsophalangeal_3", 4},
  {"l_tarsal_middle_phalanx_3", "l_tarsal_proximal_interphalangeal_3", 4},
  {"l_tarsal_distal_phalanx_3", "l_tarsal_distal_interphalangeal_3", 4},
  {"l_calcaneus", "l_calcaneocuboid", 4},
  {"l_cuboid", "l_transversetarsal", 4},
  {"l_metatarsal_4", "l_tarsometatarsal_4", 4},
  {"l_tarsal_proximal_phalanx_4", "l_metatarsophalangeal_4", 4},
  {"l_tarsal_middle_phalanx_4", "l_tarsal_proximal_interphalangeal_4", 4},
  {"l_tarsal_distal_phalanx_4", "l_tarsal_distal_interphalangeal_4", 4},
  {"l_metatarsal_5", "l_tarsometatarsal_5", 4},
  {"l_tarsal_proximal_phalanx_5", "l_metatarsophalangeal_5", 4},
  {"l_tarsal_middle_phalanx_5", "l_tarsal_proximal_interphalangeal_5", 4},
  {"l_tarsal_distal_phalanx_5", "l_tarsal_distal_interphalangeal_5", 4},
  {"r_thigh", "r_hip", 1},
  {"r_calf", "r_knee", 1},
  {"r_talus", "r_talocrural", 1},
  {"r_navicular", "r_talocalcaneonavicular", 4},
  {"r_cuneiform_1", "r_cuneonavicular_1", 4},
  {"r_metatarsal_1", "r_tarsometatarsal_1", 4},
  {"r_tarsal_proximal_phalanx_1", "r_metatarsophalangeal_1", 4},
  {"r_tarsal_distal_phalanx_1", "r_tarsal_interphalangeal_1", 4},
  {"r_cuneiform_2", "r_cuneonavicular_2", 4},
  {"r_metatarsal_2", "r_tarsometatarsal_2", 2},
  {"r_tarsal_proximal_phalanx_2", "r_metatarsophalangeal_2", 1},
  {"r_tarsal_middle_phalanx_2", "r_tarsal_proximal_interphalangeal_2", 4},
  {"r_tarsal_distal_phalanx_2", "r_tarsal_distal_interphalangeal_2", 2},
  {"r_cuneiform_3", "r_cuneonavicular_3", 4},
  {"r_metatarsal_3", "r_tarsometatarsal_3", 4},
  {"r_tarsal_proximal_phalanx_3", "r_metatarsophalangeal_3", 4},
  {"r_tarsal_middle_phalanx_3", "r_tarsal_proximal_interphalangeal_3", 4},
  {"r_tarsal_distal_phalanx_3", "r_tarsal_distal_interphalangeal_3", 4},
  {"r_calcaneus", "r_calcaneocuboid", 4},
  {"r_cuboid", "r_transversetarsal", 4},
  {"r_metatarsal_4", "r_tarsometatarsal_4", 4},
  {"r_tarsal_proximal_phalanx_4", "r_metatarsophalangeal_4", 4},
  {"r_tarsal_middle_phalanx_4", "r_tarsal_proximal_interphalangeal_4", 4},
  {"r_tarsal_distal_phalanx_4", "r_tarsal_distal_interphalangeal_4", 4},
  {"r_metatarsal_5", "r_tarsometatarsal_5", 4},
  {"r_tarsal_proximal_phalanx_5", "r_metatarsophalangeal_5", 4},
  {"r_tarsal_middle_phalanx_5", "r_tarsal_proximal_interphalangeal_5", 4},
  {"r_tarsal_distal_phalanx_5", "r_tarsal_distal_interphalangeal_5", 4},
  {"l5", "vl5", 1},
  {"l4", "vl4", 3},
  {"l3", "vl3", 2},
  {"l2", "vl2", 3},
  {"l1", "vl1", 2},
  {"t12", "vt12", 3},
  {"t11", "vt11", 3},
  {"t10", "vt10", 2},
  {"t9", "vt9", 3},
  {"t8", "vt8", 3},
  {"t7", "vt7", 3},
  {"t6", "vt6", 2},
  {"t5", "vt5", 3},
  {"t4", "vt4", 3},
  {"t3", "vt3", 3},
  {"t2", "vt2", 3},
  {"t1", "vt1", 2},
  {"c7", "vc7", 3},
  {"c6", "vc6", 3},
  {"c5", "vc5", 3},
  {"c4", "vc4", 2},
  {"c3", "vc3", 3},
  {"c2", "vc2", 2},
  {"c1", "vc1", 3},
  {"skull", "skullbase", 1},
  {"l_eyelid", "l_eyelid_joint", 3},
  {"r_eyelid", "r_eyelid_joint", 3},
  {"l_eyeball", "l_eyeball_joint", 3},
  {"r_eyeball", "r_eyeball_joint", 3},
  {"l_eyebrow", "l_eyebrow_joint", 3},
  {"r_eyebrow", "r_eyebrow_joint", 3},
  {"jaw", "temporomandibular", 3},
  {"l_clavicle", "l_sternoclavicular", 2},
  {"l_scapula", "l_acromioclavicular", 2},
  {"l_upperarm", "l_shoulder", 1},
  {"l_forearm", "l_elbow", 1},
  {"l_carpal", "l_radiocarpal", 1},
  {"l_trapezium", "l_midcarpal_1", 4},
  {"l_metacarpal_1", "l_carpometacarpal_1", 2},
  {"l_carpal_proximal_phalanx_1", "l_metacarpophalangeal_1", 2},
  {"l_carpal_distal_phalanx_1", "l_carpal_interphalangeal_1", 2},
  {"l_trapezoid", "l_midcarpal_2", 4},
  {"l_metacarpal_2", "l_carpometacarpal_2", 2},
  {"l_carpal_proximal_phalanx_2", "l_metacarpophalangeal_2", 2},
  {"l_carpal_middle_phalanx_2", "l_carpal_proximal_interphalangeal_2", 2},
  {"l_carpal_distal_phalanx_2", "l_carpal_distal_interphalangeal_2", 2},
  {"l_capitate", "l_midcarpal_3", 4},
  {"l_metacarpal_3", "l_carpometacarpal_3", 2},
  {"l_carpal_proximal_phalanx_3", "l_metacarpophalangeal_3", 2},
  {"l_carpal_middle_phalanx_3", "l_carpal_proximal_interphalangeal_3", 2},
  {"l_carpal_distal_phalanx_3", "l_carpal_distal_interphalangeal_3", 2},
  {"l_hamate", "l_midcarpal_4_5", 4},
  {"l_metacarpal_4", "l_carpometacarpal_4", 2},
  {"l_carpal_proximal_phalanx_4", "l_metacarpophalangeal_4", 2},
  {"l_carpal_middle_phalanx_4", "l_carpal_proximal_interphalangeal_4", 2},
  {"l_carpal_distal_phalanx_4", "l_carpal_distal_interphalangeal_4", 2},
  {"l_metacarpal_5", "l_carpometacarpal_5", 2},
  {"l_carpal_proximal_phalanx_5", "l_metacarpophalangeal_5", 2},
  {"l_carpal_middle_phalanx_5", "l_carpal_proximal_interphalangeal_5", 2},
  {"l_carpal_distal_phalanx_5", "l_carpal_distal_interphalangeal_5", 2},
  {"r_clavicle", "r_sternoclavicular", 2},
  {"r_scapula", "r_acromioclavicular", 2},
  {"r_upperarm", "r_shoulder", 1},
  {"r_forearm", "r_elbow", 1},
  {"r_carpal", "r_radiocarpal", 1},
  {"r_trapezium", "r_midcarpal_1", 4},
  {"r_metacarpal_1", "r_carpometacarpal_1", 2},
  {"r_carpal_proximal_phalanx_1", "r_metacarpophalangeal_1", 2},
  {"r_carpal_distal_phalanx_1", "r_carpal_interphalangeal_1", 2},
  {"r_trapezoid", "r_midcarpal_2", 4},
  {"r_metacarpal_2", "r_carpometacarpal_2", 2},
  {"r_carpal_proximal_phalanx_2", "r_metacarpophalangeal_2", 2},
  {"r_carpal_middle_phalanx_2", "r_carpal_proximal_interphalangeal_2", 2},
  {"r_carpal_distal_phalanx_2", "r_carpal_distal_interphalangeal_2", 2},
  {"r_capitate", "r_midcarpal_3", 4},
  {"r_metacarpal_3", "r_carpometacarpal_3", 2},
  {"r_carpal_proximal_phalanx_3", "r_metacarpophalangeal_3", 2},
  {"r_carpal_middle_phalanx_3", "r_carpal_proximal_interphalangeal_3", 2},
  {"r_carpal_distal_phalanx_3", "r_carpal_distal_interphalangeal_3", 2},
  {"r_hamate", "r_midcarpal_4_5", 4},
  {"r_metacarpal_4", "r_carpometacarpal_4", 2},
  {"r_carpal_proximal_phalanx_4", "r_metacarpophalangeal_4", 2},
  {"r_carpal_middle_phalanx_4", "r_carpal_proximal_interphalangeal_4", 2},
  {"r_carpal_distal_phalanx_4", "r_carpal_distal_interphalangeal_4", 2},
  {"r_metacarpal_5", "r_carpometacarpal_5", 2},
  {"r_carpal_proximal_phalanx_5", "r_metacarpophalangeal_5", 2},
  {"r_carpal_middle_phalanx_5", "r_carpal_proximal_interphalangeal_5", 2},
  {"r_carpal_distal_phalanx_5", "r_carpal_distal_interphalangeal_5", 2},
};

constexpr HAnimName kSites[] = {
  {"skull_vertex", "skull", 1},
  {"glabella", "skull", 1},
  {"sellion", "skull", 1},
  {"l_infraorbitale", "skull", 1},
  {"l_tragion", "skull", 1},
  {"l_gonion", "skull", 1},
  {"r_infraorbitale", "skull", 1},
  {"r_tragion", "skull", 1},
  {"r_gonion", "skull", 1},
  {"supramenton", "jaw", 3},
  {"cervicale", "t1", 2},
  {"adams_apple", "c2", 2},
  {"suprasternale", "t1", 2},
  {"substernale", "t10", 2},
  {"l_clavicle", "l_clavicle", 2},
  {"l_acromion", "l_clavicle", 2},
  {"l_axilla_proximal", "l_clavicle", 2},
  {"l_axilla_distal", "l_clavicle", 2},
  {"l_axilla_posterior_folds", "l_clavicle", 2},
  {"r_clavicle", "r_clavicle", 2},
  {"r_acromion", "r_clavicle", 2},
  {"r_axilla_proximal", "r_clavicle", 2},
  {"r_axilla_distal", "r_clavicle", 2},
  {"r_axilla_posterior_folds", "r_clavicle", 2},
  {"spine_1_middle_back", "t5", 3},
  {"spine_2_lower_back", "l2", 3},
  {"waist_preferred_anterior", "l2", 3},
  {"waist_preferred_posterior", "l2", 3},
  {"l_rib10", "l2", 3},
  {"l_thelion", "t9", 3},
  {"r_rib10", "l2", 3},
  {"r_thelion", "t9", 3},
  {"l_asis", "pelvis", 1},
  {"l_iliocristale", "pelvis", 1},
  {"l_psis", "pelvis", 1},
  {"r_asis", "pelvis", 1},
  {"r_iliocristale", "pelvis", 1},
  {"r_psis", "pelvis", 1},
  {"crotch", "pelvis", 1},
  {"l_femoral_lateral_epicondyle", "l_thigh", 1},
  {"l_femoral_medial_epicondyle", "l_thigh", 1},
  {"l_suprapatella", "l_thigh", 1},
  {"l_trochanterion", "pelvis", 1},
  {"r_femoral_lateral_epicondyle", "r_thigh", 1},
  {"r_femoral_medial_epicondyle", "r_thigh", 1},
  {"r_suprapatella", "r_thigh", 1},
  {"r_trochanterion", "pelvis", 1},
  {"l_tibiale", "l_calf", 1},
  {"l_medial_malleolus", "l_calf", 1},
  {"l_lateral_malleolus", "l_calf", 1},
  {"l_sphyrion", "l_talus", 1},
  {"r_tibiale", "r_calf", 1},
  {"r_medial_malleolus", "r_calf", 1},
  {"r_lateral_malleolus", "r_calf", 1},
  {"r_sphyrion", "r_talus", 1},
  {"l_metatarsal_phalanx_1", "l_tarsal_proximal_phalanx_1", 4},
  {"l_metatarsal_phalanx_5", "l_tarsal_proximal_phalanx_5", 4},
  {"l_dactylion", "l_carpal_distal_phalanx_2", 2},
  {"l_calcaneus_posterior", "l_talus", 1},
  {"r_metatarsal_phalanx_1", "r_tarsal_proximal_phalanx_1", 4},
  {"r_metatarsal_phalanx_5", "r_tarsal_proximal_phalanx_5", 4},
  {"r_dactylion", "r_carpal_distal_phalanx_2", 2},
  {"r_calcaneus_posterior", "r_talus", 1},
  {"l_humeral_lateral_epicondyle", "l_upperarm", 1},
  {"l_humeral_medial_epicondyle", "l_forearm", 1},
  {"l_olecranon", "l_forearm", 1},
  {"r_humeral_lateral_epicondyle", "r_upperarm", 1},
  {"r_humeral_medial_epicondyle", "r_forearm", 1},
  {"r_olecranon", "r_forearm", 1},
  {"l_radiale", "l_forearm", 1},
  {"l_ulnar_styloid", "l_carpal", 1},
  {"l_radial_styloid", "l_forearm", 1},
  {"r_radiale", "r_forearm", 1},
  {"r_ulnar_styloid", "r_carpal", 1},
  {"r_radial_styloid", "r_forearm", 1},
  {"l_metacarpal_phalanx_2", "l_metacarpal_2", 2},
  {"l_metacarpal_phalanx_3", "l_metacarpal_3", 2},
  {"l_metacarpal_phalanx_5", "l_metacarpal_5", 2},
  {"r_metacarpal_phalanx_2", "r_metacarpal_2", 2},
  {"r_metacarpal_phalanx_3", "r_metacarpal_3", 2},
  {"r_metacarpal_phalanx_5", "r_metacarpal_5", 2},
  {"nuchale", "skull", 1},
  {"l_neck_base", "c7", 3},
  {"r_neck_base", "c7", 3},
  {"navel", "l5", 1},
  {"l_ectocanthus", "skull", 1},
  {"r_ectocanthus", "skull", 1},
  {"menton", "jaw", 3},
  {"mesosternale", "t6", 2},
  {"opisthocranion", "skull", 1},
  {"l_knee_crease", "l_thigh", 1},
  {"r_knee_crease", "r_thigh", 1},
  {"rear_center_midsagittal_plane", "t6", 2},
  {"buttocks_standing_wall_contact_point", "pelvis", 1},
  {"l_chest_midsagittal_plane", "t6", 2},
  {"r_chest_midsagittal_plane", "t6", 2},
  {"l_bideltoid", "l_upperarm", 1},
  {"r_bideltoid", "r_upperarm", 1},
  {"l_carpal_distal_phalanx_1", "l_carpal_distal_phalanx_1", 2},
  {"l_carpal_distal_phalanx_2", "l_carpal_distal_phalanx_2", 2},
  {"l_carpal_distal_phalanx_3", "l_carpal_distal_phalanx_3", 2},
  {"l_carpal_distal_phalanx_4", "l_carpal_distal_phalanx_4", 2},
  {"l_carpal_distal_phalanx_5", "l_carpal_distal_phalanx_5", 2},
  {"r_carpal_distal_phalanx_1", "r_carpal_distal_phalanx_1", 2},
  {"r_carpal_distal_phalanx_2", "r_carpal_distal_phalanx_2", 2},
  {"r_carpal_distal_phalanx_3", "r_carpal_distal_phalanx_3", 2},
  {"r_carpal_distal_phalanx_4", "r_carpal_distal_phalanx_4", 2},
  {"r_carpal_distal_phalanx_5", "r_carpal_distal_phalanx_5", 2},
  {"l_tarsal_distal_phalanx_1", "l_tarsal_distal_phalanx_1", 4},
  {"l_tarsal_distal_phalanx_2", "l_tarsal_distal_phalanx_2", 2},
  {"l_tarsal_distal_phalanx_3", "l_tarsal_distal_phalanx_3", 4},
  {"l_tarsal_distal_phalanx_4", "l_tarsal_distal_phalanx_4", 4},
  {"l_tarsal_distal_phalanx_5", "l_tarsal_distal_phalanx_5", 4},
  {"r_tarsal_distal_phalanx_1", "r_tarsal_distal_phalanx_1", 4},
  {"r_tarsal_distal_phalanx_2", "r_tarsal_distal_phalanx_2", 2},
  {"r_tarsal_distal_phalanx_3", "r_tarsal_distal_phalanx_3", 4},
  {"r_tarsal_distal_phalanx_4", "r_tarsal_distal_phalanx_4", 4},
  {"r_tarsal_distal_phalanx_5", "r_tarsal_distal_phalanx_5", 4},
};

const HAnimName *findName(std::span<const HAnimName> table, std::string_view name) {
  const auto it = std::ranges::find(table, name, &HAnimName::name);
  return it == table.end() ? nullptr : &*it;
}

// ISO/IEC 19774-1 Annex E.4 permits a humanoid-name prefix when several
// figures share a file.
std::string_view unqualified(std::string_view name, std::string_view humanoid) {
  if (!humanoid.empty() && name.size() > humanoid.size() && name.starts_with(humanoid) &&
      name[humanoid.size()] == '_')
    name.remove_prefix(humanoid.size() + 1);
  return name;
}

bool isStandardSite(std::string_view name) {
  for (std::string_view suffix : {"_pt", "_tip", "_view"}) {
    if (name.ends_with(suffix)) {
      name.remove_suffix(suffix.size());
      return findName(kSites, name) != nullptr;
    }
  }
  return false;
}

} // namespace

std::span<const HAnimName> standardJointNames() { return kJoints; }
std::span<const HAnimName> standardSegmentNames() { return kSegments; }
std::span<const HAnimName> standardSiteNames() { return kSites; }

const HAnimName *findStandardName(std::span<const HAnimName> table, std::string_view name,
                                  std::string_view humanoid) {
  // Even a humanoid named "l" or "r" keeps the exact name.
  const auto *entry = findName(table, name);
  const auto base = unqualified(name, humanoid);
  return entry || name == base ? entry : findName(table, base);
}

std::vector<HAnimDiagnostic> validateHAnim(const HAnimHumanoid &humanoid) {
  using Kind = HAnimDiagnostic::Kind;
  std::vector<HAnimDiagnostic> diagnostics;
  std::unordered_set<const X3DNode *> namedNodes;
  std::unordered_set<std::string_view> jointNames;
  std::unordered_set<std::string_view> reportedDuplicates;
  std::vector<std::pair<const HAnimJoint *, const HAnimJoint *>> placements;

  auto anatomicalName = [&](std::span<const HAnimName> table, std::string_view name) {
    return findStandardName(table, name, humanoid.getName());
  };

  auto checkName = [&](const X3DNode *node) {
    if (!node || !namedNodes.insert(node).second) return;
    if (const auto *joint = dynamic_cast<const HAnimJoint *>(node)) {
      const auto &name = joint->getName();
      if (!anatomicalName(kJoints, name))
        diagnostics.push_back({Kind::NonStandardJointName, name, "non-standard joint name '" + name + "'"});
      if (!jointNames.insert(name).second && reportedDuplicates.insert(name).second)
        diagnostics.push_back({Kind::DuplicateJointName, name, "duplicate joint name '" + name + "'"});
    } else if (const auto *segment = dynamic_cast<const HAnimSegment *>(node)) {
      const auto &name = segment->getName();
      if (!anatomicalName(kSegments, name))
        diagnostics.push_back({Kind::NonStandardSegmentName, name, "non-standard segment name '" + name + "'"});
    } else if (const auto *site = dynamic_cast<const HAnimSite *>(node)) {
      const auto &name = site->getName();
      if (!isStandardSite(name) && !isStandardSite(unqualified(name, humanoid.getName())))
        diagnostics.push_back({Kind::NonStandardSiteName, name, "non-standard site name '" + name + "'"});
    }
  };

  // A USE may place one joint below multiple parents. Check each distinct
  // placement, while visiting each object only once for its name.
  std::unordered_map<const X3DNode *, std::unordered_set<const HAnimJoint *>> visited;
  auto walk = [&](auto &&self, const X3DNode *node, const HAnimJoint *parent) -> void {
    if (!node || dynamic_cast<const HAnimHumanoid *>(node) ||
        !visited[node].insert(parent).second)
      return;
    checkName(node);
    if (const auto *joint = dynamic_cast<const HAnimJoint *>(node)) {
      placements.emplace_back(joint, parent);
      parent = joint;
    }
    forEachChildNode(*node, [&](const auto &field, const auto &child) {
      if (field.x3dName == "children") self(self, child.get(), parent);
    });
  };
  for (const auto &root : humanoid.getSkeleton()) walk(walk, root.get(), nullptr);
  for (const auto *refs : {&humanoid.getJoints(), &humanoid.getSegments(),
                          &humanoid.getSites(), &humanoid.getViewpoints()})
    for (const auto &node : *refs) checkName(node.get());

  std::unordered_set<std::string_view> placedNames;
  for (const auto &placement : placements)
    if (const auto *entry = anatomicalName(kJoints, placement.first->getName()))
      placedNames.insert(entry->name);
  const int loa = humanoid.getLoa();
  if (loa < -1 || loa > 4) {
    diagnostics.push_back({Kind::InvalidLoa, {}, "loa " + std::to_string(loa) + " is outside [-1, 4]"});
  } else if (loa >= 0) {
    // Only a joint placed in the skeleton satisfies a required joint.
    for (const auto &entry : kJoints)
      if (entry.loa <= loa && !placedNames.contains(entry.name))
        diagnostics.push_back({Kind::MissingRequiredJoint, std::string(entry.name),
                               "loa " + std::to_string(loa) + " requires joint '" + std::string(entry.name) + "'"});
  }

  auto parentLabel = [](std::string_view name) {
    return name.empty() ? std::string("a skeleton root") : "'" + std::string(name) + "'";
  };
  for (const auto &[joint, parent] : placements) {
    const auto &name = joint->getName();
    const auto *entry = anatomicalName(kJoints, name);
    if (!entry) continue;
    std::string_view expected = entry->parent;
    // At lower LOAs a higher-LOA intermediary may be omitted. A present
    // intermediary or one required by the declared LOA still constrains placement.
    const int minimumLoa = std::max(loa, entry->loa);
    while (const auto *ancestor = findName(kJoints, expected)) {
      if (ancestor->loa <= minimumLoa || placedNames.contains(expected)) break;
      expected = ancestor->parent;
    }
    const auto *actual = parent ? anatomicalName(kJoints, parent->getName()) : nullptr;
    if ((!parent && expected.empty()) || (actual && actual->name == expected))
      continue;
    diagnostics.push_back({Kind::UnexpectedJointParent, name,
                           "joint '" + name + "' has parent " +
                           (parent ? "'" + parent->getName() + "'" : std::string("a skeleton root")) +
                           ", expected " + parentLabel(expected)});
  }
  return diagnostics;
}

} // namespace x3d::runtime::hanim
