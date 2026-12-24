// Host test for which character select slots a recording's fighters go in
// (src/css_slots.inc, which lab_css.c and practice.c include): the human's at
// their port, the CPU's at the CPU's port. Runs on the PC:
//
//     tests/run_host_tests.sh

#include <stdio.h>

#include "../src/css_slots.inc"

static int failures = 0;

#define CHECK(cond, ...) do { \
    if (!(cond)) { failures++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } \
} while (0)

static int slots(int hmn_port, int cpu_port)
{
    int h = -1, c = -1;
    CssSlots_Pick(hmn_port, cpu_port, &h, &c);
    return h * 10 + c;
}

int main(void)
{
    // the human on port 1: slots 0 and 1, as every write was before
    CHECK(slots(0, 1) == 1, "P1 human: %d", slots(0, 1));
    // the human on port 4 with the CPU on port 1 (the tester's 12/24 case:
    // the moment's human went into the CPU's slot and the human kept their pick)
    CHECK(slots(3, 0) == 30, "P4 human, CPU P1: %d", slots(3, 0));
    CHECK(slots(1, 0) == 10, "P2 human, CPU P1: %d", slots(1, 0));
    CHECK(slots(2, 3) == 23, "P3 human, CPU P4: %d", slots(2, 3));
    // a port the select doesn't say: the first one, and the first other for the CPU
    CHECK(slots(-1, 1) == 1, "no human port: %d", slots(-1, 1));
    CHECK(slots(3, 3) == 30, "CPU on the human's port: %d", slots(3, 3));
    CHECK(slots(0, 9) == 1, "CPU port out of range: %d", slots(0, 9));
    if (failures)
        return 1;
    printf("css_slots_test: all passed\n");
    return 0;
}
