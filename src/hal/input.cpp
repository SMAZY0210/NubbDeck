#include "input.h"
#include "pins.h"
#include "app_config.h"

// From the KiCad netlist. Each switch connects column -> switch -> diode -> row,
// so a row is driven low and a pressed switch pulls its column low.
//   Column:     0     1     2     3     4 (knob buttons)
static const int8_t MATRIX[4][5] = {
    {  0,  1,  2,  3, 100 },   // row 0: SW1  SW2  SW3  SW4  knob 1
    {  4,  5,  6, -1, 101 },   // row 1: SW5  SW6  SW7   -   knob 2
    {  7,  8,  9, 10, 102 },   // row 2: SW8  SW9  SW10 SW11 knob 3
    { 11, 12, 13, -1, 103 },   // row 3: SW12 SW13 SW14  -   knob 4
};

static const uint8_t DEBOUNCE_SCANS = 4;   // one row per ms, so 16 ms stable
static QueueHandle_t queue;

struct Debounced {
    bool state;
    uint8_t count;
};
static Debounced sw[4][5];
static uint32_t knobDownAt[4];
static bool knobHeld[4];

static void post(InputType type, uint8_t index, int8_t delta = 0) {
    InputEvent e{type, index, delta};
    xQueueSend(queue, &e, 0);
}

static void switchChanged(int id, bool down) {
    if (id < 100) {
        post(down ? INPUT_KEY_DOWN : INPUT_KEY_UP, id);
        return;
    }
    int k = id - 100;
    if (down) {
        knobDownAt[k] = millis();
        knobHeld[k] = false;
        post(INPUT_KNOB_DOWN, k);
    } else {
        if (!knobHeld[k]) post(INPUT_KNOB_PRESS, k);
        post(INPUT_KNOB_UP, k);
    }
}

static void scanRow(int r) {
    digitalWrite(ROW_PINS[r], LOW);
    delayMicroseconds(30);   // let the column pull-ups settle through the diode
    for (int c = 0; c < 5; c++) {
        int id = MATRIX[r][c];
        if (id < 0) continue;
        bool now = digitalRead(COL_PINS[c]) == LOW;
        Debounced &d = sw[r][c];
        if (now == d.state) {
            d.count = 0;
        } else if (++d.count >= DEBOUNCE_SCANS) {
            d.state = now;
            d.count = 0;
            switchChanged(id, now);
        }
    }
    digitalWrite(ROW_PINS[r], HIGH);
}

// Quadrature decoder: index is (previous AB << 2) | current AB. Invalid jumps count 0.
static const int8_t QUAD[16] = {0, -1, 1, 0, 1, 0, 0, -1, -1, 0, 0, 1, 0, 1, -1, 0};
static uint8_t encState[4];
static int8_t encSteps[4];

static void scanEncoders() {
    for (int k = 0; k < 4; k++) {
        uint8_t ab = (digitalRead(ENC_A[k]) << 1) | digitalRead(ENC_B[k]);
        encSteps[k] += QUAD[(encState[k] << 2) | ab];
        encState[k] = ab;
        // EC11 parts rest with both contacts open, so only count a detent there
        if (ab == 3) {
            if (encSteps[k] >= ENC_STEPS_PER_DETENT / 2) post(INPUT_KNOB_TURN, k, ENC_DIRECTION);
            else if (encSteps[k] <= -ENC_STEPS_PER_DETENT / 2) post(INPUT_KNOB_TURN, k, -ENC_DIRECTION);
            encSteps[k] = 0;
        }
    }
}

static void inputTask(void *) {
    int row = 0;
    for (;;) {
        scanEncoders();
        scanRow(row);
        row = (row + 1) % 4;
        for (int k = 0; k < 4; k++) {
            if (sw[k][4].state && !knobHeld[k] && millis() - knobDownAt[k] >= KNOB_HOLD_MS) {
                knobHeld[k] = true;
                post(INPUT_KNOB_HOLD, k);
            }
        }
        vTaskDelay(1);
    }
}

void inputBegin() {
    queue = xQueueCreate(32, sizeof(InputEvent));
    for (int r = 0; r < 4; r++) {
        pinMode(ROW_PINS[r], OUTPUT);
        digitalWrite(ROW_PINS[r], HIGH);
    }
    for (int c = 0; c < 5; c++) pinMode(COL_PINS[c], INPUT_PULLUP);
    for (int k = 0; k < 4; k++) {
        pinMode(ENC_A[k], INPUT);   // 10k pull-ups and 10 nF on the PCB
        pinMode(ENC_B[k], INPUT);
        encState[k] = (digitalRead(ENC_A[k]) << 1) | digitalRead(ENC_B[k]);
    }
    // Core 0, away from the UI, so a long screen redraw can't make it miss knob steps
    xTaskCreatePinnedToCore(inputTask, "input", 3072, nullptr, 3, nullptr, 0);
}

bool inputPoll(InputEvent &e) { return xQueueReceive(queue, &e, 0) == pdTRUE; }

void inputInject(const InputEvent &e) { xQueueSend(queue, &e, 0); }
