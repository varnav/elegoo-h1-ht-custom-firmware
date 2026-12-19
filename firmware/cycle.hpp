#pragma once

#include "heat_control.hpp"
#include "vent_control.hpp"

#include <array>

namespace h1::cold {

struct Preset {
    const char* name;
    int celsius;
    unsigned hours;
};

// Temperatures are the H1 HT's own presets, except ASA: 70 °C from ELEGOO's FDM filament drying guide
// (70 ± 5 °C), where the H1 HT preset uses 80 °C. ELEGOO's H1 HT FAQ gives every preset 8 h, but its
// FDM filament drying guide (wiki.elegoo.com) gives per-material times; ranges use the middle:
// PLA 6 h; PETG 8-10 h; TPU 6-10 h; ABS 4-6 h; ASA 4-8 h; PC 6-12 h. ELEGOO's PAHT-CF filament
// page says 8 h. PET, PP, PA and PVA have no ELEGOO filament figure and keep the 8 h preset.
inline constexpr Preset presets[]{
    {"PLA", 55, 6}, {"PETG", 65, 9}, {"TPU", 70, 8}, {"ABS", 70, 5}, {"ASA", 70, 6}, {"PET", 80, 8},
    {"PP", 80, 8}, {"PC", 80, 9}, {"PA", 80, 8}, {"PAHT-CF", 80, 8}, {"PVA (80°C)", 80, 8}, {"PVA (45°C)", 45, 8},
};
inline constexpr unsigned presetCount = sizeof presets / sizeof presets[0];
inline constexpr unsigned presetSeconds(unsigned profile) { return presets[profile].hours * 60 * 60; }
// The shortest preset: earlier firmware ran every preset for 8 h, so a cycle it saved may be
// shorter than the preset's duration now.
constexpr unsigned shortestPreset() {
    unsigned shortest = presetSeconds(0);
    for (unsigned i = 1; i < presetCount; ++i) if (presetSeconds(i) < shortest) shortest = presetSeconds(i);
    return shortest;
}
inline constexpr unsigned shortestPresetSeconds = shortestPreset();
inline constexpr unsigned customProfile = presetCount;
inline constexpr unsigned customTemperatureMin = 45;
inline constexpr unsigned customTemperatureStep = 5;
inline constexpr unsigned customTemperatureDefault = 55;
inline constexpr unsigned customTimeStepMinutes = 30;
inline constexpr unsigned customTimeMaxMinutes = 96 * 60;
inline constexpr unsigned customTimeDefaultMinutes = 8 * 60;

inline constexpr unsigned regularTemperatureLimit = 85;
inline constexpr unsigned savedProfileCount = 8;
inline constexpr unsigned profileNameLength = 16;
inline constexpr unsigned firstSavedProfile = customProfile + 1;
inline constexpr unsigned powerOnOff = 0xff;
inline constexpr unsigned powerOnLast = 0xfe;
inline constexpr unsigned powerOnCountdownSeconds = 10;
inline constexpr unsigned maxTimedSeconds = UINT32_MAX / 1000 - 1;
inline constexpr std::array<unsigned, 5> sleepMinutes{0, 1, 5, 15, 30};
inline constexpr unsigned soundBoot = 1, soundStart = 2, soundStop = 4, soundError = 8;
inline constexpr unsigned allSounds = soundBoot | soundStart | soundStop | soundError;

struct Filament {
    char name[profileNameLength + 1]{};
    unsigned temperature = customTemperatureDefault;
    unsigned minutes = customTimeDefaultMinutes;
    unsigned humidity = 0;
    unsigned humidityHoldMinutes = 0;

    bool exists() const { return name[0] != 0; }
    bool valid() const;
};

struct DryingProgram {
    unsigned temperature = 0;
    unsigned minutes = 0;
    unsigned humidity = 0;
    unsigned humidityHoldMinutes = 0;
    unsigned profile = powerOnOff;

