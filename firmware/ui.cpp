#include "ui.hpp"
#include "version.hpp"

#include <cstring>

namespace h1::cold {
namespace {

// One look, after glass-cockpit and ISA-101 control-room displays: black glass, grey structure,
// white labels, and colour only where it means something. Green is a live or normal value,
// magenta a target, cyan information, amber a caution. Red is kept for alarms, so even Stop is
// not red. Earlier builds offered Amber and Jade themes; this one ignores the saved choice but
// keeps it stored.
struct Palette {
    unsigned background, rail, card, inactive, pressed, accent, accentPressed, ink, muted, amber, toggleOn;
    unsigned line;   // Outlines and separators.
    unsigned idleFilament; // The spool's filament band while paused: the green, dimmed.
    unsigned target; // Set points: the drying temperature.
    unsigned info;   // Information: the moisture leaving the spool.
    unsigned graph[3]; // Chamber, heater, humidity.
};

constexpr Palette cockpit{0x000000, 0x161616, 0x0c0c0c, 0x242424, 0x383838, 0x2ee66b, 0x7dffa8, 0xf2f2f2, 0x8c8c8c,
                          0xffb300, 0x2ee66b, 0x404040, 0x15562b, 0xff5ad2, 0x3fd8ff, {0x2ee66b, 0xf2f2f2, 0x3fd8ff}};

const Palette* palette = &cockpit;
constexpr unsigned background = cockpit.background;
constexpr unsigned rail = cockpit.rail;
constexpr unsigned card = cockpit.card;
constexpr unsigned inactive = cockpit.inactive;
constexpr unsigned pressed = cockpit.pressed;
constexpr unsigned accent = cockpit.accent;
constexpr unsigned ink = cockpit.ink;
constexpr unsigned muted = cockpit.muted;
constexpr unsigned amber = cockpit.amber;constexpr char repositoryUrl[] = "https://github.com/lukashilverda/elegoo-h1-ht-custom-firmware";

struct Rect { int x, y, width, height; };


// The drying screen's spool, a front view: flange, wound filament, hub. Its turning marks are
// small discs moved around the centre, since LVGL 8 cannot rotate widgets cheaply.
constexpr int spoolX = 124, spoolY = 172, spoolRadius = 100;
constexpr unsigned hubWindows = 3, rimHoles = 6;
constexpr int hubWindowOrbit = 26, rimHoleOrbit = 91;
constexpr int hubWindowSize = 14, rimHoleSize = 9;
constexpr std::uint32_t spoolTurnMs = 4000;
constexpr int spoolStep = 6;

int orbit(int radius, int angle, bool cosine) {
    const auto value = lv_trigo_sin(static_cast<std::int16_t>((angle + (cosine ? 90 : 0)) % 360));
    return radius * value / LV_TRIGO_SIN_MAX;
}

// Places the marks for an angle in degrees, and keeps the angle so a stopped spool resumes from it.
void turnSpool(void* var, std::int32_t angle) {
    auto* rotor = static_cast<lv_obj_t*>(var);
    // In 6 degree steps, about 15 a second: smooth enough, and far fewer redraws than every frame.
    const auto degrees = static_cast<int>(angle % 360) / spoolStep * spoolStep;
    // The rotor keeps the angle shown, plus one, so zero means not yet placed.
    const auto shown = reinterpret_cast<void*>(static_cast<std::uintptr_t>(degrees + 1));
    if (lv_obj_get_user_data(rotor) == shown) return;
    for (unsigned i = 0; i < hubWindows + rimHoles; ++i) {
        const bool hub = i < hubWindows;
        const int spacing = hub ? 360 / static_cast<int>(hubWindows) : 360 / static_cast<int>(rimHoles);
        const int index = static_cast<int>(hub ? i : i - hubWindows);
        // The rim holes sit between the hub windows' spokes.
        const int a = degrees + index * spacing + (hub ? 0 : spacing / 2);
        const int radius = hub ? hubWindowOrbit : rimHoleOrbit;
        const int size = hub ? hubWindowSize : rimHoleSize;
        lv_obj_set_pos(lv_obj_get_child(rotor, static_cast<std::int32_t>(i)),
                       static_cast<lv_coord_t>(spoolRadius + orbit(radius, a, true) - size / 2),
                       static_cast<lv_coord_t>(spoolRadius + orbit(radius, a, false) - size / 2));
    }
    lv_obj_set_user_data(rotor, shown);
}

// Moisture leaving the spool: each droplet rises, sways a little and fades. Progress runs 0..1000.
constexpr unsigned droplets = 3;
constexpr int dropletRise = 74, dropletTop = 6;
constexpr std::uint32_t dropletMs = 2700;

void riseDroplet(void* var, std::int32_t progress) {
    auto* drop = static_cast<lv_obj_t*>(var);
    const auto baseX = static_cast<int>(reinterpret_cast<std::uintptr_t>(lv_obj_get_user_data(drop)));
    const int p = static_cast<int>(progress);
    lv_obj_set_pos(drop, static_cast<lv_coord_t>(baseX + orbit(4, p * 360 / 500, false)),
                   static_cast<lv_coord_t>(dropletTop + dropletRise - dropletRise * p / 1000));
    const int opacity = p < 120 ? 255 * p / 120 : p > 600 ? 255 * (1000 - p) / 400 : 255;
    lv_obj_set_style_text_opa(drop, static_cast<lv_opa_t>(opacity), 0);
}

// Seven-segment digits for the remaining time: segments a to g, bit 0 to 6.
constexpr std::uint8_t segmentMasks[10]{0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f};
constexpr int digitWidth = 40, digitHeight = 76, segment = 9, digitGap = 10, colonWidth = 24;

struct Destination { const char* icon; Action action; };
constexpr Destination tabs[]{
    {LV_SYMBOL_HOME, Action::home},
    {LV_SYMBOL_LIST, Action::options},
    {LV_SYMBOL_SETTINGS, Action::settings},
};
constexpr unsigned railWidth = 74;
constexpr unsigned mainWidth = 394;

// Home has no navigation rail in this build; Options and Settings keep theirs, though nothing
// leads there.
Action navigationFor(Page page) {
    switch (page) {
    case Page::options: return Action::options;
    case Page::settings: return Action::settings;
    default: return Action::none;
    }
}

lv_obj_t* panel(lv_obj_t* parent, Rect rect, unsigned color, int radius = 0) {
    auto* object = lv_obj_create(parent);
    lv_obj_remove_style_all(object);
    lv_obj_clear_flag(object, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_pos(object, static_cast<lv_coord_t>(rect.x), static_cast<lv_coord_t>(rect.y));
    lv_obj_set_size(object, static_cast<lv_coord_t>(rect.width), static_cast<lv_coord_t>(rect.height));
    lv_obj_set_style_bg_color(object, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(object, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(object, static_cast<lv_coord_t>(radius), 0);
    return object;
}

lv_obj_t* text(lv_obj_t* parent, const char* value, int x, int y,
               const lv_font_t* font = &lv_font_montserrat_16, unsigned color = ink, int width = 0) {
    auto* object = lv_label_create(parent);
    lv_obj_remove_style_all(object);
    lv_obj_set_style_text_font(object, font, 0);
    lv_obj_set_style_text_color(object, lv_color_hex(color), 0);
    lv_label_set_text(object, value);
    if (width > 0) lv_obj_set_width(object, static_cast<lv_coord_t>(width));
    lv_obj_set_pos(object, static_cast<lv_coord_t>(x), static_cast<lv_coord_t>(y));
    return object;
}


const char* faultMessage(Notice reason) {
    switch (reason) {
    case Notice::humidity: return "H01  Chamber temperature and humidity sensor unavailable.";
    case Notice::thermistor: return "T01  Thermistor reading outside its valid range.";
    case Notice::fan: return "F01  No feedback from the fan.";
    case Notice::exhaust: return "V01  Rear exhaust vent failed to reach its position.";
    case Notice::inlet: return "V02  Lower inlet vent failed to reach its position.";
    case Notice::heatTimeout: return "P01  Heater and chamber stayed below their warm-up bands for one hour.";
    case Notice::thermostat: return "P03  The heater's bimetal thermostat may have opened. Let the dryer cool. Use Manual fan if needed. After cooling, try again at a lower temperature.";
    case Notice::storage: return "S01  Could not save settings or cycle state.";
    case Notice::controller: return "C01  The watchdog did not start. Restart the dryer.";
    case Notice::overTemperature: return "P02  Temperature limit reached. Let the dryer cool down.";
    default: return "The cycle is paused.";
    }
}

int inChosenUnit(int hundredths, bool fahrenheit) {
    if (!fahrenheit) return hundredths;
    return (hundredths * 9 + (hundredths >= 0 ? 2 : -2)) / 5 + 3200;
}

void temperature(char (&buffer)[24], int hundredths, bool fahrenheit, bool valid) {
    if (!valid) {
        lv_snprintf(buffer, sizeof buffer, "--");
        return;
    }
    const int value = inChosenUnit(hundredths, fahrenheit);
    const int magnitude = value < 0 ? -value : value;
    const int tenths = (magnitude + 5) / 10;
    lv_snprintf(buffer, sizeof buffer, "%s%d.%d °%c", value < 0 && tenths ? "-" : "",
                tenths / 10, tenths % 10, fahrenheit ? 'F' : 'C');
}

const char* profileName(unsigned profile, const Settings& settings) {
    if (profile >= firstSavedProfile) return settings.filaments[profile - firstSavedProfile].name;
    if (profile == customProfile) return "Custom";
    if (settings.fahrenheit && profile == 10) return "PVA (176°F)";
    if (settings.fahrenheit && profile == 11) return "PVA (113°F)";
    return presets[profile].name;
}

void targetTemperature(char (&buffer)[24], unsigned celsius, bool fahrenheit) {
    const auto target = inChosenUnit(static_cast<int>(celsius) * 100, fahrenheit);
    lv_snprintf(buffer, sizeof buffer, "%d °%c", (target + 50) / 100, fahrenheit ? 'F' : 'C');
}

constexpr const char* testNames[]{"Exhaust vent", "Inlet vent", "Fan", "Heater", "Spool drive", "Beeper", "Sensors"};
constexpr const char* testStatus[]{"Waiting", "Testing", "Passed", "Failed", "Check now", "Skipped"};
constexpr const char* rotationNames[]{"Off", "Interval", "Continuous"};
constexpr const char* sleepNames[]{"Off", "1 min", "5 min", "15 min", "30 min"};

void duration(char (&buffer)[24], unsigned seconds) {
    const unsigned minutes = seconds / 60 + (seconds % 60 != 0);
    lv_snprintf(buffer, sizeof buffer, "%02u:%02u", minutes / 60, minutes % 60);
}

void replace(lv_obj_t* label, const char* value) {
    if (label && std::strcmp(lv_label_get_text(label), value) != 0) lv_label_set_text(label, value);
}

void updateToggle(lv_obj_t* control, bool on) {
    if (!control) return;
    if (on) lv_obj_add_state(control, LV_STATE_CHECKED);
    else lv_obj_clear_state(control, LV_STATE_CHECKED);
}

void surface(lv_obj_t* object, unsigned color, lv_style_selector_t part) {
    lv_obj_set_style_bg_color(object, lv_color_hex(color), part);
    lv_obj_set_style_bg_opa(object, LV_OPA_COVER, part);
    lv_obj_set_style_radius(object, LV_RADIUS_CIRCLE, part);
}

void scrollList(lv_obj_t* list) {
    lv_obj_add_flag(list, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_scroll_dir(list, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_AUTO);
    surface(list, inactive, LV_PART_SCROLLBAR);
    lv_obj_set_style_width(list, 3, LV_PART_SCROLLBAR);
}

}

struct ScreenBuilder {
    Ui& ui;
    lv_obj_t* root;
    const Cycle& cycle;
    UiContext context{};

    void bind(lv_obj_t* object, Action action) {
        lv_obj_add_flag(object, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_style_bg_color(object, lv_color_hex(pressed), LV_STATE_PRESSED);
        lv_obj_add_event_cb(object, Ui::clicked, LV_EVENT_CLICKED, &ui);
        lv_obj_set_user_data(object, reinterpret_cast<void*>(static_cast<std::uintptr_t>(action)));
    }

    lv_obj_t* button(Rect rect, const char* caption, Action action, bool primary = false,
                     lv_obj_t* parent = nullptr) {
        auto* object = panel(parent ? parent : root, rect, primary ? accent : inactive, 3);
        bind(object, action);
        if (primary) lv_obj_set_style_bg_color(object, lv_color_hex(palette->accentPressed), LV_STATE_PRESSED);
        lv_obj_center(text(object, caption, 0, 0, &lv_font_montserrat_16, primary ? background : ink));
        return object;
    }

    void navigation() {
        auto* bar = panel(root, {0, 0, railWidth, 320}, rail);
        for (unsigned i = 0; i < 3; ++i) {
            const auto& link = tabs[i];
            auto* tab = panel(bar, {7, 23 + static_cast<int>(i) * 98, 60, 76}, rail, 8);
            ui.tabs_[i] = tab;
            bind(tab, link.action);
            lv_obj_center(text(tab, link.icon, 0, 0, &lv_font_montserrat_24, muted));
        }
    }

    void title(const char* name) {
        text(root, name, 16, 18, &lv_font_montserrat_24);
    }

    lv_obj_t* reading(Rect rect, const char* caption, Action action = Action::none) {
        auto* box = panel(root, rect, card, 9);
        if (action != Action::none) bind(box, action);
        text(box, caption, 12, 10, &lv_font_montserrat_14, muted);
        return text(box, "--", 12, 29, &lv_font_montserrat_24, accent);
    }

    void outline(lv_obj_t* object, unsigned color = palette->line, int width = 1) {
        lv_obj_set_style_border_color(object, lv_color_hex(color), 0);
        lv_obj_set_style_border_width(object, static_cast<lv_coord_t>(width), 0);
    }

    // A hairline separator.
    void rule(int x, int y, int width) { panel(root, {x, y, width, 1}, palette->line); }

    // Idle Home: the whole screen is the built-in filament presets. A tap starts drying at once.
    void filamentGrid() {
        ui.homeState_ = 0;
        text(root, "SELECT FILAMENT", 12, 15, &lv_font_montserrat_16);
        lv_obj_align(text(root, "TAP TO START DRYING", 0, 0, &lv_font_montserrat_14, muted), LV_ALIGN_TOP_RIGHT, -12, 17);
        rule(0, 44, 480);
        constexpr int columns = 4, width = 109, height = 80, gap = 8, inset = 10;
        for (unsigned i = 0; i < presetCount; ++i) {
            const int column = static_cast<int>(i % columns);
            const int line = static_cast<int>(i / columns);
            auto* tile = panel(root, {10 + column * (width + gap), 54 + line * (height + gap), width, height}, card, 2);
            outline(tile);
            bind(tile, static_cast<Action>(static_cast<unsigned>(Action::presetBase) + i));
            // "PVA (80°C)" shows as PVA; the temperature below tells the two apart.
            char name[profileNameLength + 1]{};
            const char* full = presets[i].name;
            const char* bracket = std::strstr(full, " (");
            const auto length = bracket ? static_cast<std::size_t>(bracket - full) : std::strlen(full);
            std::memcpy(name, full, length < profileNameLength ? length : profileNameLength);
            const lv_font_t* font = &lv_font_montserrat_24;
            if (lv_txt_get_width(name, static_cast<std::uint32_t>(std::strlen(name)), font, 0, LV_TEXT_FLAG_NONE) >
                width - 2 * inset) {
                font = &lv_font_montserrat_16;
            }
            text(tile, name, inset, font == &lv_font_montserrat_24 ? 9 : 14, font);
            // The set point in magenta, the duration in grey.
            char value[24];
            targetTemperature(value, static_cast<unsigned>(presets[i].celsius), cycle.settings.fahrenheit);
            text(tile, value, inset, 50, &lv_font_montserrat_16, palette->target);
            lv_snprintf(value, sizeof value, "%u h", presets[i].hours);
            lv_obj_align(text(tile, value, 0, 0, &lv_font_montserrat_16, muted), LV_ALIGN_TOP_RIGHT, -inset, 50);
        }
    }

    lv_obj_t* disc(int radius, unsigned color, lv_obj_t* parent = nullptr, int x = spoolX, int y = spoolY) {
        return panel(parent ? parent : root, {x - radius, y - radius, 2 * radius, 2 * radius}, color, LV_RADIUS_CIRCLE);
    }

    // A spool drawn as a system schematic: flange, the filament as a green band, hub. Its hub
    // windows and rim marks turn while the spool motor turns. Solid discs only: outlines and
    // transparency would make every moving mark redraw far more.
    void spool(bool running) {
        disc(spoolRadius, palette->line);
        disc(spoolRadius - 2, card);
        // The filament: bright while drying, dim while paused.
        disc(84, running ? accent : palette->idleFilament);
        disc(64, card);
        disc(40, palette->line);
        disc(38, rail);
        disc(11, background);
        auto* rotor = disc(spoolRadius, background);
        lv_obj_set_style_bg_opa(rotor, LV_OPA_TRANSP, 0);
        for (unsigned i = 0; i < hubWindows + rimHoles; ++i) {
            const bool hub = i < hubWindows;
            const int size = hub ? hubWindowSize : rimHoleSize;
            panel(rotor, {0, 0, size, size}, hub ? background : muted, LV_RADIUS_CIRCLE);
        }
        turnSpool(rotor, 0);
        ui.spoolRotor_ = rotor;
        if (!running) return;
        // Moisture leaves the warm filament while the cycle runs.
        for (unsigned i = 0; i < droplets; ++i) {
            auto* drop = text(root, LV_SYMBOL_TINT, 0, dropletTop + dropletRise, &lv_font_montserrat_24, palette->info);
            const int x = spoolX - 42 + static_cast<int>(i) * 42 - 8;
            lv_obj_set_user_data(drop, reinterpret_cast<void*>(static_cast<std::uintptr_t>(x)));
            lv_obj_set_style_text_opa(drop, LV_OPA_TRANSP, 0);
            lv_anim_t anim;
            lv_anim_init(&anim);
            lv_anim_set_var(&anim, drop);
            lv_anim_set_exec_cb(&anim, riseDroplet);
            lv_anim_set_values(&anim, 0, 1000);
            lv_anim_set_time(&anim, dropletMs);
            lv_anim_set_path_cb(&anim, lv_anim_path_ease_out);
            // Staggered evenly: the middle droplet leads, then the right, then the left.
            constexpr std::uint32_t order[droplets]{1, 0, 2};
            lv_anim_set_delay(&anim, order[i] * dropletMs / droplets);
            lv_anim_set_early_apply(&anim, false);
            lv_anim_set_repeat_count(&anim, LV_ANIM_REPEAT_INFINITE);
            lv_anim_start(&anim);
        }
    }

    // HH:MM in seven-segment digits, built of panels; Ui::updateClock lights the segments.
    void clock(int x, int y) {
        auto* face = panel(root, {x, y, 4 * digitWidth + 2 * digitGap + colonWidth, digitHeight}, background);
        lv_obj_set_style_bg_opa(face, LV_OPA_TRANSP, 0);
        constexpr int t = segment;
        constexpr int middle = (digitHeight - t) / 2;
        constexpr Rect segments[7]{
            {t, 0, digitWidth - 2 * t, t},                                   // a
            {digitWidth - t, t, t, middle - t},                              // b
            {digitWidth - t, middle + t, t, digitHeight - middle - 2 * t},   // c
            {t, digitHeight - t, digitWidth - 2 * t, t},                     // d
            {0, middle + t, t, digitHeight - middle - 2 * t},                // e
            {0, t, t, middle - t},                                           // f
            {t, middle, digitWidth - 2 * t, t},                              // g
        };
        // Two digits, the colon, two digits.
        constexpr int digitX[4]{0, digitWidth + digitGap, 2 * digitWidth + digitGap + colonWidth,
                                3 * digitWidth + 2 * digitGap + colonWidth};
        for (unsigned i = 0; i < 4; ++i) {
            auto* digit = panel(face, {digitX[i], 0, digitWidth, digitHeight}, background);
            lv_obj_set_style_bg_opa(digit, LV_OPA_TRANSP, 0);
            // A hair of space between segments, so they read as a display.
            for (const auto& s : segments) panel(digit, {s.x + 1, s.y + 1, s.width - 2, s.height - 2}, rail, 1);
            ui.digits_[i] = digit;
        }
        auto* colon = panel(face, {2 * digitWidth + digitGap, 0, colonWidth, digitHeight}, background);
        lv_obj_set_style_bg_opa(colon, LV_OPA_TRANSP, 0);
        for (const int dotY : {digitHeight / 3 - t / 2, digitHeight * 2 / 3 - t / 2}) {
            panel(colon, {(colonWidth - t) / 2, dotY, t, t}, accent, 1);
        }
        ui.colon_ = colon;
        ui.clockShown_ = ~0u;
        ui.updateClock(cycle);
    }

    // A square push-button with an uppercase legend, as on a panel; the primary one is lit.
    lv_obj_t* panelButton(Rect rect, const char* legend, Action action, bool primary = false) {
        auto* object = panel(root, rect, primary ? accent : card, 3);
        if (!primary) outline(object, palette->line, 2);
        bind(object, action);
        if (primary) lv_obj_set_style_bg_color(object, lv_color_hex(palette->accentPressed), LV_STATE_PRESSED);
        // Narrow buttons take the smaller legend.
        const auto* font = rect.width >= 150 ? &lv_font_montserrat_24 : &lv_font_montserrat_16;
        lv_obj_center(text(object, legend, 0, 0, font, primary ? background : ink));
        return object;
    }

    // Home during a cycle: the spool, the time left and Stop. A paused cycle also offers Resume.
    void drying() {
        const bool running = cycle.running();
        ui.homeState_ = running ? 1 : 2;
        spool(running);
        constexpr int left = 264, width = 204;
        auto* name = text(root, profileName(cycle.settings.profile, cycle.settings), left, 12, &lv_font_montserrat_24,
                          ink, width);
        lv_label_set_long_mode(name, LV_LABEL_LONG_DOT);
        text(root, "TARGET", left, 48, &lv_font_montserrat_14, muted);
        char value[24];
        targetTemperature(value, cycle.settings.targetCelsius(), cycle.settings.fahrenheit);
        auto* target = text(root, value, 0, 0, &lv_font_montserrat_16, palette->target);
        lv_obj_align(target, LV_ALIGN_TOP_RIGHT, -(480 - left - width), 46);
        rule(left, 74, width);
        text(root, cycle.nonStop() ? "TIME ELAPSED" : "TIME REMAINING", left, 84, &lv_font_montserrat_14, muted);
        clock(left, 106);
        // Status, as an annunciator: green while drying, amber while paused.
        text(root, running ? "DRYING" : "PAUSED", left, 192, &lv_font_montserrat_14, running ? accent : amber);
        if (running) {
            panelButton({left, 230, width, 78}, "STOP", Action::stop);
        } else {
            panelButton({left, 230, 120, 78}, "RESUME", Action::resume, true);
            panelButton({left + 128, 230, width - 128, 78}, "STOP", Action::stop);
        }
    }

    lv_obj_t* row(int y, const char* name, Action action, const char* value = nullptr, int height = 65) {
        auto* item = panel(root, {2, y, 366, height}, card, 12);
        if (action != Action::none) bind(item, action);
        lv_obj_align(text(item, name, 0, 0), LV_ALIGN_LEFT_MID, 14, 0);
        if (value) lv_obj_align(text(item, value, 0, 0, &lv_font_montserrat_16, muted),
                                LV_ALIGN_RIGHT_MID, -15, 0);
        return item;
    }

    lv_obj_t* toggle(int y, const char* name, Action action, bool on, int height = 65) {
        auto* item = row(y, name, action, nullptr, height);
        auto* control = lv_switch_create(item);
        lv_obj_remove_style_all(control);
        lv_obj_clear_flag(control, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_size(control, 55, 30);
        lv_obj_align(control, LV_ALIGN_RIGHT_MID, -14, 0);
        surface(control, inactive, LV_PART_MAIN);
        surface(control, palette->toggleOn, LV_PART_INDICATOR | LV_STATE_CHECKED);
        surface(control, ink, LV_PART_KNOB);
        lv_obj_set_style_pad_all(control, -3, LV_PART_KNOB);
        if (action == Action::none) lv_obj_set_style_opa(control, LV_OPA_60, 0);
        updateToggle(control, on);
        return control;
    }

    lv_obj_t* slider(lv_obj_t* parent, Rect r, int min, int max, int value, Action action) {
        auto* control = lv_slider_create(parent);
        lv_obj_remove_style_all(control);
        lv_obj_set_size(control, static_cast<lv_coord_t>(r.width), static_cast<lv_coord_t>(r.height));
        lv_obj_set_pos(control, static_cast<lv_coord_t>(r.x), static_cast<lv_coord_t>(r.y));
        lv_obj_set_ext_click_area(control, 12);
        surface(control, inactive, LV_PART_MAIN);
        surface(control, accent, LV_PART_INDICATOR);
        surface(control, ink, LV_PART_KNOB);
        lv_obj_set_style_pad_all(control, 6, LV_PART_KNOB);
        lv_slider_set_range(control, min, max);
        lv_slider_set_value(control, value, LV_ANIM_OFF);
        lv_obj_set_user_data(control, reinterpret_cast<void*>(static_cast<std::uintptr_t>(action)));
        lv_obj_add_event_cb(control, Ui::clicked, LV_EVENT_VALUE_CHANGED, &ui);
        return control;
    }

    void beginList(Rect viewport) {
        root = panel(root, viewport, background);
        ui.list_ = root;
        scrollList(root);
    }

    void options() {
        title("Options");
        ui.optionsEditable_ = cycle.optionsEditable();
        ui.optionsRunning_ = cycle.running();
        if (ui.optionsRunning_) {
            auto* hint = text(root, "Pause to change options", 0, 0, &lv_font_montserrat_14, muted);
            lv_obj_align(hint, LV_ALIGN_TOP_RIGHT, -16, 24);
        }
        beginList({10, 55, 378, 260});
        row(0, "Filament", ui.optionsEditable_ ? Action::presets : Action::none,
            profileName(cycle.settings.profile, cycle.settings));
        char target[24], time[24];
        targetTemperature(target, cycle.settings.targetCelsius(), cycle.settings.fahrenheit);
        duration(time, cycle.settings.durationSeconds());
        row(74, "Temperature", ui.optionsEditable_ ? Action::editTemperature : Action::none, target);
        row(148, "Time", ui.optionsEditable_ && !cycle.nonStop() ? Action::editCustom : Action::none,
            cycle.nonStop() ? "Non-stop" : time);
        row(222, "Spool rotation", ui.optionsEditable_ ? Action::rotate : Action::none,
            rotationNames[static_cast<unsigned>(cycle.settings.rotation)]);
        const bool manual = cycle.manualFanAvailable();
        row(296, "Manual fan", manual ? Action::fanControl : Action::none, manual ? LV_SYMBOL_RIGHT : "Auto");
    }

    void settings() {
        title("Settings");
        beginList({10, 55, 378, 260});
        row(0, "Temperature unit", Action::units, cycle.settings.fahrenheit ? "°F" : "°C");
        row(74, "Beeper settings", Action::sound, LV_SYMBOL_RIGHT);
        row(148, "Display", Action::display, LV_SYMBOL_RIGHT);
        ui.lid_ = toggle(222, "Lid open detection", cycle.cycleExists() ? Action::none : Action::lid,
                         cycle.settings.lidDetection);
        const auto startup = cycle.settings.powerOnProfile;
        const char* startupName = startup == powerOnLast ? "Last program" :
                                  (cycle.settings.hasProfile(startup) ? profileName(startup, cycle.settings) : "Off");
        auto* startupRow = row(296, "Start on power-on", Action::powerOnSettings, startupName);
        auto* startupValue = lv_obj_get_child(startupRow, 1);
        lv_obj_set_width(startupValue, 168);
        lv_label_set_long_mode(startupValue, LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_align(startupValue, LV_TEXT_ALIGN_RIGHT, 0);
        row(370, "Diagnostics", Action::diagnostics, LV_SYMBOL_RIGHT);
        row(444, "Error log", Action::faultLog, LV_SYMBOL_RIGHT);
        row(518, "Experimental", Action::experimental, LV_SYMBOL_RIGHT);
        row(592, "Factory reset", Action::reset, LV_SYMBOL_RIGHT);
        row(666, "About", Action::about, LV_SYMBOL_RIGHT);
    }

    void spoolRotation() {
        backPanel("Spool rotation");
        const auto mode = cycle.settings.rotation;
        button({14, 65, 452, 40}, "Off", Action::rotationOff, mode == Rotation::off);
        button({14, 111, 452, 40}, "Continuous", Action::rotationContinuous, mode == Rotation::continuous);
        button({14, 157, 452, 40}, "Interval", Action::rotationInterval, mode == Rotation::interval);
        if (mode != Rotation::off) {
            auto* field = panel(root, {14, 204, 452, 58}, card, 10);
            text(field, mode == Rotation::continuous ? "Rotation speed" : "Runs per 10 min", 14, 6);
            ui.rotationValue_ = text(field, "", 0, 0, &lv_font_montserrat_16, accent);
            lv_obj_align(ui.rotationValue_, LV_ALIGN_TOP_RIGHT, -14, 6);
            if (mode == Rotation::continuous) {
                slider(field, {25, 40, 402, 8}, 0, (cycle.settings.rotationLimit() - minRotationSpeed) / rotationSpeedStep,
                       static_cast<int>((cycle.settings.rotationSpeed - minRotationSpeed) / rotationSpeedStep),
                       Action::rotationSpeed);
            } else {
                slider(field, {25, 40, 402, 8}, 1, maxRotationRuns, static_cast<int>(cycle.settings.rotationRuns),
                       Action::rotationRuns);
            }
        }
        root = panel(root, {53, 270, 374, 44}, background);
        ui.filamentReminder_ = toggle(0, "Secure filament reminder", Action::filamentReminder,
                                      cycle.settings.filamentReminder, 44);
    }

    void fanControl() {
        backPanel("Manual fan");
        auto* field = panel(root, {14, 88, 452, 112}, card, 10);
        text(field, "Fan speed", 14, 22);
        if (cycle.manualFanAvailable()) {
            ui.fanValue_ = text(field, "", 383, 22);
            ui.manualFan_ = slider(field, {30, 63, 392, 10}, 0, 100,
                                    static_cast<int>(cycle.manualFanDuty()), Action::manualFan);
        } else {
            text(field, "Automatic", 340, 22, &lv_font_montserrat_16, muted);
        }
    }

    void powerOnSettings() {
        backPanel("Start on power-on");
        const auto profile = cycle.settings.powerOnProfile;
        const bool fixed = cycle.settings.hasProfile(profile);
        button({14, 70, 452, 48}, "Off", Action::powerOnOff, profile == powerOnOff);
        button({14, 126, 452, 48}, "Continue last program", Action::powerOnLast, profile == powerOnLast);
        button({14, 182, 452, 48}, "Choose a startup preset", Action::choosePowerOnProfile, fixed);
        char summary[88];
        if (fixed) lv_snprintf(summary, sizeof summary, "Starts %s from the beginning when power is switched on.",
                               profileName(profile, cycle.settings));
        text(root, profile == powerOnLast && cycle.settings.lastProgram.profile == powerOnOff ?
             "Run a drying cycle to set the last program." :
             profile == powerOnLast ? "Resumes an interrupted cycle or starts the last program again." :
             fixed ? summary :
             "Choose what the dryer should do when power is switched on.",
             16, 247, &lv_font_montserrat_16, muted, 446);
    }

    void experimental() {
        backPanel("Experimental");
        beginList({53, 74, 374, 232});
        toggle(0, "UART", Action::uartToggle, cycle.settings.uartEnabled);
        row(74, "UART messages", Action::uartMessages, LV_SYMBOL_RIGHT);
        row(148, "Maximum drying temperature", Action::temperatureLimit,
            cycle.settings.highTemperature ? "100 °C" : "85 °C");
        toggle(222, "Precision thermostat", cycle.cycleExists() ? Action::none : Action::precisionHeat,
               cycle.settings.precisionHeat);
        toggle(296, "Spool speed up to 200%", cycle.optionsEditable() ? Action::fastRotation : Action::none,
               cycle.settings.fastRotation);
        toggle(370, "Non-stop drying", cycle.phase() == Phase::idle ? Action::nonStop : Action::none,
               cycle.nonStop());
        text(root, "Set speed under Spool rotation > Continuous. Non-stop skips time and humidity limits for one run.",
             12, 447, &lv_font_montserrat_14, muted, 346);
    }

    void filament() {
        backPanel(context.choosingPowerOn ? "Choose startup preset" : "Filament");
        button({14, 65, 222, 43}, "Built-in presets", Action::builtInProfiles, !context.namedProfiles);
        button({244, 65, 222, 43}, "My profiles", Action::myProfiles, context.namedProfiles);
        const bool canSave = context.namedProfiles && !context.choosingPowerOn;
        if (canSave) button({14, 270, 452, 44}, "Save current as preset", Action::saveCurrentProfile, true);

        beginList({14, 117, 452, canSave ? 144 : 194});
        int visible = 0;
        auto entry = [&](const char* name, unsigned temperature, unsigned humidity, unsigned profile,
                         Action edit = Action::none) {
            const int x = (visible % 2) * 226;
            const int y = (visible / 2) * 76;
            ++visible;
            const auto selectedProfile = context.choosingPowerOn ? cycle.settings.powerOnProfile : cycle.settings.profile;
            const bool selected = profile == selectedProfile;
            auto* item = panel(root, {x, y, 218, 68}, card, 12);
            bind(item, static_cast<Action>(static_cast<unsigned>(Action::presetBase) + profile));
            auto* nameLabel = text(item, name, 13, 8, &lv_font_montserrat_16, ink, 171);
            lv_label_set_long_mode(nameLabel, LV_LABEL_LONG_DOT);
            char value[24];
            targetTemperature(value, temperature, cycle.settings.fahrenheit);
            text(item, value, 13, 31, &lv_font_montserrat_24);
            if (humidity) {
                lv_snprintf(value, sizeof value, "%u%% RH", humidity);
                text(item, value, 97, 38, &lv_font_montserrat_14, muted);
            }
            if (selected) text(item, LV_SYMBOL_OK, 192, 8, &lv_font_montserrat_16, accent);
            if (edit != Action::none) {
                auto* editButton = button({159, 29, 52, 34}, "Edit", edit, false, item);
                lv_obj_set_ext_click_area(editButton, 4);
                lv_obj_set_style_text_font(lv_obj_get_child(editButton, 0), &lv_font_montserrat_14, 0);
            }
        };
        if (!context.namedProfiles) {
            for (unsigned i = 0; i < presetCount; ++i) {
                entry(profileName(i, cycle.settings), static_cast<unsigned>(presets[i].celsius), 0, i);
            }
            return;
        }

        const auto limit = cycle.settings.temperatureLimit();
        for (unsigned i = 0; i < savedProfileCount; ++i) {
            const auto& profile = cycle.settings.filaments[i];
            if (!profile.exists()) continue;
            const auto edit = context.choosingPowerOn ? Action::none :
                              static_cast<Action>(static_cast<unsigned>(Action::profileEditBase) + i);
            entry(profile.name, profile.temperature > limit ? limit : profile.temperature, profile.humidity,
                  firstSavedProfile + i, edit);
        }
        if (visible == 0) text(root, "No saved profiles yet.", 14, 22, &lv_font_montserrat_16, muted);
    }

    void backPanel(const char* caption) {
        button({14, 12, 107, 44}, LV_SYMBOL_LEFT "  Back", Action::back);
        text(root, caption, 138, 20, &lv_font_montserrat_24);
    }

    void programField(Rect rect, const char* caption, int min, int max, Action action,
                      lv_obj_t*& label, lv_obj_t*& track) {
        auto* box = panel(root, rect, card, 12);
        const bool compact = rect.height <= 65;
        text(box, caption, 16, compact ? 8 : 14);
        label = text(box, "--", 0, 0, &lv_font_montserrat_24, accent);
        lv_obj_align(label, LV_ALIGN_TOP_RIGHT, -16, compact ? 5 : 12);
        const int bottom = compact ? 20 : 33;
        track = slider(box, {24, rect.height - bottom, rect.width - 48, 10}, min, max, min, action);
    }

    int maxTemperatureStep() const {
        return static_cast<int>((cycle.settings.temperatureLimit() - customTemperatureMin) / customTemperatureStep);
    }

    void quickTemperature() {
        backPanel("Set temperature");
        text(root, "Autosave", 380, 26, &lv_font_montserrat_14, muted);
        programField({14, 89, 452, 138}, "Target temperature", 0, maxTemperatureStep(),
                     Action::setTemperature, ui.customTemperature_, ui.temperatureSlider_);
        const Filament fallback{{}, cycle.settings.targetCelsius()};
        ui.updateCustom(context.draft ? *context.draft : fallback, cycle.settings.fahrenheit);
    }

    void customSettings(bool named) {
        backPanel(named ? "Edit preset" : "Custom drying");
        if (named) button({326, 12, 140, 44}, "Name preset", Action::confirm, true);
        else text(root, "Autosave", 380, 26, &lv_font_montserrat_14, muted);
        const Filament fallback{{}, cycle.settings.customTemperature, cycle.settings.customMinutes, cycle.settings.customHumidity, cycle.settings.customHumidityHoldMinutes};
        const auto& draft = context.draft ? *context.draft : fallback;
        button({14, 65, 222, 43}, "Timed drying", Action::timedMode, draft.humidity == 0);
        button({244, 65, 222, 43}, "Humidity drying", Action::humidityMode, draft.humidity != 0);
        beginList({14, 117, 452, 197});
        const int fieldHeight = !named && draft.humidity ? 61 : 93;
        const int fieldStep = fieldHeight + 6;
        const int timeY = named ? fieldStep : 0;
        if (named) programField({0, 0, 442, fieldHeight}, "Target temperature", 0, maxTemperatureStep(),
                                Action::setTemperature, ui.customTemperature_, ui.temperatureSlider_);
        const char* timeLabel = draft.humidity ? "Maximum duration" : (cycle.cycleExists() ? "Total drying time" : "Drying time");
        auto* timeField = panel(root, {0, timeY, 442, fieldHeight}, card, 12);
        bind(timeField, Action::chooseDuration);
        lv_obj_align(text(timeField, timeLabel, 0, 0), LV_ALIGN_LEFT_MID, 16, 0);
        ui.customTime_ = text(timeField, "", 0, 0, &lv_font_montserrat_24, accent);
        lv_obj_align(ui.customTime_, LV_ALIGN_RIGHT_MID, -48, 0);
        lv_obj_align(text(timeField, LV_SYMBOL_RIGHT, 0, 0), LV_ALIGN_RIGHT_MID, -16, 0);
        if (draft.humidity) {
            programField({0, timeY + fieldStep, 442, fieldHeight}, "Humidity target", 1, 99,
                         Action::setHumidity, ui.customHumidity_, ui.humiditySlider_);
            programField({0, timeY + fieldStep * 2, 442, fieldHeight}, "Time near goal (+2% RH)", 0,
                         customTimeMaxMinutes / customTimeStepMinutes - 1,
                         Action::setHumidityHold, ui.humidityHoldLabel_, ui.humidityHoldSlider_);
        }
        ui.updateCustom(draft, cycle.settings.fahrenheit);
    }

    void durationPicker() {
        backPanel(context.draft && context.draft->humidity ? "Maximum duration" : "Drying time");
        auto* field = panel(root, {14, 72, 452, 95}, card, 12);
        button({10, 20, 98, 56}, "-30 min", Action::shorterTime, false, field);
        button({344, 20, 98, 56}, "+30 min", Action::longerTime, false, field);
        ui.customTime_ = text(field, "", 0, 0, &lv_font_montserrat_24, accent);
        lv_obj_center(ui.customTime_);
        static constexpr const char* labels[]{"8 h", "24 h", "48 h", "72 h", "96 h"};
        static constexpr Action choices[]{Action::time8h, Action::time24h, Action::time48h,
                                          Action::time72h, Action::time96h};
        for (int i = 0; i < 5; ++i) button({14 + 92 * i, 186, 84, 55}, labels[i], choices[i]);
        button({14, 259, 452, 49}, "Done", Action::back, true);
        if (context.draft) ui.updateCustom(*context.draft, cycle.settings.fahrenheit);
    }

    void nameProfile() {
        backPanel("Save preset");
        button({355, 12, 111, 44}, "Save", Action::continueProfile, true);
        ui.nameInput_ = lv_textarea_create(root);
        auto* name = ui.nameInput_;
        lv_obj_set_pos(name, 14, 67);
        lv_obj_set_size(name, context.editingProfile ? 322 : 452, 48);
        lv_obj_set_style_bg_color(name, lv_color_hex(card), 0);
        lv_obj_set_style_bg_opa(name, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(name, 8, 0);
        lv_obj_set_style_text_color(name, lv_color_hex(ink), 0);
        lv_obj_set_style_border_color(name, lv_color_hex(accent), 0);
        lv_obj_set_style_border_width(name, 1, 0);
        lv_obj_set_style_pad_all(name, 12, 0);
        lv_textarea_set_one_line(name, true);
        lv_textarea_set_max_length(name, profileNameLength);
        lv_textarea_set_accepted_chars(name, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 +_-./()");
        lv_textarea_set_placeholder_text(name, "Preset name");
        if (context.draft) lv_textarea_set_text(name, context.draft->name);
        if (context.editingProfile) button({346, 67, 120, 48}, "Delete", Action::deleteProfile);
        if (context.draft) {
            char temp[24], time[24], summary[72];
            targetTemperature(temp, context.draft->temperature, cycle.settings.fahrenheit);
            duration(time, context.draft->minutes * 60);
            if (context.draft->humidity) {
                lv_snprintf(summary, sizeof summary, "%s   %s max   %u%% RH", temp, time, context.draft->humidity);
            } else {
                lv_snprintf(summary, sizeof summary, "%s   %s", temp, time);
            }
            ui.nameSummary_ = text(root, summary, 15, 124, &lv_font_montserrat_14, muted);
        }

        auto* keys = lv_keyboard_create(root);
        lv_obj_set_size(keys, 480, 171);
        lv_obj_align(keys, LV_ALIGN_BOTTOM_MID, 0, 0);
        lv_obj_set_style_bg_color(keys, lv_color_hex(rail), 0);
        lv_obj_set_style_pad_all(keys, 4, 0);
        lv_obj_set_style_pad_row(keys, 4, 0);
        lv_obj_set_style_pad_column(keys, 4, 0);
        lv_obj_set_style_bg_color(keys, lv_color_hex(inactive), LV_PART_ITEMS);
        lv_obj_set_style_bg_opa(keys, LV_OPA_COVER, LV_PART_ITEMS);
        lv_obj_set_style_radius(keys, 6, LV_PART_ITEMS);
        lv_obj_set_style_text_color(keys, lv_color_hex(ink), LV_PART_ITEMS);
        lv_keyboard_set_textarea(keys, name);
        lv_obj_set_user_data(keys, reinterpret_cast<void*>(static_cast<std::uintptr_t>(Action::continueProfile)));
        lv_obj_add_event_cb(keys, Ui::clicked, LV_EVENT_READY, &ui);
    }

    void readout(bool diagnostic) {
        backPanel(diagnostic ? "Diagnostics" : "Chamber");
        ui.chamber_ = reading({14, 73, 219, 78}, "Chamber temperature");
        ui.humidity_ = reading({247, 73, 219, 78}, "Relative humidity");
        ui.thermistor_ = reading({14, 160, 219, 78}, "Heater temperature");
        if (diagnostic) {
            button({247, 160, 219, 78}, "Full self-test", Action::allTests, true);
            button({14, 248, 219, 58}, "Component tests", static_cast<Action>(static_cast<unsigned>(Action::testBase) + SelfTest::count));
            // The drying graph stays available from Home and the Chamber screen.
            button({247, 248, 219, 58}, "Manual control", Action::manualControl);
        } else {
            ui.time_ = reading({247, 160, 219, 78}, cycle.nonStop() ? "Non-stop elapsed" : "Time remaining");
            if (cycle.cycleExists() || (context.history && context.history->size())) button({14, 248, 452, 46}, "Drying graph", Action::graph);
            if (cycle.nonStop()) return;
            panel(root, {14, 306, 452, 7}, card, 3);
            ui.progress_ = panel(root, {14, 306, 0, 7}, accent, 3);
        }
    }

    void tests() {
        backPanel("Component tests");
        for (unsigned i = 0; i < SelfTest::count; ++i) {
            const auto index = static_cast<int>(i);
            auto* entry = panel(root, {14 + (index % 2) * 228, 68 + (index / 2) * 44, 222, 39}, card, 7);
            bind(entry, static_cast<Action>(static_cast<unsigned>(Action::testBase) + i));
            lv_obj_align(text(entry, testNames[i], 0, 0, &lv_font_montserrat_14), LV_ALIGN_LEFT_MID, 8, 0);
            ui.testRows_[i] = text(entry, "", 0, 0, &lv_font_montserrat_14, accent);
            lv_obj_align(ui.testRows_[i], LV_ALIGN_RIGHT_MID, -7, 0);
        }
        ui.testPrompt_ = text(root, "Select a component to test.", 14, 247, &lv_font_montserrat_14, muted, 452);
        ui.testYes_ = button({242, 275, 109, 39}, "Yes", Action::testPassed, true);
        ui.testNo_ = button({357, 275, 109, 39}, "No", Action::testFailed);
        if (context.test) ui.updateTest(*context.test);
    }

    void manualControl() {
        backPanel("Manual control");
        constexpr const char* names[]{"Fan", "Spool motor", "Vents"};
        constexpr Action pages[]{Action::manualFanPage, Action::manualSpoolPage, Action::manualVentsPage};
        for (unsigned i = 0; i < 3; ++i) {
            const auto index = static_cast<int>(i);
            auto* entry = panel(root, {14 + (index % 2) * 228, 68 + (index / 2) * 44, 222, 39}, card, 7);
            bind(entry, pages[i]);
            lv_obj_align(text(entry, names[i], 0, 0, &lv_font_montserrat_14), LV_ALIGN_LEFT_MID, 8, 0);
            ui.manualRows_[i] = text(entry, "", 0, 0, &lv_font_montserrat_14, accent);
            lv_obj_align(ui.manualRows_[i], LV_ALIGN_RIGHT_MID, -7, 0);
        }
        text(root, "Lid detection is bypassed, so keep clear of the spool. The fan, spool and vents keep "
             "running between these pages. Leaving Manual control stops them and closes the vents.",
             14, 163, &lv_font_montserrat_14, muted, 452);
        if (context.manual) ui.updateManual(*context.manual);
    }

    // A status line with two or three large buttons, shared by the fan and spool pages.
    lv_obj_t* manualStatusCard() {
        auto* field = panel(root, {14, 68, 452, 100}, card, 10);
        text(field, "Status", 14, 12);
        return field;
    }

    lv_obj_t* manualSpeedCard(int steps, int value, Action action) {
        auto* field = panel(root, {14, 176, 452, 76}, card, 10);
        text(field, "Speed", 14, 12);
        slider(field, {24, 50, 404, 10}, 0, steps, value, action);
        return field;
    }

    // One live sensor reading at the bottom of the fan and spool pages.
    lv_obj_t* manualSensorCard(const char* caption) {
        auto* field = panel(root, {14, 260, 452, 48}, card, 10);
        lv_obj_align(text(field, caption, 0, 0, &lv_font_montserrat_14, muted), LV_ALIGN_LEFT_MID, 14, 0);
        auto* value = text(field, "--", 0, 0, &lv_font_montserrat_16, accent);
        lv_obj_align(value, LV_ALIGN_RIGHT_MID, -14, 0);
        return value;
    }

    lv_obj_t* statusLabel(lv_obj_t* parent) {
        auto* label = text(parent, "", 0, 0, &lv_font_montserrat_16, accent);
        lv_obj_align(label, LV_ALIGN_TOP_RIGHT, -14, 12);
        return label;
    }

    void manualFan() {
        backPanel("Fan");
        const auto* manual = context.manual;
        auto* status = manualStatusCard();
        ui.fanStatus_ = statusLabel(status);
        button({10, 42, 211, 48}, "On", Action::manualFanOn, manual && manual->fanRequested(), status);
        button({231, 42, 211, 48}, "Off", Action::manualFanOff, false, status);
        const auto duty = manual ? manual->fanDuty() : 90u;
        auto* speed = manualSpeedCard(
            static_cast<int>((ManualControl::maxFanDuty - ManualControl::minFanDuty) / ManualControl::fanDutyStep),
            static_cast<int>((duty - ManualControl::minFanDuty) / ManualControl::fanDutyStep), Action::manualFanSpeed);
        ui.fanSpeed_ = statusLabel(speed);
        ui.fanRpm_ = manualSensorCard("Measured speed (tachometer)");
        if (manual) ui.updateManual(*manual);
    }

    void manualSpool() {
        backPanel("Spool motor");
        const auto* manual = context.manual;
        const auto command = manual ? manual->spoolCommand() : SpoolCommand::stop;
        auto* status = manualStatusCard();
        ui.spoolStatus_ = statusLabel(status);
        button({10, 42, 140, 48}, LV_SYMBOL_LEFT "  Reverse", Action::spoolReverse,
               command == SpoolCommand::reverse, status);
        button({156, 42, 140, 48}, LV_SYMBOL_STOP "  Stop", Action::spoolStop, false, status);
        button({302, 42, 140, 48}, "Forward  " LV_SYMBOL_RIGHT, Action::spoolForward,
               command == SpoolCommand::forward, status);
        const auto limit = cycle.settings.rotationLimit();
        const auto value = manual ? manual->speed() : maxRotationSpeed;
        auto* speed = manualSpeedCard(static_cast<int>((limit - minRotationSpeed) / rotationSpeedStep),
            static_cast<int>(((value > limit ? limit : value) - minRotationSpeed) / rotationSpeedStep), Action::manualSpeed);
        ui.spoolSpeed_ = statusLabel(speed);
        // Lid detection is bypassed here, so show the sensor instead.
        ui.lidState_ = manualSensorCard("Lid sensor (detection bypassed)");
        if (manual) ui.updateManual(*manual);
    }

    void manualVents() {
        backPanel("Vents");
        const auto* manual = context.manual;
        // Channel 1 (exhaust) is the back vent and channel 2 (inlet) the bottom vent, as checked on
        // a physical dryer.
        constexpr const char* names[]{"Back vent", "Bottom vent"};
        constexpr Action actions[][2]{{Action::exhaustOpen, Action::exhaustClose},
                                      {Action::inletOpen, Action::inletClose}};
        for (unsigned i = 0; i < 2; ++i) {
            const bool selected = manual && manual->ventMask() == 1u << i;
            const auto target = selected ? manual->ventTarget() : VentTarget::hold;
            auto* field = panel(root, {14, 68 + static_cast<int>(i) * 124, 452, 116}, card, 10);
            text(field, names[i], 14, 10);
            ui.ventStatus_[i] = text(field, "", 0, 0, &lv_font_montserrat_16, accent);
            lv_obj_align(ui.ventStatus_[i], LV_ALIGN_TOP_RIGHT, -14, 10);
            ui.ventDetail_[i] = text(field, "", 14, 34, &lv_font_montserrat_14, muted);
            button({10, 58, 211, 48}, "Open", actions[i][0], target == VentTarget::open, field);
            button({231, 58, 211, 48}, "Close", actions[i][1], target == VentTarget::closed, field);
        }
        if (manual) ui.updateManual(*manual);
    }

    void graph() {
        backPanel("Drying graph");
        const auto& colors = palette->graph;
        text(root, "Chamber", 39, 67, &lv_font_montserrat_14, colors[0]);
        text(root, "Heater", 200, 67, &lv_font_montserrat_14, colors[1]);
        text(root, "Humidity", 350, 67, &lv_font_montserrat_14, colors[2]);
        text(root, cycle.settings.fahrenheit ? "°F" : "°C", 15, 87, &lv_font_montserrat_14, muted);
        text(root, "%RH", 428, 87, &lv_font_montserrat_14, muted);
        ui.chart_ = lv_chart_create(root);
        auto* chart = ui.chart_;
        lv_obj_set_pos(chart, 54, 113);
        lv_obj_set_size(chart, 366, 153);
        lv_obj_set_style_bg_color(chart, lv_color_hex(card), 0);
        lv_obj_set_style_border_width(chart, 0, 0);
        lv_obj_set_style_line_color(chart, lv_color_hex(inactive), 0);
        lv_obj_set_style_line_width(chart, 1, 0);
        lv_obj_set_style_text_color(chart, lv_color_hex(muted), LV_PART_TICKS);
        lv_obj_set_style_text_font(chart, &lv_font_montserrat_14, LV_PART_TICKS);
        lv_obj_set_style_line_width(chart, 2, LV_PART_ITEMS);
        lv_obj_set_style_size(chart, 3, LV_PART_INDICATOR);
        lv_chart_set_type(chart, LV_CHART_TYPE_LINE);
        lv_chart_set_range(chart, LV_CHART_AXIS_PRIMARY_Y, cycle.settings.fahrenheit ? 32 : 0,
                           cycle.settings.fahrenheit ? 230 : 110);
        lv_chart_set_range(chart, LV_CHART_AXIS_SECONDARY_Y, 0, 100);
        lv_chart_set_axis_tick(chart, LV_CHART_AXIS_PRIMARY_Y, 5, 0, 6, 1, true, 45);
        lv_chart_set_axis_tick(chart, LV_CHART_AXIS_SECONDARY_Y, 5, 0, 6, 1, true, 45);
        for (unsigned i = 0; i < 3; ++i) {
            ui.series_[i] = lv_chart_add_series(chart, lv_color_hex(colors[i]),
                                               i == 2 ? LV_CHART_AXIS_SECONDARY_Y : LV_CHART_AXIS_PRIMARY_Y);
        }
        ui.chartSpan_ = text(root, "", 15, 284, &lv_font_montserrat_16, muted);
        if (context.history) ui.updateChart(*context.history, cycle.settings.fahrenheit);
    }

    void errors() {
        backPanel("Error log");
        if (!context.faults || !context.faults->size()) {
            text(root, "No errors recorded.", 26, 86, &lv_font_montserrat_16, muted);
            return;
        }
        const auto& history = *context.faults;
        const auto count = history.size();
        const auto offset = context.logOffset;
        if (count > faultRowsPerPage) {
            char position[16];
            lv_snprintf(position, sizeof position, "%u / %u", offset / faultRowsPerPage + 1, (count + faultRowsPerPage - 1) / faultRowsPerPage);
            if (offset) button({306, 12, 42, 44}, LV_SYMBOL_LEFT, Action::previousLog);
            auto* number = text(root, position, 0, 0, &lv_font_montserrat_16, muted);
            lv_obj_align(number, LV_ALIGN_TOP_RIGHT, -66, 24);
            if (offset + faultRowsPerPage < count) button({424, 12, 42, 44}, LV_SYMBOL_RIGHT, Action::nextLog);
        }
        for (unsigned row = 0; row < faultRowsPerPage && offset + row < count; ++row) {
            const auto index = offset + row;
            auto* entry = panel(root, {14, 65 + static_cast<int>(row) * 82, 452, 76}, card, 9);
            const auto reason = history.code(index);
            const char* message = reason == Notice::thermostat ? "P03  Bimetal thermostat may have opened." : faultMessage(reason);
            text(entry, message, 12, 10, &lv_font_montserrat_14, ink, 424);
            if (history.heaterTenths(index) != FaultHistory::noTemperature) {
                char value[24];
                temperature(value, history.heaterTenths(index) * 10, cycle.settings.fahrenheit, true);
                text(entry, "Heater at error", 12, 51, &lv_font_montserrat_14, muted);
                text(entry, value, 130, 51, &lv_font_montserrat_14, muted);
            }
        }
    }

    void about() {
        backPanel("About");
        panel(root, {14, 67, 452, 237}, card, 12);
        text(root, "ELEGOO H1 HT", 29, 92, &lv_font_montserrat_24);
        // The build number gets its own line so it stays clear of the QR code.
        text(root, "SPA001-MB V1.2  /  Beta " H1_VERSION, 30, 126, &lv_font_montserrat_14, muted);
        text(root, "Build " H1_BUILD, 30, 144, &lv_font_montserrat_14, muted);
        text(root, "Made by Lukas Hilverda", 30, 176, &lv_font_montserrat_16);
        text(root, "lukashilverda.nl", 30, 232, &lv_font_montserrat_14, muted);
        text(root, "github.com/lukashilverda/\nelegoo-h1-ht-custom-firmware", 30, 250, &lv_font_montserrat_14, muted);
        auto* quietZone = panel(root, {286, 101, 164, 164}, 0xffffff, 4);
        auto* qr = lv_qrcode_create(quietZone, 134, lv_color_black(), lv_color_white());
        lv_obj_center(qr);
        lv_qrcode_update(qr, repositoryUrl, sizeof repositoryUrl - 1);
    }

    void soundSettings() {
        backPanel("Beeper");
        auto* volume = panel(root, {14, 67, 452, 69}, card, 9);
        text(volume, "Volume", 13, 26);
        slider(volume, {112, 31, 249, 9}, 0, 10, static_cast<int>(cycle.settings.volume / 10), Action::volume);
        ui.volumeLabel_ = text(volume, "", 380, 26);
        ui.updateVolume(cycle.settings.volume);
        constexpr const char* captions[]{"Startup", "Cycle start", "Cycle stop / finish", "Errors"};
        constexpr unsigned masks[]{soundBoot, soundStart, soundStop, soundError};
        for (unsigned i = 0; i < 4; ++i) {
            const int x = 14 + static_cast<int>(i % 2) * 232;
            const int y = 146 + static_cast<int>(i / 2) * 78;
            auto* item = panel(root, {x, y, 220, 67}, card, 9);
            bind(item, static_cast<Action>(static_cast<unsigned>(Action::soundBoot) + i));
            text(item, captions[i], 11, 11, &lv_font_montserrat_16);
            const bool enabled = (cycle.settings.soundMask & masks[i]) != 0;
            text(item, enabled ? "On" : "Off", 11, 38, &lv_font_montserrat_14, enabled ? accent : muted);
        }
    }

    void sleepSettings() {
        backPanel("Display");
        auto* field = panel(root, {14, 88, 452, 134}, card, 10);
        text(field, "Turn off after inactivity", 14, 14);
        slider(field, {30, 67, 391, 10}, 0, 4, static_cast<int>(cycle.settings.displayTimeout), Action::displayTimeout);
        for (unsigned i = 0; i < sleepMinutes.size(); ++i) {
            auto* label = text(field, sleepNames[i], 0, 95, &lv_font_montserrat_14, muted);
            lv_obj_align(label, LV_ALIGN_TOP_MID, static_cast<lv_coord_t>(-195 + static_cast<int>(i) * 98), 95);
        }
        auto* theme = panel(root, {14, 230, 452, 80}, card, 10);
        lv_obj_align(text(theme, "Theme", 0, 0), LV_ALIGN_LEFT_MID, 14, 0);
        button({118, 16, 100, 48}, "Default", Action::themeDefault, cycle.settings.theme == 0, theme);
        button({226, 16, 100, 48}, "Amber", Action::themeAmber, cycle.settings.theme == 1, theme);
        button({334, 16, 100, 48}, "Jade", Action::themeJade, cycle.settings.theme == 2, theme);
    }

    void error(const char* title, const char* message, bool coolFan = false) {
        outline(panel(root, {38, 33, 404, 254}, rail, 4), amber, 2);
        text(root, title, 58, 54, &lv_font_montserrat_24, amber);
        text(root, message, 58, 99, &lv_font_montserrat_16, ink, 361);
        button({58, 224, 105, 44}, "Error log", Action::faultLog);
        // Manual fan stays: after P03 it is how the user cools the heater.
        if (coolFan) button({171, 224, 126, 44}, "Manual fan", Action::coolFan);
        button({304, 224, 116, 44}, "OK", Action::confirm, true);
    }

    lv_obj_t* modal(const char* title, const char* message, const char* confirm, const char* cancel = nullptr) {
        outline(panel(root, {52, 48, 376, 223}, rail, 4));
        text(root, title, 74, 70, &lv_font_montserrat_24);
        auto* body = text(root, message, 74, 112, &lv_font_montserrat_16, ink, 331);
        if (cancel) button({161, 209, 115, 45}, cancel, Action::back);
        button({289, 209, 116, 45}, confirm, Action::confirm, true);
        return body;
    }

    void startWarning() {
        outline(panel(root, {52, 30, 376, 260}, rail, 4));
        text(root, cycle.nonStop() ? "Start non-stop drying?" : "Before you start", 74, 51, &lv_font_montserrat_24);
        text(root, cycle.nonStop() ? "No timer or humidity stop. Supervise the dryer and stop it manually. No restart after power loss." :
             "Secure the end of the filament to prevent tangling during rotation.",
             74, 92, &lv_font_montserrat_16, ink, 332);
        // Asks to close the lid only while it is open; updateLid keeps it current.
        ui.startSecure_ = cycle.nonStop() && cycle.settings.rotation != Rotation::off;
        ui.startLidNote_ = text(root, "", 74, 188, &lv_font_montserrat_14, amber, 332);
        ui.updateLid(true);
        button({161, 227, 115, 45}, "Cancel", Action::back);
        button({289, 227, 116, 45}, "Start", Action::confirm, true);
    }
};

void Ui::clicked(lv_event_t* event) {
    auto& self = *static_cast<Ui*>(lv_event_get_user_data(event));
    const auto action = reinterpret_cast<std::uintptr_t>(lv_obj_get_user_data(lv_event_get_target(event)));
    if (lv_event_get_code(event) == LV_EVENT_VALUE_CHANGED) {
        self.sliderValue_ = static_cast<unsigned>(lv_slider_get_value(lv_event_get_target(event)));
    }
    self.action_ = static_cast<Action>(action);
}

Action Ui::takeAction() {
    const auto action = action_;
    action_ = Action::none;
    return action;
}

void Ui::setTheme(unsigned) {
    // This build has one look (see Palette). Rebuild the screen so a call still redraws it.
    selectedTab_ = Action::none;
}
void Ui::selectTab(Action action) {
    for (unsigned i = 0; i < 3; ++i) {
        const auto destination = tabs[i].action;
        if ((destination == selectedTab_) == (destination == action)) continue;
        auto* tab = tabs_[i];
        const bool selected = destination == action;
        lv_obj_set_style_bg_color(tab, lv_color_hex(selected ? card : rail), 0);
        const auto color = lv_color_hex(selected ? accent : muted);
        lv_obj_set_style_text_color(lv_obj_get_child(tab, 0), color, 0);
    }
    selectedTab_ = action;
}

lv_coord_t* Ui::savedScroll() {
    switch (page_) {
    case Page::options: return &optionsScroll_;
    case Page::settings: return &settingsScroll_;
    case Page::experimental: return &experimentalScroll_;
    case Page::presets: return &profileScroll_[namedProfiles_ ? 1 : 0];
    default: return nullptr;
    }
}

void Ui::show(Page page, const Cycle& cycle, const UiContext& context) {
    auto* previous = lv_scr_act();
    const auto destination = navigationFor(page);
    const bool keepShell = selectedTab_ != Action::none && destination != Action::none;
    if (keepShell && destination == selectedTab_) {
        if (page == Page::options && optionsEditable_ == cycle.optionsEditable() &&
            optionsRunning_ == cycle.running()) return;
    }

    if (auto* position = savedScroll(); list_ && position) *position = lv_obj_get_scroll_y(list_);
    list_ = nullptr;
    namedProfiles_ = context.namedProfiles;
    if (keepShell) {
        lv_obj_clean(content_);
    } else {
        // Release the previous page's widgets before allocating the next page on the MCU.
        if (previous) lv_obj_clean(previous);
        screen_ = panel(nullptr, {0, 0, 480, 320}, background);
        content_ = screen_;
        selectedTab_ = Action::none;
        if (destination != Action::none) {
            ScreenBuilder navigation{*this, screen_, cycle};
            navigation.navigation();
            content_ = panel(screen_, {static_cast<int>((480 + railWidth - mainWidth) / 2), 0, mainWidth, 320}, background);
        }
    }
    if (destination != Action::none) selectTab(destination);
    chamber_ = humidity_ = thermistor_ = time_ = progress_ = startLidNote_ = nullptr;
    homeState_ = -1;
    digits_[0] = digits_[1] = digits_[2] = digits_[3] = colon_ = spoolRotor_ = nullptr;
    spoolTurning_ = false;
    temperatureSlider_ = fanValue_ = rotationValue_ = lid_ = manualFan_ = nullptr;
    filamentReminder_ = nullptr;
    humidityHoldSlider_ = humidityHoldLabel_ = nullptr;
    customTemperature_ = customTime_ = customHumidity_ = humiditySlider_ = nameInput_ = nameSummary_ = volumeLabel_ = nullptr;
    testPrompt_ = testYes_ = testNo_ = chart_ = chartSpan_ = nullptr;
    fanStatus_ = fanSpeed_ = spoolStatus_ = spoolSpeed_ = ventStatus_[0] = ventStatus_[1] = nullptr;
    manualRows_[0] = manualRows_[1] = manualRows_[2] = nullptr;
    fanRpm_ = lidState_ = ventDetail_[0] = ventDetail_[1] = nullptr;
    uartMessages_ = nullptr;
    powerOnMessage_ = nullptr;
    chartCount_ = chartInterval_ = 0;
    readingsCached_ = false;
    page_ = page;
    ScreenBuilder b{*this, content_, cycle, context};
    switch (page) {
    case Page::boot:
        lv_obj_center(text(screen_, "H1 HT  /  Dryer", 0, 0, &lv_font_montserrat_24, accent));
        break;
    case Page::home:
        if (cycle.cycleExists()) b.drying();
        else b.filamentGrid();
        break;
    case Page::options: b.options(); break;
    case Page::spoolRotation: b.spoolRotation(); break;
    case Page::fanControl: b.fanControl(); break;
    case Page::settings: b.settings(); break;
    case Page::presets: b.filament(); break;
    case Page::start: b.startWarning(); break;
    case Page::temperature: b.quickTemperature(); break;
    case Page::custom: b.customSettings(false); break;
    case Page::durationPicker: b.durationPicker(); break;
    case Page::profileProgram: b.customSettings(true); break;
    case Page::profileName: b.nameProfile(); break;
    case Page::deleteProfile:
        b.modal("Delete preset?", context.deletingPowerOnProfile ? "This also turns off automatic startup." :
                "Remove this filament preset.",
                "Delete", "Cancel");
        break;
    case Page::profileLimit:
        b.modal("Preset list full", "All eight slots are in use. Delete a preset in My profiles to make room.", "OK");
        break;
    case Page::units:
        b.backPanel("Temperature unit");
        b.button({32, 90, 199, 73}, "Celsius  °C", Action::celsius, !cycle.settings.fahrenheit);
        b.button({249, 90, 199, 73}, "Fahrenheit  °F", Action::fahrenheit, cycle.settings.fahrenheit);
        break;
    case Page::about: b.about(); break;
    case Page::reset:
        b.modal("Factory reset", "Restore default options and clear the saved cycle?", "Reset", "Cancel");
        break;
    case Page::stop:
        b.modal("Stop cycle?", cycle.nonStop() ? "Non-stop drying will turn off." : "The remaining time will be cleared.",
                "Stop", "Cancel");
        break;
    case Page::finished: {
        const auto completion = cycle.completion();
        const char* message = completion == Completion::humidity ? "Humidity stayed near or below the goal for the required time." :
                              completion == Completion::humidityTimeLimit && cycle.settings.humidityHoldMinutes() ?
                                  "Maximum time reached before the humidity hold completed." :
                              "The selected drying time has elapsed.";
        char summary[144];
        lv_snprintf(summary, sizeof summary, "%s\nAt chamber temperature: %u min.", message, cycle.effectiveSeconds() / 60);
        b.modal("Cycle finished", summary, "Done");
        break;
    }
    case Page::fault:
        b.error("Cycle paused", faultMessage(cycle.notice()), cycle.notice() == Notice::thermostat);
        break;
    case Page::lid:
        if (cycle.waitingForLid()) {
            b.modal("Lid open", "Drying is paused. Close the lid to resume automatically.", "Stop cycle");
        } else {
            b.modal("Lid open", "Close the lid before starting or resuming a cycle.", "OK");
        }
        break;
    case Page::powerOnSettings: b.powerOnSettings(); break;
    case Page::powerOnWait:
        powerOnMessage_ = b.modal("Automatic startup", "", "Cancel");
        powerOnProgram_ = profileName(cycle.powerOnProgramProfile(), cycle.settings);
        powerOnSeconds_ = powerOnCountdownSeconds + 1;
        updatePowerOnCountdown(powerOnCountdownSeconds);
        break;
    case Page::diagnostics: b.readout(true); break;
    case Page::experimental: b.experimental(); break;
    case Page::uartMessages: {
        b.backPanel("UART messages");
        auto* messages = panel(screen_, {14, 72, 452, 232}, card, 9);
        scrollList(messages);
        uartMessages_ = text(messages, cycle.settings.uartEnabled ? "Waiting for a message" : "UART is off.",
                             14, 14, &lv_font_montserrat_16, ink, 424);
        lv_obj_set_style_text_line_space(uartMessages_, 6, 0);
        break;
    }
    case Page::uartRestart: {
        const bool enabling = !cycle.settings.uartEnabled;
        b.modal(enabling ? "Enable UART?" : "Disable UART?",
                cycle.cycleExists() ? "The dryer will restart. You can resume the saved cycle after the restart." :
                                      "The dryer will restart to apply this setting.",
                "Restart", "Cancel");
        break;
    }
    case Page::chamber: b.readout(false); break;
    case Page::selfTest: b.tests(); break;
    case Page::manualControl: b.manualControl(); break;
    case Page::manualFan: b.manualFan(); break;
    case Page::manualSpool: b.manualSpool(); break;
    case Page::manualVents: b.manualVents(); break;
    case Page::testUnavailable:
        b.modal("Test unavailable", "Stop the active cycle before starting a self-test.", "OK");
        break;
    case Page::manualUnavailable:
        b.modal("Manual control unavailable", "Stop the active cycle before using manual control.", "OK");
        break;
    case Page::graph: b.graph(); break;
    case Page::faultLog: b.errors(); break;
    case Page::sound: b.soundSettings(); break;
    case Page::display: b.sleepSettings(); break;
    case Page::temperatureLimit:
        b.backPanel("Temperature limit");
        text(screen_, "Maximum drying temperature", 18, 92, &lv_font_montserrat_16);
        text(screen_, cycle.settings.highTemperature ? "100 °C" : "85 °C", 18, 127, &lv_font_montserrat_24, accent);
        if (!cycle.cycleExists()) {
            b.button({18, 185, 264, 54}, cycle.settings.highTemperature ? "Restore 85 °C limit" : "Unlock up to 100 °C",
                     Action::changeLimit);
        }
        break;
    case Page::unlock:
        panel(screen_, {38, 33, 404, 254}, rail, 12);
        text(screen_, "High temperature warning", 58, 54, &lv_font_montserrat_24, amber);
        text(screen_, "Temperatures above 85 °C can damage filament, spools or dryer parts. Check material and spool ratings before use. The limit returns to 85 °C after restart.",
             58, 99, &lv_font_montserrat_16, ink, 361);
        b.button({171, 224, 126, 44}, "Cancel", Action::back);
        b.button({304, 224, 116, 44}, "Unlock", Action::confirm, true);
        break;
    case Page::recovery: {
        char time[24], message[96];
        duration(time, cycle.seconds());
        lv_snprintf(message, sizeof message, "%s cycle with %s remaining.",
                      profileName(cycle.settings.profile, cycle.settings), time);
        b.modal("Resume saved cycle?", message, "Resume", "Discard");
        break;
    }
    case Page::waitForSensors:
        b.modal("Sensors unavailable", "Wait for a valid chamber and thermistor reading, then try again.", "OK");
        break;
    case Page::storageError:
        b.error("Storage error", faultMessage(Notice::storage));
        break;
    case Page::controlUnavailable:
        b.error("Start unavailable", faultMessage(Notice::controller));
        break;
    case Page::tooHot:
        b.error("Temperature limit", faultMessage(Notice::overTemperature));
        break;
    }
    if (previous != screen_) {
        lv_scr_load(screen_);
        if (previous) lv_obj_del(previous);
    }
    if (const auto* position = savedScroll(); list_ && position && *position) {
        lv_obj_update_layout(screen_);
        lv_obj_scroll_to_y(list_, *position, LV_ANIM_OFF);
    }
}

const char* Ui::profileNameDraft() const {
    return nameInput_ ? lv_textarea_get_text(nameInput_) : "";
}

void Ui::showMissingProfileName() {
    if (!nameSummary_) return;
    replace(nameSummary_, "Enter a preset name.");
    lv_obj_set_style_text_color(nameSummary_, lv_color_hex(amber), 0);
}

void Ui::updateUartMessages(const char* messages) {
    if (!uartMessages_ || !*messages) return;
    auto* list = lv_obj_get_parent(uartMessages_);
    const bool atBottom = lv_obj_get_scroll_bottom(list) <= 0;
    replace(uartMessages_, messages);
    lv_obj_update_layout(list);
    if (atBottom) lv_obj_scroll_to_y(list, lv_obj_get_scroll_y(list) + lv_obj_get_scroll_bottom(list), LV_ANIM_OFF);
}

void Ui::updateCustom(const Filament& draft, bool fahrenheit) {
    char value[24];
    if (temperatureSlider_) {
        lv_slider_set_value(temperatureSlider_, static_cast<int>((draft.temperature - customTemperatureMin) / customTemperatureStep), LV_ANIM_OFF);
        targetTemperature(value, draft.temperature, fahrenheit);
        replace(customTemperature_, value);
    }
    if (customTime_) {
        duration(value, draft.minutes * 60);
        replace(customTime_, value);
    }
    if (humidityHoldSlider_) {
        const int steps = static_cast<int>(draft.minutes / customTimeStepMinutes) - 1;
        lv_slider_set_range(humidityHoldSlider_, 0, steps ? steps : 1);
        if (steps) lv_obj_clear_state(humidityHoldSlider_, LV_STATE_DISABLED);
        else lv_obj_add_state(humidityHoldSlider_, LV_STATE_DISABLED);
        lv_slider_set_value(humidityHoldSlider_, static_cast<int>(draft.humidityHoldMinutes / customTimeStepMinutes), LV_ANIM_OFF);
        if (draft.humidityHoldMinutes) duration(value, draft.humidityHoldMinutes * 60);
        else lv_snprintf(value, sizeof value, "No early stop");
        replace(humidityHoldLabel_, value);
    }
    if (humiditySlider_) {
        lv_slider_set_value(humiditySlider_, static_cast<int>(draft.humidity), LV_ANIM_OFF);
        lv_snprintf(value, sizeof value, "%u%% RH", draft.humidity);
        replace(customHumidity_, value);
    }
}

void Ui::updateVolume(unsigned volume) {
    char value[8];
    lv_snprintf(value, sizeof value, "%u%%", volume);
    replace(volumeLabel_, value);
}

void Ui::updatePowerOnCountdown(unsigned seconds) {
    if (!powerOnMessage_ || seconds == powerOnSeconds_) return;
    powerOnSeconds_ = seconds;
    char message[112];
    if (seconds) {
        lv_snprintf(message, sizeof message, "Starting program \"%s\" in %u %s.",
                    powerOnProgram_, seconds, seconds == 1 ? "second" : "seconds");
    } else {
        lv_snprintf(message, sizeof message, "Waiting to start \"%s\". Close the lid and wait for the sensors.",
                    powerOnProgram_);
    }
    replace(powerOnMessage_, message);
}

void Ui::updateTest(const SelfTest& test) {
    if (!testPrompt_) return;
    for (unsigned i = 0; i < SelfTest::count; ++i) {
        replace(testRows_[i], testStatus[static_cast<unsigned>(test.result(static_cast<TestItem>(i)))]);
    }
    const bool manual = test.active() && test.result(test.item()) == TestResult::manual;
    if (manual) {
        lv_obj_clear_flag(testYes_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(testNo_, LV_OBJ_FLAG_HIDDEN);
        replace(testPrompt_, test.item() == TestItem::buzzer ? "Did you hear three rising tones?" : "Is the spool drive turning?");
    } else {
        lv_obj_add_flag(testYes_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(testNo_, LV_OBJ_FLAG_HIDDEN);
        replace(testPrompt_, test.active() ? "Lid detection bypassed during testing. Keep clear." :
                (*test.detail() ? test.detail() : "Select a component to test again."));
    }
}

void Ui::updateManual(const ManualControl& manual) {
    char line[48];
    constexpr const char* fanNames[]{"Off", "Starting", "Running", "No feedback, stopped", "Stopped after 10 min"};
    const auto fan = manual.fanStatus();
    replace(fanStatus_, fanNames[static_cast<unsigned>(fan)]);
    lv_snprintf(line, sizeof line, "%u%%", manual.fanDuty());
    replace(fanSpeed_, line);
    if (fan == FanStatus::running || fan == FanStatus::starting) {
        lv_snprintf(line, sizeof line, "%s, %u%%", fanNames[static_cast<unsigned>(fan)], manual.fanDuty());
        replace(manualRows_[0], line);
    } else {
        replace(manualRows_[0], fan == FanStatus::noFeedback ? "No feedback" : fan == FanStatus::timedOut ? "Stopped" : "Off");
    }

    lv_snprintf(line, sizeof line, "%u%%", manual.speed());
    replace(spoolSpeed_, line);
    const bool reverse = manual.spoolCommand() == SpoolCommand::reverse;
    switch (manual.spoolStatus()) {
    case SpoolStatus::stopped:
        replace(spoolStatus_, "Stopped");
        replace(manualRows_[1], "Stopped");
        break;
    case SpoolStatus::turning:
        replace(spoolStatus_, reverse ? "Turning in reverse" : "Turning forward");
        lv_snprintf(line, sizeof line, "%s, %u%%", reverse ? "Reverse" : "Forward", manual.speed());
        replace(manualRows_[1], line);
        break;
    case SpoolStatus::timedOut:
        replace(spoolStatus_, "Stopped after 10 min");
        replace(manualRows_[1], "Stopped");
        break;
    }

    constexpr const char* ventNames[]{"Closed", "Not closed", "Moving", "Open", "Failed to move"};
    VentStatus vents[2];
    for (unsigned i = 0; i < 2; ++i) {
        vents[i] = manual.ventStatus(i);
        replace(ventStatus_[i], ventNames[static_cast<unsigned>(vents[i])]);
    }
    const auto& readings = manual.readings();
    if (readings.fanRpm < 0) {
        replace(fanRpm_, "--");
    } else {
        lv_snprintf(line, sizeof line, "%d RPM", readings.fanRpm);
        replace(fanRpm_, line);
    }
    replace(lidState_, readings.lidOpen ? "Open" : "Closed");
    for (unsigned i = 0; i < 2; ++i) {
        const auto drive = readings.ventDrive[i];
        lv_snprintf(line, sizeof line, "Switch: %s    Motor: %s", readings.ventClosed[i] ? "closed" : "not closed",
                    drive == VentTarget::open ? "opening" : drive == VentTarget::closed ? "closing" : "off");
        replace(ventDetail_[i], line);
    }
    const bool backClosed = vents[0] == VentStatus::closed;
    const bool bottomClosed = vents[1] == VentStatus::closed;
    replace(manualRows_[2], vents[0] == VentStatus::failed || vents[1] == VentStatus::failed ? "Failed" :
                            vents[0] == VentStatus::moving || vents[1] == VentStatus::moving ? "Moving" :
                            backClosed && bottomClosed ? "Both closed" :
                            bottomClosed ? "Back open" : backClosed ? "Bottom open" : "Both open");
}

void Ui::updateChart(const History& history, bool fahrenheit) {
    if (!chart_ || (chartCount_ == history.size() && chartInterval_ == history.intervalSeconds())) return;
    chartCount_ = history.size();
    chartInterval_ = history.intervalSeconds();
    if (!chartCount_) {
        replace(chartSpan_, "No measurements for this session.");
        return;
    }
    lv_chart_set_point_count(chart_, static_cast<std::uint16_t>(chartCount_ > 1 ? chartCount_ : 2));
    for (unsigned i = 0; i < chartCount_; ++i) {
        const auto& sample = history[i];
        const std::int16_t values[]{sample.chamber, sample.heater, sample.humidity};
        for (unsigned j = 0; j < 3; ++j) {
            auto value = values[j] == ChartSample::missing ? LV_CHART_POINT_NONE :
                         (j == 2 ? (values[j] + 5) / 10 :
                          (inChosenUnit(values[j] * 10, fahrenheit) + 50) / 100);
            lv_chart_set_value_by_id(chart_, series_[j], static_cast<std::uint16_t>(i), static_cast<lv_coord_t>(value));
        }
    }
    char time[24], span[58];
    duration(time, (chartCount_ - 1) * chartInterval_);
    lv_snprintf(span, sizeof span, "Elapsed  00:00  to  %s", time);
    replace(chartSpan_, span);
    lv_chart_refresh(chart_);
}

void Ui::updateStatus(const OutputStatus& status) {
    if (!spoolRotor_ || status.spool == spoolTurning_) return;
    spoolTurning_ = status.spool;
    if (!spoolTurning_) {
        // The marks stay where they are, as a real spool would.
        lv_anim_del(spoolRotor_, turnSpool);
        return;
    }
    const auto from = static_cast<std::int32_t>(reinterpret_cast<std::uintptr_t>(lv_obj_get_user_data(spoolRotor_))) - 1;
    lv_anim_t anim;
    lv_anim_init(&anim);
    lv_anim_set_var(&anim, spoolRotor_);
    lv_anim_set_exec_cb(&anim, turnSpool);
    lv_anim_set_values(&anim, from, from + 360);
    lv_anim_set_time(&anim, spoolTurnMs);
    lv_anim_set_repeat_count(&anim, LV_ANIM_REPEAT_INFINITE);
    lv_anim_start(&anim);
}

void Ui::updateLid(bool open) {
    if (!startLidNote_) return;
    const char* note = open ? (startSecure_ ? "Secure the filament and close the lid." : "Close the lid before starting.")
                            : (startSecure_ ? "Secure the filament." : "");
    if (std::strcmp(lv_label_get_text(startLidNote_), note) != 0) lv_label_set_text(startLidNote_, note);
}

void Ui::updateClock(const Cycle& cycle) {
    if (!digits_[0]) return;
    // Completed minutes for elapsed time; remaining time rounds up, so 00:00 means done.
    const unsigned minutes = cycle.nonStop() ? cycle.elapsedSeconds() / 60 :
                             (cycle.seconds() + 59) / 60;
    // Two digits for hours: past 99:59 the clock stays there.
    const unsigned value = minutes > 99 * 60 + 59 ? 9959 : minutes / 60 * 100 + minutes % 60;
    if (value != clockShown_) {
        constexpr unsigned divisors[4]{1000, 100, 10, 1};
        for (unsigned i = 0; i < 4; ++i) {
            const unsigned digit = value / divisors[i] % 10;
            if (clockShown_ != ~0u && clockShown_ / divisors[i] % 10 == digit) continue;
            for (unsigned s = 0; s < 7; ++s) {
                // Unlit segments stay faintly visible, like a real display.
                const bool lit = (segmentMasks[digit] >> s) & 1u;
                lv_obj_set_style_bg_color(lv_obj_get_child(digits_[i], static_cast<std::int32_t>(s)),
                                          lv_color_hex(lit ? accent : rail), 0);
            }
        }
        clockShown_ = value;
    }
    // The colon pulses once a second while the cycle runs; it dims rather than vanishes, so the
    // time stays readable.
    const lv_opa_t opacity = cycle.running() && lv_tick_get() % 1000 >= 500 ? LV_OPA_30 : LV_OPA_COVER;
    if (lv_obj_get_style_opa(colon_, 0) != opacity) lv_obj_set_style_opa(colon_, opacity, 0);
}

void Ui::update(const Cycle& cycle, const Readings& values) {
    if (page_ == Page::home) {
        // Home follows the cycle: the grid when idle, the drying screen while it runs or is paused.
        const int state = !cycle.cycleExists() ? 0 : cycle.running() ? 1 : 2;
        if (state != homeState_) show(Page::home, cycle);
        updateClock(cycle);
    }
    if (rotationValue_) {
        char value[24];
        if (cycle.settings.rotation == Rotation::continuous) {
            lv_snprintf(value, sizeof value, "%u%%", cycle.settings.rotationSpeed);
        } else {
            lv_snprintf(value, sizeof value, "%u x 1 min", cycle.settings.rotationRuns);
        }
        replace(rotationValue_, value);
    }
    updateToggle(lid_, cycle.settings.lidDetection);
    updateToggle(filamentReminder_, cycle.settings.filamentReminder);
    if (manualFan_) {
        const auto duty = static_cast<int>(cycle.manualFanDuty());
        lv_slider_set_value(manualFan_, duty, LV_ANIM_OFF);
        char percent[8];
        lv_snprintf(percent, sizeof percent, "%d%%", duty);
        replace(fanValue_, percent);
    }
    char buffer[24];
    const bool fahrenheit = cycle.settings.fahrenheit;
    const bool unitChanged = !readingsCached_ || fahrenheit != displayedFahrenheit_;
    const auto now = lv_tick_get();
    const bool detailedReadout = page_ == Page::diagnostics || page_ == Page::chamber;
    if (!detailedReadout || unitChanged || now - readoutAt_ >= 500) {
        readoutAt_ = now;
        const bool chamberChanged = !readingsCached_ || displayed_.chamberValid != values.chamberValid;
        const bool airChanged = chamberChanged || displayed_.chamberHundredths != values.chamberHundredths;
        if (chamber_ && (unitChanged || airChanged)) {
            temperature(buffer, values.chamberHundredths, fahrenheit, values.chamberValid);
            replace(chamber_, buffer);
        }
        if (humidity_ && (chamberChanged || displayed_.humidityTenths != values.humidityTenths)) {
            if (values.chamberValid) {
                lv_snprintf(buffer, sizeof buffer, "%d.%d %%RH", values.humidityTenths / 10, values.humidityTenths % 10);
                replace(humidity_, buffer);
            } else {
                replace(humidity_, "--");
            }
        }
        if (thermistor_ && (unitChanged || displayed_.thermistorValid != values.thermistorValid ||
                           displayed_.thermistorHundredths != values.thermistorHundredths)) {
            temperature(buffer, values.thermistorHundredths, fahrenheit, values.thermistorValid);
            replace(thermistor_, buffer);
        }
        displayed_ = values;
        displayedFahrenheit_ = fahrenheit;
        readingsCached_ = true;
    }
    const auto seconds = cycle.seconds();
    if (time_) {
        // Show completed minutes for elapsed time, round remaining time up.
        duration(buffer, cycle.nonStop() ? cycle.elapsedSeconds() / 60 * 60 : seconds);
        replace(time_, cycle.nonStop() && !cycle.cycleExists() ? "Until stopped" : buffer);
    }
    if (progress_) {
        const auto durationSeconds = cycle.totalSeconds();
        const auto width = durationSeconds >= seconds && durationSeconds ?
                           452u * (durationSeconds - seconds) / durationSeconds : 0u;
        if (lv_obj_get_style_width(progress_, 0) != static_cast<lv_coord_t>(width)) {
            lv_obj_set_width(progress_, static_cast<lv_coord_t>(width));
        }
    }
}

}  // namespace h1::cold
