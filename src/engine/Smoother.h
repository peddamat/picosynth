#pragma once

namespace monad {

// One-pole smoothing, stepped once per control block (16 samples, 3 kHz).
// With the default coefficient a knob jump settles in about 10 ms.
class Smoother {
public:
    void Reset(float value) { target_ = value_ = value; }
    void Set(float target) { target_ = target; }
    void Snap() { value_ = target_; }  // for use while silent
    float Target() const { return target_; }
    float Step(float coefficient = 0.12f) {
        value_ += (target_ - value_) * coefficient;
        return value_;
    }

private:
    float target_ = 0.0f, value_ = 0.0f;
};

}  // namespace monad