    bool matches(const DryingProgram& other) const {
        return temperature == other.temperature && minutes == other.minutes &&
               humidity == other.humidity && humidityHoldMinutes == other.humidityHoldMinutes;
    }
};

enum class Rotation { off, interval, continuous };
inline constexpr unsigned minRotationSpeed = 50;
inline constexpr unsigned maxRotationSpeed = 100;
// 0 is the default look, 1 the amber theme, 2 jade, 3 paper. Two bits are stored, so this is
// the last theme that fits without changing the saved settings.
inline constexpr unsigned themeCount = 4;
inline constexpr unsigned extendedRotationSpeed = 200;
inline constexpr unsigned rotationSpeedStep = 25;
inline constexpr unsigned defaultRotationRuns = 2;
inline constexpr unsigned maxRotationRuns = 5;

struct Settings {
    unsigned profile = 0;
    bool fahrenheit = false;
    Rotation rotation = Rotation::interval;
    bool lidDetection = true;
    unsigned soundMask = allSounds;
    unsigned customTemperature = customTemperatureDefault;
    unsigned customMinutes = customTimeDefaultMinutes;

    unsigned customHumidity = 0;
    unsigned customHumidityHoldMinutes = 0;
    unsigned volume = 100;
    unsigned displayTimeout = 0;
    bool highTemperature = false;
    std::array<Filament, savedProfileCount> filaments{};
    bool uartEnabled = false;
    bool filamentReminder = true;
    unsigned powerOnProfile = powerOnOff;
    DryingProgram lastProgram{};
    unsigned rotationSpeed = maxRotationSpeed;
    unsigned rotationRuns = defaultRotationRuns;
    bool precisionHeat = false;
    bool fastRotation = false;
    unsigned theme = 0;

    unsigned rotationLimit() const { return fastRotation ? extendedRotationSpeed : maxRotationSpeed; }
    void setFastRotation(bool enabled) {
        fastRotation = enabled;
        if (rotationSpeed > rotationLimit()) rotationSpeed = rotationLimit();
    }

    bool custom() const { return profile == customProfile; }
    bool named() const { return profile >= firstSavedProfile; }
    const Filament& filament() const { return filaments[profile - firstSavedProfile]; }
    unsigned temperatureLimit() const { return highTemperature ? maxDryingTemperature : regularTemperatureLimit; }
    unsigned targetCelsius() const;
    unsigned durationSeconds() const;
    unsigned humidityTarget() const;
    unsigned humidityHoldMinutes() const;
    DryingProgram program() const;
    bool hasProfile(unsigned index) const;
    bool setPowerOnProfile(unsigned index);
    bool customValid() const;
    bool valid() const;
    void setHighTemperature(bool enabled);

};

struct SavedCycle {
    Settings settings{};
    unsigned seconds = 0;
    unsigned totalSeconds = 0;
    unsigned effectiveSeconds = 0;
    bool powerOnBlocked = false;
};

struct Inputs {
    bool chamberValid = false;
    int filteredChamberTenths = 0;
    bool thermistorValid = false;
    bool lidOpen = false;
    bool fanPulse = false;
    unsigned ventFaults = 0;
    bool overTemperature = false;
    int thermistorTenths = 0;
    int humidityTenths = -1;
    int chamberTenths = 0;
    bool openAirPath = false;
};

enum class Phase { idle, warmStart, drying, paused, recovery, finished };
enum class Notice { none, lid, humidity, thermistor, fan, exhaust, inlet, heatTimeout, overTemperature, thermostat, storage, controller };
enum class Completion { time, humidity, humidityTimeLimit };
enum class StartResult { started, finished, waitingForSensors, closeLid, tooHot, unavailable };
enum class StartTrigger { manual, powerOn, lidClosed };

struct Outputs {
    VentTarget vents;
    bool fan;
    bool motor;
    bool lidDetection;
    std::uint8_t manualDuty;
    std::uint8_t ventMask = 3;
    bool diagnosticHeat = false;
    std::uint8_t motorSpeed = maxRotationSpeed;
    bool motorReverse = false;
    // Manual control only: turn the spool without confirmed fan rotation.
    bool motorWithoutFan = false;
};

class Cycle {
public:
    explicit Cycle(SavedCycle saved = {});
    void update(std::uint32_t now, const Inputs& inputs);
    StartResult start(std::uint32_t now, const Inputs& inputs, StartTrigger trigger = StartTrigger::manual);
    bool canStartOnPowerOn() const;
    unsigned powerOnProgramProfile() const;
    bool waitingForLid() const { return phase_ == Phase::paused && notice_ == Notice::lid; }
    void pause(std::uint32_t now);
    void stop();
    void acknowledge();
    void restoreDefaults();
    void setManualFan(unsigned percent, bool lidOpen);
    void selectProfile(unsigned profile);
    void deleteProfile(unsigned slot);
    bool saveProfile(unsigned slot, const Filament& filament);
    void selectCustom(unsigned temperature, unsigned minutes, unsigned humidity = 0, unsigned humidityHoldMinutes = 0);
    void thermostatFault(std::uint32_t now);
    unsigned totalSeconds() const { return totalSeconds_; }
    unsigned effectiveSeconds() const { return static_cast<unsigned>(effectiveMs_ / 1000); }
    unsigned elapsedSeconds() const { return static_cast<unsigned>(elapsedMs_ / 1000); }
    bool nonStop() const { return nonStop_; }
    void setNonStop(bool enabled) { if (phase_ == Phase::idle) nonStop_ = enabled; }
    Completion completion() const { return completion_; }

