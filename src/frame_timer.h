// Watches how long frames take. It names the part that held up a slow frame in the log, and it lowers the sharpness of the
// scene when the graphics card cannot keep up, for example on a 4K or ultra-wide screen.
#pragma once
#include "gpu.h"

#include <algorithm>
#include <array>
#include <vector>

class FrameTimer {
public:
    double slow = 0.045; // Seconds. A frame that takes longer is seen as a stutter.

    ~FrameTimer() { if (queries[0]) glDeleteQueries(int(queries.size()), queries.data()); }

    void begin() { began = last = GetTime(); parts.clear(); }
    // Says what the time since the last mark was spent on.
    void mark(const char* name) { const double now = GetTime(); parts.push_back({name, now - last}); last = now; }
    void end() {
        const double whole = last - began;
        if (whole < slow) return;
        ++slowFrames;
        std::string text;
        for (const Part& p : parts) if (p.seconds > slow * 0.1) text += TextFormat(" %s %.0f", p.name, p.seconds * 1000);
        TraceLog(LOG_INFO, "FRAME: %.0f ms:%s", whole * 1000, text.c_str());
    }

    // Around everything that is drawn. The answer comes some frames later, so that nothing has to wait for it.
    void beginGpu() {
        if (!queries[0]) glGenQueries(int(queries.size()), queries.data());
        measuring = asked - answered < queries.size();
        if (measuring) glBeginQuery(GL_TIME_ELAPSED, queries[asked % queries.size()]);
    }
    void endGpu() { if (measuring) { glEndQuery(GL_TIME_ELAPSED); ++asked; } }
    // Milliseconds that the graphics card needed for a frame. Returns false if there is no new answer.
    bool gpuTime(float& ms) {
        if (answered == asked) return false;
        const unsigned query = queries[answered % queries.size()];
        GLint ready = 0;
        glGetQueryObjectiv(query, GL_QUERY_RESULT_AVAILABLE, &ready);
        if (!ready) return false;
        GLuint64 nanoseconds = 0;
        glGetQueryObjectui64v(query, GL_QUERY_RESULT, &nanoseconds);
        ++answered;
        ms = float(double(nanoseconds) / 1e6);
        return true;
    }
    int slowFrames = 0;

private:
    struct Part { const char* name; double seconds; };
    std::vector<Part> parts;
    double began = 0, last = 0;
    std::array<unsigned, 5> queries{};
    size_t asked = 0, answered = 0;
    bool measuring = false;
};

// Chooses how many pixels the scene is drawn with. The instruments are always sharp.
class Sharpness {
public:
    static constexpr float STEPS[] = {1, 0.85f, 0.72f, 0.60f, 0.50f}; // Share of the width and height of the window.
    static constexpr float TOO_SLOW = 17.5f, EASY = 12.5f; // Milliseconds for a frame. 60 frames per second leave 16.7.

    float scale() const { return STEPS[step]; }
    // Call with every new measurement. Returns true if the scale has changed.
    bool update(float ms, double now) {
        // Slow for a while, or far too slow. A single slow frame does not count.
        average += (std::min(ms, 3 * TOO_SLOW) - average) * 0.06f;
        if (now - changed < 0.8) { average = ms; return false; } // Old measurements may still arrive.
        if (average > TOO_SLOW && step < LAST) {
            if (now - raised < 12) patience = std::min(patience * 3, 300.0); // Sharper was too much: wait longer next time.
            step = std::min(step + (average > 2 * TOO_SLOW ? 2 : 1), LAST);
        } else if (step > 0 && average * std::pow(STEPS[step - 1] / STEPS[step], 2.0f) < EASY && now - changed > patience) {
            --step;
            raised = now;
        } else return false;
        changed = now;
        TraceLog(LOG_INFO, "FRAME: the graphics card needs %.1f ms, so the scene is drawn at %.0f%% of the window", average, scale() * 100);
        return true;
    }

private:
    static constexpr int LAST = 4;
    int step = 0;
    float average = 8;
    double changed = -100, raised = -100, patience = 5;
};
