#include "cli/control_server.h"

#include "net/flow.h"
#include "util/log.h"

#if defined(ROUTELAB_LINUX)
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>
#endif

#include <sstream>

namespace routelab {

ControlServer::ControlServer(const std::string& sock_path, const Config& cfg, const Policy& policy,
                             const Telemetry& tel, const FlowTable& flows, std::atomic<bool>& stop_flag)
    : sock_path_(sock_path), cfg_(cfg), policy_(policy), tel_(tel), flows_(flows), stop_(stop_flag) {}

ControlServer::~ControlServer() { Stop(); }

bool ControlServer::Start() {
#if !defined(ROUTELAB_LINUX)
  Log::Warn("event=control_disabled msg=\"not supported on this platform\"");
  return true;
#else
  th_ = std::thread([this] { ThreadMain(); });
  return true;
#endif
}

void ControlServer::Stop() {
#if defined(ROUTELAB_LINUX)
  if (listen_fd_ >= 0) {
    ::close(listen_fd_);
    listen_fd_ = -1;
  }
#endif
  if (th_.joinable()) th_.join();
}

std::string ControlServer::HandleCommand(const std::string& line) {
  std::istringstream iss(line);
  std::string cmd;
  iss >> cmd;
  if (cmd == "help" || cmd.empty()) {
    return "commands: help stats drops hist flows routes quit\n";
  }
  if (cmd == "stats") {
    std::ostringstream ss;
    ss << "rx_packets=" << tel_.rx_packets.load() << " rx_bytes=" << tel_.rx_bytes.load() << "\n";
    ss << "tx_packets=" << tel_.tx_packets.load() << " tx_bytes=" << tel_.tx_bytes.load() << "\n";
    return ss.str();
  }
  if (cmd == "drops") {
    std::ostringstream ss;
    ss << "drop_parse_error=" << tel_.drop_parse_error.load() << "\n";
    ss << "drop_filter=" << tel_.drop_filter.load() << "\n";
    ss << "drop_no_route=" << tel_.drop_no_route.load() << "\n";
    ss << "drop_tx_error=" << tel_.drop_tx_error.load() << "\n";
    return ss.str();
  }
  if (cmd == "hist") {
    std::ostringstream ss;
    ss << "parse_ns " << tel_.h_parse_ns.Summary() << "\n";
    ss << "policy_ns " << tel_.h_policy_ns.Summary() << "\n";
    ss << "tx_ns " << tel_.h_tx_ns.Summary() << "\n";
    ss << "e2e_ns " << tel_.h_e2e_ns.Summary() << "\n";
    return ss.str();
  }
  if (cmd == "flows") {
    size_t n = 10;
    if (iss.good()) iss >> n;
    auto top = flows_.TopNByBytes(n);
    std::ostringstream ss;
    for (const auto& [k, st] : top) {
      ss << "proto=" << static_cast<unsigned>(k.proto) << " "
         << IpToString(k.src_ip) << ":" << ntohs(k.src_port) << " -> " << IpToString(k.dst_ip) << ":"
         << ntohs(k.dst_port) << " bytes=" << st.bytes << " packets=" << st.packets << "\n";
    }
    return ss.str();
  }
  if (cmd == "routes") {
    // We don't expose internal policy tables yet; just print configured route stanzas.
    std::ostringstream ss;
    for (const auto& r : cfg_.routes) {
      ss << "dst_cidr=" << r.dst_cidr << " out_tun=" << r.out_tun << "\n";
    }
    return ss.str();
  }
  if (cmd == "quit") {
    return "bye\n";
  }
  return "err=unknown_command\n";
}

void ControlServer::ThreadMain() {
#if !defined(ROUTELAB_LINUX)
  return;
#else
  if (sock_path_.empty()) return;

  // Remove previous socket.
  ::unlink(sock_path_.c_str());

  listen_fd_ = ::socket(AF_UNIX, SOCK_STREAM, 0);
  if (listen_fd_ < 0) {
    Log::Warn("event=control_socket_failed err=\"%s\"", std::strerror(errno));
    return;
  }

  sockaddr_un addr;
  std::memset(&addr, 0, sizeof(addr));
  addr.sun_family = AF_UNIX;
  std::snprintf(addr.sun_path, sizeof(addr.sun_path), "%s", sock_path_.c_str());

  if (::bind(listen_fd_, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) {
    Log::Warn("event=control_bind_failed path=\"%s\" err=\"%s\"", sock_path_.c_str(), std::strerror(errno));
    ::close(listen_fd_);
    listen_fd_ = -1;
    return;
  }
  if (::listen(listen_fd_, 8) < 0) {
    Log::Warn("event=control_listen_failed err=\"%s\"", std::strerror(errno));
    ::close(listen_fd_);
    listen_fd_ = -1;
    return;
  }

  Log::Info("event=control_listening path=\"%s\"", sock_path_.c_str());

  while (!stop_.load(std::memory_order_relaxed)) {
    int cfd = ::accept(listen_fd_, nullptr, nullptr);
    if (cfd < 0) {
      if (errno == EINTR) continue;
      // If Stop() closed listen_fd_, accept will error; exit thread.
      break;
    }

    const char* banner = "routelabctl: type 'help'\n";
    ::write(cfd, banner, std::strlen(banner));

    std::string buf;
    buf.reserve(1024);
    char tmp[256];
    while (true) {
      int n = static_cast<int>(::read(cfd, tmp, sizeof(tmp)));
      if (n <= 0) break;
      buf.append(tmp, tmp + n);
      size_t pos = 0;
      while (true) {
        auto nl = buf.find('\n', pos);
        if (nl == std::string::npos) {
          buf.erase(0, pos);
          break;
        }
        std::string line = buf.substr(pos, nl - pos);
        pos = nl + 1;
        auto out = HandleCommand(line);
        ::write(cfd, out.data(), out.size());
        if (line == "quit") {
          ::close(cfd);
          cfd = -1;
          break;
        }
      }
      if (cfd < 0) break;
    }
    if (cfd >= 0) ::close(cfd);
  }
#endif
}

}  // namespace routelab
