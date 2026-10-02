# Control socket

`ControlServer` binds a configured UNIX path, polls nonblocking sockets and serves one newline terminated command per connection. It reads counters, histograms and flow data. Shutdown joins the thread before closing its listener and removes only the path it successfully bound.
