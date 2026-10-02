#include "app/app.h"
#include "util/log.h"

#include <csignal>
#include <string>

/** Signal handler's borrowed application instance; set before handlers install. */
static routelab::App* g_app = nullptr;

/** Request cancellation without doing resource cleanup inside a signal handler. */
static void handle_signal(int) {
  if (g_app) g_app->RequestStop();
}

/** Launch one configured daemon and map startup failures to process exit codes. */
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
