#pragma once

class core_class {
public:
    void start();
    void cleanup();

private:
    void initialize();
};

inline core_class core;
