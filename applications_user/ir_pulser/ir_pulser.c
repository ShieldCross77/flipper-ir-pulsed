#include <furi.h>
#include <furi_hal.h>
#include <gui/gui.h>
#include <input/input.h>
#include <storage/storage.h>
#include <string.h>
#include <stdio.h>
#include <stdint.h>

#define IR_GPIO_PIN GpioPinIrTx
#define CONFIG_PATH "/ext/ir_pulse.cfg"

typedef struct {
    uint16_t on_time;
    uint16_t off_time;
    bool running;
    FuriMutex* mutex;
} AppState;

static void save_settings(uint16_t on_time, uint16_t off_time) {
    Storage* storage = furi_record_open("storage");
    File* file = storage_file_open(storage, CONFIG_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS);
    if(file) {
        char buffer[64];
        snprintf(buffer, sizeof(buffer), "%d %d\n", on_time, off_time);
        storage_file_write(file, buffer, strlen(buffer));
        storage_file_close(file);
    }
    furi_record_close("storage");
}

static void load_settings(uint16_t* on_time, uint16_t* off_time) {
    Storage* storage = furi_record_open("storage");
    File* file = storage_file_open(storage, CONFIG_PATH, FSAM_READ, FSOM_OPEN_EXISTING);
    if(file) {
        char buffer[64];
        if(storage_file_read(file, buffer, sizeof(buffer)-1) > 0) {
            sscanf(buffer, "%hu %hu", on_time, off_time);
        }
        storage_file_close(file);
    }
    furi_record_close("storage");
}

static void input_callback(InputEvent* event, void* context) {
    AppState* state = context;
    if(event->type != InputTypeShort) return;

    furi_mutex_acquire(state->mutex, FuriWaitForever);
    switch(event->key) {
        case InputKeyUp: state->on_time += 10; break;
        case InputKeyDown: if(state->on_time > 10) state->on_time -= 10; break;
        case InputKeyRight: state->off_time += 10; break;
        case InputKeyLeft: if(state->off_time > 10) state->off_time -= 10; break;
        case InputKeyOk: state->running = !state->running; break;
        default: break;
    }
    save_settings(state->on_time, state->off_time);
    furi_mutex_release(state->mutex);
}

static void draw_callback(Canvas* canvas, void* context) {
    AppState* state = context;
    furi_mutex_acquire(state->mutex, FuriWaitForever);

    uint32_t period = state->on_time + state->off_time;
    float freq = period > 0 ? 1000.0f / period : 0;
    float duty = period > 0 ? (state->on_time * 100.0f) / period : 0;

    canvas_clear(canvas);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_strf(canvas, 5, 15, "On:  %d ms", state->on_time);
    canvas_draw_strf(canvas, 5, 30, "Off: %d ms", state->off_time);
    canvas_draw_strf(canvas, 5, 45, "Hz:  %.2f", freq);
    canvas_draw_strf(canvas, 5, 60, "Duty: %.1f%%", duty);

    furi_mutex_release(state->mutex);
}

int32_t ir_pulser_main(void* p) {
    AppState state = {
        .on_time = 100,
        .off_time = 100,
        .running = false,
        .mutex = furi_mutex_alloc(FuriMutexTypeNormal),
    };

    load_settings(&state.on_time, &state.off_time);

    ViewPort* viewport = view_port_alloc();
    view_port_draw_callback_set(viewport, draw_callback, &state);

    Input* input = furi_record_open("input");
    view_port_input_callback_set(viewport, input_callback, &state);
    input_set_view_port(input, viewport);

    Gui* gui = furi_record_open("gui");
    gui_add_view_port(gui, viewport, GuiLayerFullscreen);

    gpio_init(IR_GPIO_PIN, GpioModeOutputPushPull, GpioPullNo, GpioSpeedHigh);

    while(1) {
        if(state.running) {
            gpio_write(IR_GPIO_PIN, true);
            furi_delay_ms(state.on_time);
            gpio_write(IR_GPIO_PIN, false);
            furi_delay_ms(state.off_time);
        } else {
            furi_delay_ms(50);
        }
        view_port_update(viewport);
    }

    gui_remove_view_port(gui, viewport);
    view_port_free(viewport);
    furi_record_close("input");
    furi_record_close("gui");
    furi_mutex_free(state.mutex);

    return 0;
}
