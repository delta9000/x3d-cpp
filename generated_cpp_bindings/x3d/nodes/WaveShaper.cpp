#include "x3d/nodes/WaveShaper.hpp"

namespace x3d::nodes {
using namespace x3d::core;

std::string WaveShaper::nodeTypeName() const { return "WaveShaper"; }

std::string WaveShaper::defaultContainerField() const {
  return getDefaultContainerField();
}

X3DVersion WaveShaper::introducedIn() const { return X3DVersion{4, 0}; }

const FieldTable &WaveShaper::fields() const {
  static const FieldTable table = [] {
    FieldTable t;

    t.push_back(FieldInfo{
        "channelCount", X3DFieldType::SFInt32, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const WaveShaper &>(n)
                              .X3DSoundProcessingNode::getChannelCount());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<WaveShaper &>(n)
              .X3DSoundProcessingNode::emitChannelCount(
                  std::any_cast<SFInt32>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const WaveShaper &>(n)
                       .X3DSoundProcessingNode::getChannelCount(),
                  &typeid(SFInt32)};
        },

        X3DVersion{4, 0}

    });

    t.push_back(FieldInfo{
        "channelCountMode", X3DFieldType::SFEnum, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const WaveShaper &>(n)
                              .X3DSoundProcessingNode::getChannelCountMode());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<WaveShaper &>(n)
              .X3DSoundProcessingNode::setChannelCountMode(
                  std::any_cast<ChannelCountModeChoices>(v));
        },

        [](const X3DNode &n) -> std::string {
          return to_string(dynamic_cast<const WaveShaper &>(n)
                               .X3DSoundProcessingNode::getChannelCountMode());
        },

