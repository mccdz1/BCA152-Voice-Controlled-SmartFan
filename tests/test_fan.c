#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "fan.h"
#include "shadow.h"

static void test_levels(void)
{
    for (int p = 0; p <= 100; ++p) {
        unsigned expected = p == 0 ? 0 : p <= 33 ? 1 : p <= 66 ? 2 : 4;
        assert(fan_relay_mask(fan_level(p)) == expected);
    }
    assert(fan_relay_mask(42) == 0);
    assert(fan_level(50) == 66 && FAN_RELAY_NORMAL == 17);
}

static void test_buttons(void)
{
    const int speeds[] = { 33, 66, 100 };
    for (unsigned i = 0; i < 3; ++i) {
        fan_buttons_t b = {0};
        unsigned key = 2u << i;
        assert(fan_button(&b, key, 0) == -1);
        assert(fan_button(&b, 0, 4) == -1);
        assert(fan_button(&b, key, 9) == -1);
        assert(fan_button(&b, key, 38) == -1);
        assert(fan_button(&b, key, 39) == speeds[i]);
        assert(fan_button(&b, key, 500) == -1);
        assert(fan_button(&b, key | 1u, 501) == 0);
        assert(fan_button(&b, key, 503) == -1);
        assert(fan_button(&b, key, 900) == -1);
        assert(fan_button(&b, 0, 901) == -1);
        assert(fan_button(&b, 0, 931) == -1);
        assert(fan_button(&b, key, 932) == -1);
        assert(fan_button(&b, key, 962) == speeds[i]);
    }
    fan_buttons_t b = {0};
    assert(fan_button(&b, 6, 0) == -1);
    assert(fan_button(&b, 2, 80) == -1);
    assert(fan_button(&b, 2, 120) == -1);
    assert(fan_button(&b, 15, 121) == 0);
}

static void test_switching(void)
{
    fan_drive_t drive = {0};
    assert(fan_output(&drive, 0) == 0);
    fan_request(&drive, 100, 5);
    assert(fan_output(&drive, 254) == 0);
    assert(fan_output(&drive, 255) == 100);
    fan_request(&drive, 50, 260);
    assert(fan_output(&drive, 260) == 0);
    fan_request(&drive, 66, 450);  // Same physical setting must not restart the timer.
    assert(fan_output(&drive, 509) == 0);
    assert(fan_output(&drive, 510) == 66);
    fan_request(&drive, 33, 520);
    assert(fan_output(&drive, 520) == 0);
    fan_request(&drive, 0, 525);
    assert(!drive.waiting && fan_output(&drive, 900) == 0);
    fan_request(&drive, 33, UINT32_MAX - 49);
    assert(fan_output(&drive, 199) == 0);
    assert(fan_output(&drive, 200) == 33);
}

static void test_shadow(void)
{
    int level = -1;
    uint32_t version = 1;
    const char *bad[] = {
        "{", "null", "{}", "{\"version\":2}",
        "{\"version\":2,\"state\":{\"powerLevel\":33}}",
        "{\"version\":2,\"state\":{\"powerlevel\":\"33\"}}",
        "{\"version\":2,\"state\":{\"powerlevel\":-1}}",
        "{\"version\":2,\"state\":{\"powerlevel\":101}}",
        "{\"version\":2,\"state\":{\"powerlevel\":33.5}}",
        "{\"version\":2.5,\"state\":{\"powerlevel\":33}}",
        "{\"version\":2,\"state\":{\"powerlevel\":33}}x"
    };
    for (unsigned i = 0; i < sizeof bad / sizeof *bad; ++i) {
        assert(!shadow_delta(bad[i], strlen(bad[i]), &version, &level));
        assert(version == 1 && level == -1);
    }
    const char command[] = "{\"state\":{\"powerlevel\":66},\"version\":2}\n";
    assert(shadow_delta(command, strlen(command), &version, &level));
    assert(level == 66 && version == 2);
    assert(!shadow_delta(command, strlen(command), &version, &level));
    char payload[120];
    assert(shadow_report(payload, sizeof payload, level, false) > 0);
    assert(!strcmp(payload, "{\"state\":{\"reported\":{\"powerlevel\":66}}}"));
    assert(shadow_report(payload, sizeof payload, 0, true) > 0);
    assert(!strcmp(payload, "{\"state\":{\"desired\":{\"powerlevel\":0},\"reported\":{\"powerlevel\":0}}}"));
    assert(shadow_report(payload, 8, 100, true) == -1);
    assert(shadow_report(payload, sizeof payload, 50, true) == -1);
}

// Feed one simulated MQTT delta through the same parser and timers as the board.
static void simulate_board(const char *delta)
{
    fan_drive_t drive = {0};
    uint32_t version = 0;
    int percent;
    assert(shadow_delta(delta, strlen(delta), &version, &percent));
    fan_request(&drive, percent, 0);
    assert(fan_output(&drive, FAN_GAP_MS - 1) == 0);
    const int active = fan_output(&drive, FAN_GAP_MS);
    char reply[120];
    assert(shadow_report(reply, sizeof reply, active, percent != active) > 0);
    printf("{\"relay_mask\":%u,\"update\":%s}\n", fan_relay_mask(active), reply);
}

int main(int argc, char **argv)
{
    if (argc == 2) {
        simulate_board(argv[1]);
        return 0;
    }
    test_levels();
    test_buttons();
    test_switching();
    test_shadow();
    puts("Fan levels, buttons, relay switching and shadow messages passed.");
    return 0;
}
