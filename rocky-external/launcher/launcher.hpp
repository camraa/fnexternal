#pragma once

namespace launcher {

bool run(bool preview = false, const void* hooks = nullptr);
bool open_console();

namespace runtime_auth {
    bool start();
    bool permitted();
    void stop();
}

}