    Settings settings{};
    Phase phase() const { return phase_; }
    Notice notice() const { return notice_; }
    bool running() const { return phase_ == Phase::drying || phase_ == Phase::warmStart; }
    bool cycleExists() const { return running() || phase_ == Phase::paused || phase_ == Phase::recovery; }
    bool optionsEditable() const {
        return phase_ == Phase::idle || (phase_ == Phase::paused && notice_ == Notice::none);
    }
    bool manualFanAvailable() const { return optionsEditable(); }
    unsigned manualFanDuty() const { return manualFan_; }
    unsigned seconds() const;
    Outputs outputs(std::uint32_t now) const;
    SavedCycle snapshot() const;

private:
    bool shouldReportOverTemperature(const Inputs& inputs) const {
        return inputs.overTemperature && !settings.highTemperature;
    }
    void advance(std::uint32_t now);
    void suspend(std::uint32_t now, Notice reason);
    void finish(Completion completion);
    void adjustPausedProgram(const DryingProgram& previous);
    void selectPowerOnProgram();

    Phase phase_ = Phase::idle;
    Notice notice_ = Notice::none;
    VentTarget vents_ = VentTarget::hold;
    bool nonStop_ = false;
    unsigned totalSeconds_ = 0;
    std::uint64_t elapsedMs_ = 0;
    Completion completion_ = Completion::time;
    void trackExposure(unsigned elapsed, const Inputs& inputs, int target);
    std::uint64_t effectiveMs_ = 0;
    unsigned stableChamberMs_ = 0;
    unsigned stableHumidityMs_ = 0;
    bool previousChamberOk_ = false;
    bool previousHumidityOk_ = false;
    std::uint32_t lastTick_ = 0;
    std::uint32_t fanFeedbackAt_ = 0;
    std::uint32_t rotationAt_ = 0;
    std::uint32_t pausedAt_ = 0;
    std::uint32_t heatStartedAt_ = 0;
    bool timingWarmThermistor_ = false;
    std::uint32_t warmThermistorAt_ = 0;
    bool sawFanPulse_ = false;
    bool pendingVentClose_ = false;
    bool powerOnBlocked_ = false;
    std::uint8_t manualFan_ = 0;
};

}  // namespace h1::cold

