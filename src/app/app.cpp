#include "app/app.h"

#include "config/config.h"
#include "pipeline/pipeline.h"
#include "util/log.h"

namespace routelab {

int App::Run(const std::string& config_path) {
  Config cfg;
  if (!cfg.Load(config_path)) {
    Log::Error("event=config_load_failed path=\"%s\"", config_path.c_str());
    return 2;
  }

  Pipeline pipeline;
  if (!pipeline.Start(cfg, stop_)) {
    Log::Error("event=pipeline_start_failed");
    return 3;
  }

  Log::Info("event=running");
  pipeline.Join();
  Log::Info("event=stopped");
  return 0;
}

void App::RequestStop() { stop_.store(true, std::memory_order_relaxed); }

}  // namespace routelab