        [](X3DNode &n, const std::string &s) {
          ChannelCountModeChoices ev;
          if (from_string(s, ev))
            dynamic_cast<WaveShaper &>(n)
                .X3DSoundProcessingNode::setChannelCountMode(ev);
        }

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const WaveShaper &>(n)
                       .X3DSoundProcessingNode::getChannelCountMode(),
                  &typeid(ChannelCountModeChoices)};
        },

        X3DVersion{4, 0}

        ,
        std::span<const char *const>(
            EnumTokens<ChannelCountModeChoices>::values)

    });

    t.push_back(FieldInfo{
        "channelInterpretation", X3DFieldType::SFEnum, AccessType::InputOutput,
        "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const WaveShaper &>(n)
                  .X3DSoundProcessingNode::getChannelInterpretation());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<WaveShaper &>(n)
              .X3DSoundProcessingNode::setChannelInterpretation(
                  std::any_cast<ChannelInterpretationChoices>(v));
        },

        [](const X3DNode &n) -> std::string {
          return to_string(
              dynamic_cast<const WaveShaper &>(n)
                  .X3DSoundProcessingNode::getChannelInterpretation());
        },

        [](X3DNode &n, const std::string &s) {
          ChannelInterpretationChoices ev;
          if (from_string(s, ev))
            dynamic_cast<WaveShaper &>(n)
                .X3DSoundProcessingNode::setChannelInterpretation(ev);
        }

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const WaveShaper &>(n)
                       .X3DSoundProcessingNode::getChannelInterpretation(),
                  &typeid(ChannelInterpretationChoices)};
        },

        X3DVersion{4, 0}

        ,
        std::span<const char *const>(
            EnumTokens<ChannelInterpretationChoices>::values)

    });

    t.push_back(FieldInfo{
        "children", X3DFieldType::MFNode, AccessType::InputOutput, "children",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const WaveShaper &>(n).getChildren());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<WaveShaper &>(n).setChildren(std::any_cast<MFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const WaveShaper &>(n).getChildren(),
                  &typeid(MFNode)};
        },

        X3DVersion{4, 0}

    });

    t.push_back(FieldInfo{
        "curve", X3DFieldType::MFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const WaveShaper &>(n).getCurve());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<WaveShaper &>(n).setCurve(std::any_cast<MFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const WaveShaper &>(n).getCurve(),
                  &typeid(MFFloat)};
        },

        X3DVersion{4, 0}

    });

    t.push_back(FieldInfo{
        "description", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const WaveShaper &>(n)
                              .X3DTimeDependentNode::getDescription());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<WaveShaper &>(n).X3DTimeDependentNode::setDescription(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const WaveShaper &>(n)
                       .X3DTimeDependentNode::getDescription(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}

    });

    t.push_back(FieldInfo{
        "elapsedTime", X3DFieldType::SFTime, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const WaveShaper &>(n)
                              .X3DTimeDependentNode::getElapsedTime());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<WaveShaper &>(n).X3DTimeDependentNode::emitElapsedTime(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const WaveShaper &>(n)
                       .X3DTimeDependentNode::getElapsedTime(),
                  &typeid(SFTime)};
        },

        X3DVersion{4, 0}

    });

    t.push_back(FieldInfo{
        "enabled", X3DFieldType::SFBool, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const WaveShaper &>(n)
                              .X3DSoundProcessingNode::getEnabled());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<WaveShaper &>(n).X3DSoundProcessingNode::setEnabled(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const WaveShaper &>(n)
                       .X3DSoundProcessingNode::getEnabled(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}

    });

    t.push_back(FieldInfo{
        "gain", X3DFieldType::SFFloat, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const WaveShaper &>(n)
                              .X3DSoundProcessingNode::getGain());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<WaveShaper &>(n).X3DSoundProcessingNode::setGain(
              std::any_cast<SFFloat>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const WaveShaper &>(n)
                       .X3DSoundProcessingNode::getGain(),
                  &typeid(SFFloat)};
        },

        X3DVersion{4, 0}

    });

    t.push_back(FieldInfo{
        "IS", X3DFieldType::SFNode, AccessType::InputOutput, "IS",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const WaveShaper &>(n).X3DNode::getIS());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<WaveShaper &>(n).X3DNode::setIS(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const WaveShaper &>(n).X3DNode::getIS(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}

    });

    t.push_back(FieldInfo{
        "isActive", X3DFieldType::SFBool, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const WaveShaper &>(n)
                              .X3DTimeDependentNode::getIsActive());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<WaveShaper &>(n).X3DTimeDependentNode::emitIsActive(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const WaveShaper &>(n)
                       .X3DTimeDependentNode::getIsActive(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}

    });

    t.push_back(FieldInfo{
        "isPaused", X3DFieldType::SFBool, AccessType::OutputOnly, "",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const WaveShaper &>(n)
                              .X3DTimeDependentNode::getIsPaused());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<WaveShaper &>(n).X3DTimeDependentNode::emitIsPaused(
              std::any_cast<SFBool>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const WaveShaper &>(n)
                       .X3DTimeDependentNode::getIsPaused(),
                  &typeid(SFBool)};
        },

        X3DVersion{4, 0}

    });

    t.push_back(FieldInfo{
        "metadata", X3DFieldType::SFNode, AccessType::InputOutput, "metadata",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const WaveShaper &>(n).X3DNode::getMetadata());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<WaveShaper &>(n).X3DNode::setMetadata(
              std::any_cast<SFNode>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const WaveShaper &>(n).X3DNode::getMetadata(),
                  &typeid(SFNode)};
        },

        X3DVersion{4, 0}

    });

    t.push_back(FieldInfo{
        "oversample", X3DFieldType::SFEnum, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const WaveShaper &>(n).getOversample());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<WaveShaper &>(n).setOversample(
              std::any_cast<WaveShaperOversampleChoices>(v));
        },

        [](const X3DNode &n) -> std::string {
          return to_string(dynamic_cast<const WaveShaper &>(n).getOversample());
        },

        [](X3DNode &n, const std::string &s) {
          WaveShaperOversampleChoices ev;
          if (from_string(s, ev))
            dynamic_cast<WaveShaper &>(n).setOversample(ev);
        }

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const WaveShaper &>(n).getOversample(),
                  &typeid(WaveShaperOversampleChoices)};
        },

        X3DVersion{4, 0}

        ,
        std::span<const char *const>(
            EnumTokens<WaveShaperOversampleChoices>::values)

    });

    t.push_back(FieldInfo{
        "pauseTime", X3DFieldType::SFTime, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const WaveShaper &>(n)
                              .X3DTimeDependentNode::getPauseTime());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<WaveShaper &>(n).X3DTimeDependentNode::setPauseTime(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const WaveShaper &>(n)
                       .X3DTimeDependentNode::getPauseTime(),
                  &typeid(SFTime)};
        },

        X3DVersion{4, 0}

    });

    t.push_back(FieldInfo{
        "resumeTime", X3DFieldType::SFTime, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const WaveShaper &>(n)
                              .X3DTimeDependentNode::getResumeTime());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<WaveShaper &>(n).X3DTimeDependentNode::setResumeTime(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const WaveShaper &>(n)
                       .X3DTimeDependentNode::getResumeTime(),
                  &typeid(SFTime)};
        },

        X3DVersion{4, 0}

    });

    t.push_back(FieldInfo{
        "startTime", X3DFieldType::SFTime, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const WaveShaper &>(n)
                              .X3DTimeDependentNode::getStartTime());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<WaveShaper &>(n).X3DTimeDependentNode::setStartTime(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const WaveShaper &>(n)
                       .X3DTimeDependentNode::getStartTime(),
                  &typeid(SFTime)};
        },

        X3DVersion{4, 0}

    });

    t.push_back(FieldInfo{
        "stopTime", X3DFieldType::SFTime, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const WaveShaper &>(n)
                              .X3DTimeDependentNode::getStopTime());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<WaveShaper &>(n).X3DTimeDependentNode::setStopTime(
              std::any_cast<SFTime>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const WaveShaper &>(n)
                       .X3DTimeDependentNode::getStopTime(),
                  &typeid(SFTime)};
        },

        X3DVersion{4, 0}

    });

    t.push_back(
        FieldInfo{"tailTime", X3DFieldType::SFTime, AccessType::InputOutput, "",

                  [](const X3DNode &n) -> std::any {
                    return std::any(dynamic_cast<const WaveShaper &>(n)
                                        .X3DSoundProcessingNode::getTailTime());
                  },

                  [](X3DNode &n, const std::any &v) {
                    dynamic_cast<WaveShaper &>(n)
                        .X3DSoundProcessingNode::setTailTimeUnchecked(
                            std::any_cast<SFTime>(v));
                  },

                  nullptr, nullptr

                  ,

                  [](const X3DNode &n) -> FieldView {
                    return {&dynamic_cast<const WaveShaper &>(n)
                                 .X3DSoundProcessingNode::getTailTime(),
                            &typeid(SFTime)};
                  },

                  X3DVersion{4, 0}

        });

    t.push_back(FieldInfo{
        "DEF", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const WaveShaper &>(n).X3DNode::getDEF());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<WaveShaper &>(n).X3DNode::setDEF(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const WaveShaper &>(n).X3DNode::getDEF(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}

    });

    t.push_back(FieldInfo{
        "USE", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const WaveShaper &>(n).X3DNode::getUSE());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<WaveShaper &>(n).X3DNode::setUSE(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const WaveShaper &>(n).X3DNode::getUSE(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}

    });

    t.push_back(FieldInfo{
        "class", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const WaveShaper &>(n).X3DNode::getClass_());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<WaveShaper &>(n).X3DNode::setClass_(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const WaveShaper &>(n).X3DNode::getClass_(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}

    });

    t.push_back(FieldInfo{
        "id", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(dynamic_cast<const WaveShaper &>(n).X3DNode::getId());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<WaveShaper &>(n).X3DNode::setId(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const WaveShaper &>(n).X3DNode::getId(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}

    });

    t.push_back(FieldInfo{
        "style", X3DFieldType::SFString, AccessType::InputOutput, "",

        [](const X3DNode &n) -> std::any {
          return std::any(
              dynamic_cast<const WaveShaper &>(n).X3DNode::getStyle());
        },

        [](X3DNode &n, const std::any &v) {
          dynamic_cast<WaveShaper &>(n).X3DNode::setStyle(
              std::any_cast<SFString>(v));
        },

        nullptr, nullptr

        ,

        [](const X3DNode &n) -> FieldView {
          return {&dynamic_cast<const WaveShaper &>(n).X3DNode::getStyle(),
                  &typeid(SFString)};
        },

        X3DVersion{4, 0}

    });

    return t;
  }();
  return table;
}

void WaveShaper::accept(NodeVisitor &visitor) const {
  if (!visitor.enter(*this)) {
    return;
  }
  visitor.leave(*this);
}

void WaveShaper::validateRanges(std::vector<RangeDiagnostic> &out) const {

  X3DSoundProcessingNode::checkRangesTailTime(
      X3DSoundProcessingNode::getTailTime(), nodeTypeName(), "", out);
}

namespace factory_detail {
std::shared_ptr<X3DNode> createWaveShaper() {
  return std::make_shared<WaveShaper>();
}
} // namespace factory_detail

} // namespace x3d::nodes
