#include "app/app.h"
#include "util/log.h"

#include <csignal>
#include <string>

static routelab::App* g_app = nullptr;

static void handle_signal(int) {
  if (g_app) g_app->RequestStop();
}

int main(int argc, char** argv) {
  routelab::Log::Init();
  routelab::Log::Info("event=boot msg=\"routelabd starting\"");

  std::string config_path = "routelab.json";
  if (argc >= 2) config_path = argv[1];

  routelab::App app;
  g_app = &app;

  std::signal(SIGINT, handle_signal);
  std::signal(SIGTERM, handle_signal);

  auto rc = app.Run(config_path);
  routelab::Log::Info("event=exit code=%d", rc);
  return rc;
}
