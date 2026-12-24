#include "c_api_internal.hpp"

#include "DisSystem.hpp"
#ifdef X3D_HAVE_DIS_UDP
#include "UdpDisNetwork.hpp"
#endif

using namespace x3d::c_api;

namespace x3d::c_api {

#ifdef X3D_HAVE_DIS_UDP
namespace {

/// UDP to the endpoints the host lets through.
class AskedNetwork : public runtime::dis::Network {
public:
  AskedNetwork(x3d_dis_handler handler, void *user) : handler_(handler), user_(user) {}
  std::shared_ptr<runtime::dis::Channel> open(const runtime::dis::Endpoint &endpoint) override {
    x3d_dis_request request{};
    request.address = endpoint.address.c_str();
    request.port = endpoint.port;
    request.relay_address = endpoint.multicastRelayHost.c_str();
    request.relay_port = endpoint.multicastRelayPort;
    return handler_(user_, &request, sizeof request) ? udp_->open(endpoint) : nullptr;
  }

private:
  x3d_dis_handler handler_;
  void *user_;
  std::shared_ptr<runtime::dis::Network> udp_ = runtime::io::dis::makeUdpDisNetwork();
};

} // namespace
#endif

void configureDis(sdk::SessionOptions &options, const x3d_session_options &opts) {
  if (!opts.dis_handler) return;
#ifdef X3D_HAVE_DIS_UDP
  options.disNetwork = std::make_shared<AskedNetwork>(opts.dis_handler, opts.dis_user);
#else
  (void)options;
  throw Error{X3D_ERR_UNSUPPORTED, "this library was built without DIS"};
#endif
}

} // namespace x3d::c_api

extern "C" {

x3d_status x3d_session_dis_reopen(x3d_session *pointer) {
  return sessionBoundary(pointer, [&] {
    auto &session = checkedSession(pointer);
    SessionOperation operation(session);
    if (auto dis = session.runtime->context().findSystem<runtime::DisSystem>())
      dis->setNetwork(dis->network());
    operation.complete();
  });
}

} // extern "C"
