#include "features/hearing.h"

#include <utility>

namespace soundhud {

namespace {

class RealEar : public Ear {
public:
    RealEar(const audio::CaptureSource& source, double seconds, std::function<void()> changed) : capture_(source, seconds, std::move(changed)) {}
    const audio::CaptureState& State() const override { return capture_.State(); }
    std::shared_ptr<const audio::Ring> Sound() const override { return capture_.Sound(); }

private:
    audio::Capture capture_;
};

}  // namespace

Hearing Hearing::Real(double seconds) {
    return {[seconds](const audio::CaptureSource& source, std::function<void()> changed) -> std::unique_ptr<Ear> {
                return std::make_unique<RealEar>(source, seconds, std::move(changed));
            },
            audio::Now};
}

}  // namespace soundhud
