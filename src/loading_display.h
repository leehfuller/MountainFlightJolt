#pragma once
#include <atomic>
#include <functional>
#include <thread>

class LoadingDisplay {
    std::jthread worker;
    std::atomic<bool> finished{true};

public:
    struct MeshData {
        const float *vertices, *normals, *uv;
        const unsigned char *colors;
        unsigned count;
    };
    struct Assets {
        MeshData hull, flames;
        const void *plates;
        unsigned plateWidth, plateHeight;
        const void *stars;
        unsigned count;
    };
    struct Frame {
        float matrix[16], offset[3], time, width, height, progress, opacity;
    };
    bool running() const { return worker.joinable() && !finished.load(); }
    ~LoadingDisplay() { stop(); }
    void stop();
    using Update = std::function<Frame(float, int, int)>;
    bool start(void *parent, const Assets &assets, const Update &update);
};
