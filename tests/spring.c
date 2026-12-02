#include "nitrostack.h"
#include <SDL3/SDL_error.h>
#include <math.h>
#include <stddef.h>

#define CHECK(e) do { if (!(e)) return __LINE__; } while (0)
#define CHECK_ERROR(e) do { SDL_ClearError(); CHECK((e) == NS_ERROR && *SDL_GetError()); } while (0)

_Static_assert(sizeof(ns_spring) == 16, "spring size");
_Static_assert(offsetof(ns_spring, value) == 0, "spring value offset");
_Static_assert(offsetof(ns_spring, velocity) == 4, "spring velocity offset");
_Static_assert(offsetof(ns_spring, target) == 8, "spring target offset");
_Static_assert(offsetof(ns_spring, angular_frequency) == 12, "spring angular frequency offset");

static int same_state(const ns_spring *a, const ns_spring *b)
{
    return a->value == b->value && a->velocity == b->velocity &&
        a->target == b->target && a->angular_frequency == b->angular_frequency;
}

int test_spring(void)
{
    const float epsilon = 1.0f / 1024.0f;
    const float max_dt = 1.0f / 15.0f;
    const float tau = 0x1.921fb6p+2f;
    ns_spring spring;
    CHECK(NS_SPRING_DEFAULT_HZ == 12.0f);
    CHECK(ns_spring_init(&spring, 3.25f, NS_SPRING_DEFAULT_HZ) == NS_OK);
    CHECK(spring.value == 3.25f && spring.velocity == 0.0f && spring.target == 3.25f);
    CHECK(spring.angular_frequency == tau * 12.0f && ns_spring_at_rest(&spring) == 1);
    CHECK(ns_spring_retarget(&spring, -8.5f) == NS_OK);
    ns_spring_step(&spring, 0.01f);
    CHECK(ns_spring_snap(&spring, 7.0f) == NS_OK);
    CHECK(spring.value == 7.0f && spring.velocity == 0.0f && spring.target == 7.0f);
    CHECK(spring.angular_frequency == tau * 12.0f && ns_spring_at_rest(&spring) == 1);

    ns_spring ascending, descending;
    CHECK(ns_spring_init(&ascending, -4.0f, 3.0f) == NS_OK);
    CHECK(ns_spring_retarget(&ascending, 9.0f) == NS_OK);
    CHECK(ns_spring_init(&descending, 9.0f, 3.0f) == NS_OK);
    CHECK(ns_spring_retarget(&descending, -4.0f) == NS_OK);
    for (int i = 0; i < 120; ++i) {
        const float previous_ascending = ascending.value;
        const float previous_descending = descending.value;
        ns_spring_step(&ascending, 1.0f / 120.0f);
        CHECK(ascending.value >= previous_ascending && ascending.value <= ascending.target);
        ns_spring_step(&descending, 1.0f / 120.0f);
        CHECK(descending.value <= previous_descending && descending.value >= descending.target);
    }

    ns_spring whole;
    CHECK(ns_spring_init(&whole, -100.0f, 2.0f) == NS_OK);
    CHECK(ns_spring_retarget(&whole, 100.0f) == NS_OK);
    ns_spring partitioned = whole;
    ns_spring_step(&whole, 0.05f);
    for (int i = 0; i < 5; ++i) ns_spring_step(&partitioned, 0.01f);
    CHECK(SDL_fabsf(whole.value - whole.target) > epsilon);
    CHECK(SDL_fabsf(partitioned.velocity) > epsilon);
    CHECK(SDL_fabsf(whole.value - partitioned.value) <= 0.0001f);
    CHECK(SDL_fabsf(whole.velocity - partitioned.velocity) <= 0.001f);

    CHECK(ns_spring_init(&spring, 0.0f, 4.0f) == NS_OK);
    CHECK(ns_spring_retarget(&spring, 20.0f) == NS_OK);
    ns_spring_step(&spring, 0.025f);
    const ns_spring before_retarget = spring;
    CHECK(ns_spring_retarget(&spring, -10.0f) == NS_OK);
    CHECK(spring.value == before_retarget.value && spring.velocity == before_retarget.velocity);
    CHECK(spring.angular_frequency == before_retarget.angular_frequency && spring.target == -10.0f);

    CHECK(ns_spring_init(&spring, 0.0f, NS_SPRING_DEFAULT_HZ) == NS_OK);
    CHECK(ns_spring_retarget(&spring, 100.0f) == NS_OK);
    for (int i = 0; i < 1000; ++i) {
        ns_spring_step(&spring, 1.0f / 240.0f);
        if (ns_spring_at_rest(&spring)) break;
    }
    CHECK(ns_spring_at_rest(&spring) == 1);
    CHECK(spring.value == 100.0f && spring.velocity == 0.0f && spring.target == 100.0f);

    const float target = 10.0f;
    CHECK(ns_spring_init(&spring, target, NS_SPRING_DEFAULT_HZ) == NS_OK);
    ns_spring moving = spring;
    moving.value += epsilon / 2.0f;
    moving.velocity = epsilon * 2.0f;
    ns_spring_step(&moving, 0.0000001f);
    CHECK(!ns_spring_at_rest(&moving));

    ns_spring displaced = spring;
    displaced.value += epsilon * 2.0f;
    displaced.velocity = epsilon / 2.0f;
    ns_spring_step(&displaced, 0.0000001f);
    CHECK(!ns_spring_at_rest(&displaced));

    ns_spring near_rest = spring;
    near_rest.value += epsilon / 2.0f;
    near_rest.velocity = epsilon / 2.0f;
    ns_spring_step(&near_rest, 0.0000001f);
    CHECK(ns_spring_at_rest(&near_rest) == 1);
    CHECK(near_rest.value == target && near_rest.velocity == 0.0f);

    CHECK(ns_spring_init(&spring, 42.0f, NS_SPRING_DEFAULT_HZ) == NS_OK);
    const ns_spring settled = spring;
    ns_spring_step(&spring, max_dt);
    CHECK(same_state(&settled, &spring));

    ns_spring baseline;
    CHECK(ns_spring_init(&baseline, 0.0f, 6.0f) == NS_OK);
    CHECK(ns_spring_retarget(&baseline, 10.0f) == NS_OK);
    const float invalid_dts[] = {0.0f, -0.01f, NAN, INFINITY, -INFINITY};
    for (size_t i = 0; i < sizeof invalid_dts / sizeof *invalid_dts; ++i) {
        spring = baseline;
        ns_spring_step(&spring, invalid_dts[i]);
        CHECK(same_state(&baseline, &spring));
    }
    ns_spring capped = baseline;
    ns_spring_step(&capped, max_dt);
    ns_spring oversized = baseline;
    ns_spring_step(&oversized, max_dt * 100.0f);
    CHECK(same_state(&capped, &oversized));

    CHECK_ERROR(ns_spring_init(NULL, 0.0f, 6.0f));
    CHECK_ERROR(ns_spring_snap(NULL, 0.0f));
    CHECK_ERROR(ns_spring_retarget(NULL, 0.0f));
    CHECK(!ns_spring_at_rest(NULL));
    ns_spring_step(NULL, max_dt);

    spring = capped;
    const float nonfinite[] = {NAN, INFINITY, -INFINITY};
    for (size_t i = 0; i < sizeof nonfinite / sizeof *nonfinite; ++i) {
        CHECK_ERROR(ns_spring_init(&spring, nonfinite[i], 6.0f));
        CHECK(same_state(&capped, &spring));
        CHECK_ERROR(ns_spring_snap(&spring, nonfinite[i]));
        CHECK(same_state(&capped, &spring));
        CHECK_ERROR(ns_spring_retarget(&spring, nonfinite[i]));
        CHECK(same_state(&capped, &spring));
    }
    const float invalid_frequencies[] = {-1.0f, 0.0f, 60.01f, NAN, INFINITY, -INFINITY};
    for (size_t i = 0; i < sizeof invalid_frequencies / sizeof *invalid_frequencies; ++i) {
        CHECK_ERROR(ns_spring_init(&spring, 0.0f, invalid_frequencies[i]));
        CHECK(same_state(&capped, &spring));
    }
    CHECK(ns_spring_init(&spring, 0.0f, 60.0f) == NS_OK);
    CHECK(spring.angular_frequency == tau * 60.0f);
    return 0;
}
