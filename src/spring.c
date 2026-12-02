#include "nitrostack.h"
#include <SDL3/SDL_error.h>
#include <math.h>

ns_status ns_spring_init(ns_spring *spring, float initial, float frequency_hz)
{
    if (!spring || !isfinite(initial) || !isfinite(frequency_hz) ||
        frequency_hz <= 0.0f || frequency_hz > 60.0f) {
        SDL_SetError("Expected a spring, finite initial value and frequency in (0, 60] Hz");
        return NS_ERROR;
    }
    *spring = (ns_spring){initial, 0.0f, initial, 2.0f * SDL_PI_F * frequency_hz};
    return NS_OK;
}

ns_status ns_spring_snap(ns_spring *spring, float value)
{
    if (!spring || !isfinite(value)) {
        SDL_SetError("Expected a spring and finite snap value");
        return NS_ERROR;
    }
    spring->value = spring->target = value;
    spring->velocity = 0.0f;
    return NS_OK;
}

ns_status ns_spring_retarget(ns_spring *spring, float target)
{
    if (!spring || !isfinite(target)) {
        SDL_SetError("Expected a spring and finite target");
        return NS_ERROR;
    }
    spring->target = target;
    return NS_OK;
}

uint32_t ns_spring_at_rest(const ns_spring *spring)
{
    return spring && spring->value == spring->target && spring->velocity == 0.0f;
}

void ns_spring_step(ns_spring *spring, float dt_seconds)
{
    if (!spring || ns_spring_at_rest(spring) || !isfinite(dt_seconds) || dt_seconds <= 0.0f)
        return;

    const float max_dt = 1.0f / 15.0f;
    const float dt = dt_seconds < max_dt ? dt_seconds : max_dt;
    const float w = spring->angular_frequency;
    const float displacement = spring->value - spring->target;
    const float junction = spring->velocity + w * displacement;
    const float decay = SDL_expf(-w * dt);
    spring->value = spring->target + (displacement + junction * dt) * decay;
    spring->velocity = (spring->velocity - w * junction * dt) * decay;

    const float epsilon = 1.0f / 1024.0f;
    if (SDL_fabsf(spring->value - spring->target) <= epsilon &&
        SDL_fabsf(spring->velocity) <= epsilon) {
        spring->value = spring->target;
        spring->velocity = 0.0f;
    }
}
