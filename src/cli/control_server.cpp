#include "cli/control_server.h"
#include "net/flow.h"
#include "util/log.h"
#include <algorithm>
#include <sstream>
#if defined(ROUTELAB_LINUX)
#include <arpa/inet.h>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#endif

namespace routelab {
ControlServer::ControlServer(const std::string& path, const Config& cfg, const Policy& policy,
                            const Telemetry& tel, const FlowTable& flows, std::atomic<bool>& stop)
  : sock_path_(path), cfg_(cfg), policy_(policy), tel_(tel), flows_(flows), stop_(stop) {}
ControlServer::~ControlServer() { Stop(); }

bool ControlServer::Start() {
#if !defined(ROUTELAB_LINUX)
  return false;
#else
  if (sock_path_.empty() || sock_path_.size() >= sizeof(sockaddr_un::sun_path)) return false;
  listen_fd_ = ::socket(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
  if (listen_fd_ < 0) return false;
  sockaddr_un address{};
  address.sun_family = AF_UNIX;
  std::memcpy(address.sun_path, sock_path_.c_str(), sock_path_.size() + 1);
  if (::bind(listen_fd_, reinterpret_cast<sockaddr*>(&address), sizeof(address)) != 0) {
    Log::Error("event=control_bind_failed path=\"%s\" err=\"%s\"", sock_path_.c_str(), std::strerror(errno));
    ::close(listen_fd_); listen_fd_ = -1;
    return false;
  }
  bound_ = true;
  if (::listen(listen_fd_, 8) != 0) { Stop(); return false; }
  try { th_ = std::thread([this] { ThreadMain(); }); }
  catch (...) { Stop(); return false; }
  return true;
#endif
}

void ControlServer::Stop() {
  stopping_.store(true);
  if (th_.joinable()) th_.join();
#if defined(ROUTELAB_LINUX)
  if (listen_fd_ >= 0) { ::close(listen_fd_); listen_fd_ = -1; }
  if (bound_) { ::unlink(sock_path_.c_str()); bound_ = false; }
#endif
}

std::string ControlServer::HandleCommand(const std::string& line) {
  std::istringstream input(line);
  std::string command;
  input >> command;
  std::ostringstream out;
  if (command == "help" || command.empty()) return "commands: help stats drops hist flows routes quit\n";
  if (command == "stats") {
    out << "rx_packets=" << tel_.rx_packets << " rx_bytes=" << tel_.rx_bytes << '\n'
        << "tx_packets=" << tel_.tx_packets << " tx_bytes=" << tel_.tx_bytes << '\n'
        << "queue_current=" << tel_.queue_current << " queue_high_water=" << tel_.queue_high_water << '\n'
        << "read_error=" << tel_.read_error << " write_error=" << tel_.write_error << '\n'
        << "icmp_generated=" << tel_.icmp_generated << " icmp_suppressed=" << tel_.icmp_suppressed << '\n';
    out << "flow_table_overflow=" << flows_.Overflow() << '\n';
    return out.str();
  }
  if (command == "drops") {
    out << "drop_parse_error=" << tel_.drop_parse_error << " drop_options=" << tel_.drop_options
        << " drop_fragment=" << tel_.drop_fragment << '\n'
        << "drop_filter=" << tel_.drop_filter << " drop_no_route=" << tel_.drop_no_route
        << " drop_ttl=" << tel_.drop_ttl << " drop_mtu=" << tel_.drop_mtu << '\n'
        << "drop_queue=" << tel_.drop_queue << " drop_shutdown=" << tel_.drop_shutdown
        << " drop_tx_error=" << tel_.drop_tx_error << '\n';
    return out.str();
  }
  if (command == "hist") {
    out << "queue_residence_ns " << tel_.h_queue_ns.Summary() << '\n'
        << "ingress_to_egress_ns " << tel_.h_processing_ns.Summary() << '\n';
    return out.str();
  }
  if (command == "flows") {
    size_t count = 10;
    if (input >> count) count = std::min<size_t>(count, 100);
    for (const auto& [key, stats] : flows_.TopNByBytes(count))
      out << IpToString(key.src_ip) << ':' << ntohs(key.src_port) << " -> "
          << IpToString(key.dst_ip) << ':' << ntohs(key.dst_port)
          << " proto=" << static_cast<unsigned>(key.proto) << " packets=" << stats.packets
          << " bytes=" << stats.bytes << '\n';
    return out.str();
  }
  if (command == "routes") {
    for (const auto& route : cfg_.routes)
      out << route.dst_cidr << " -> " << route.out_tun << '\n';
    return out.str();
  }
  if (command == "quit") return "bye\n";
  return "err=unknown_command\n";
}

void ControlServer::ThreadMain() {
#if defined(ROUTELAB_LINUX)
  while (!stop_.load() && !stopping_.load()) {
    pollfd listener{listen_fd_, POLLIN, 0};
    if (::poll(&listener, 1, 50) <= 0) continue;
    int client = ::accept4(listen_fd_, nullptr, nullptr, SOCK_NONBLOCK | SOCK_CLOEXEC);
    if (client < 0) continue;
    std::string buffer;
    while (!stop_.load() && !stopping_.load() && buffer.size() < 4096) {
      pollfd reader{client, POLLIN, 0};
      if (::poll(&reader, 1, 50) <= 0) continue;
      char chunk[512];
      const int n = static_cast<int>(::read(client, chunk, sizeof(chunk)));
      if (n <= 0) break;
      buffer.append(chunk, static_cast<size_t>(n));
      const auto newline = buffer.find('\n');
      if (newline != std::string::npos) {
        const auto reply = HandleCommand(buffer.substr(0, newline));
        (void)::send(client, reply.data(), reply.size(), MSG_NOSIGNAL);
        break;
      }
    }
    ::close(client);
  }
#endif
}
}  // namespace routelab
