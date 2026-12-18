// Minimal PCA9685 16-channel PWM driver for the Wokwi simulator, just enough
// for the Adafruit PWM Servo Driver library to move servos.
// shortcut: only supports pulses that start at count 0 (what writeMicroseconds
// and setPWM(ch, 0, x) send) and ignores output-mode bits; extend if needed.

#include "wokwi-api.h"
#include <stdint.h>
#include <stdlib.h>

#define MODE1 0x00
#define LED0_ON_L 0x06
#define ALL_LED_ON_L 0xFA
#define PRESCALE 0xFE
#define MODE1_SLEEP 0x10
// Adafruit's examples assume real boards run near 27 MHz; using the same here
// means a commanded 1500 us pulse comes out as 1500 us in the simulator.
#define OSC_HZ 27000000ULL

typedef struct chip chip_t;

typedef struct {
  chip_t *chip;
  int ch;
  pin_t pin;
  timer_t off_timer;
} channel_t;

struct chip {
  uint8_t regs[256];
  uint8_t ptr;
  bool got_ptr;
  timer_t period_timer;
  channel_t chans[16];
};

static uint64_t tick_ns(chip_t *c) {
  return (uint64_t)(c->regs[PRESCALE] + 1) * 1000000000ULL / OSC_HZ;
}

static void on_off_timer(void *user_data) {
  channel_t *ch = user_data;
  pin_write(ch->pin, LOW);
}

// Called once per PWM period (about 20 ms at 50 Hz): start every channel's pulse.
static void on_period(void *user_data) {
  chip_t *c = user_data;
  bool asleep = c->regs[MODE1] & MODE1_SLEEP;
  for (int i = 0; i < 16; i++) {
    channel_t *ch = &c->chans[i];
    uint8_t *r = &c->regs[LED0_ON_L + 4 * i];
    bool full_on = r[1] & 0x10;
    bool full_off = r[3] & 0x10;
    uint32_t off = ((r[3] & 0x0F) << 8) | r[2];
    if (asleep || full_off || (!full_on && off == 0)) {
      pin_write(ch->pin, LOW);
    } else if (full_on) {
      pin_write(ch->pin, HIGH);
    } else {
      pin_write(ch->pin, HIGH);
      timer_start_ns(ch->off_timer, off * tick_ns(c), false);
    }
  }
}

static void restart_period(chip_t *c) {
  timer_start_ns(c->period_timer, 4096 * tick_ns(c), true);
}

static bool on_connect(void *user_data, uint32_t address, bool read) {
  chip_t *c = user_data;
  if (!read) c->got_ptr = false;
  return true;
}

static uint8_t on_read(void *user_data) {
  chip_t *c = user_data;
  return c->regs[c->ptr++];
}

static bool on_write(void *user_data, uint8_t data) {
  chip_t *c = user_data;
  if (!c->got_ptr) {
    c->ptr = data;  // first byte of a write selects the register
    c->got_ptr = true;
    return true;
  }
  uint8_t reg = c->ptr++;  // always auto-increment, as the Adafruit library enables it
  c->regs[reg] = data;
  if (reg >= ALL_LED_ON_L && reg < ALL_LED_ON_L + 4) {
    for (int i = 0; i < 16; i++) c->regs[LED0_ON_L + 4 * i + (reg - ALL_LED_ON_L)] = data;
  }
  if (reg == PRESCALE) restart_period(c);
  return true;
}

void chip_init(void) {
  chip_t *c = calloc(1, sizeof(chip_t));
  c->regs[MODE1] = MODE1_SLEEP;  // power-on state, as on the real chip
  c->regs[PRESCALE] = 0x1E;      // power-on default, about 200 Hz
  for (int i = 0; i < 16; i++) {
    c->regs[LED0_ON_L + 4 * i + 3] = 0x10;  // all outputs start fully off
  }
  for (int i = 0; i < 16; i++) {
    char name[8] = "PWM";
    if (i < 10) { name[3] = '0' + i; name[4] = 0; }
    else { name[3] = '1'; name[4] = '0' + i - 10; name[5] = 0; }
    channel_t *ch = &c->chans[i];
    ch->chip = c;
    ch->ch = i;
    ch->pin = pin_init(name, OUTPUT_LOW);
    const timer_config_t tcfg = { .callback = on_off_timer, .user_data = ch };
    ch->off_timer = timer_init(&tcfg);
  }
  const timer_config_t pcfg = { .callback = on_period, .user_data = c };
  c->period_timer = timer_init(&pcfg);
  restart_period(c);

  const i2c_config_t i2c = {
    .address = 0x40,
    .scl = pin_init("SCL", INPUT_PULLUP),
    .sda = pin_init("SDA", INPUT_PULLUP),
    .connect = on_connect,
    .read = on_read,
    .write = on_write,
    .user_data = c,
  };
  i2c_init(&i2c);
}
