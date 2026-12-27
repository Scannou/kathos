//
//  MeterMeasurement.h
//  kathos-meter (in place of foo_jl_levelmeter_mac MeterSource and the controller's timer)
//
//  The meter's readings. Reads every frame the plugin receives from the ring
//  buffer, runs the meter engine over it and keeps the latest snapshot.
//
//  It belongs to the plugin, not to the editor: a timer keeps it measuring
//  while the editor is closed or covered. An open editor also updates it on
//  every display frame, for readings as fresh as the picture. In an offline
//  render the plugin updates it after every block, so the integrated loudness
//  misses nothing however fast the host is.
//
//  In real time audio is lost only when the main thread is held up for longer
//  than the ring lasts. The loudness then goes on after the gap, and nothing
//  is measured across it.
//
//  Every call may come from any thread (hosts differ on what the main thread
//  is); they exclude each other.
//

#pragma once

#include "MeterModule.h"

#include <kathos/meter/MeterEngine.h>
#include <kathos/plugin/RepeatingTimer.h>

#include <memory>

class MeterMeasurement {
public:
    // Starts measuring.
    explicit MeterMeasurement(MeterModule& module);
    ~MeterMeasurement();
    MeterMeasurement(const MeterMeasurement&) = delete;
    MeterMeasurement& operator=(const MeterMeasurement&) = delete;

    // Stop and continue (Kathos Suite with the meter panel hidden). What was
    // measured stays; audio that passes meanwhile is not counted.
    void setRunning(bool running);

    // The module's settings changed.
    void settingsChanged();

    // Take in the audio received since the last call and move the display
    // ballistics on by the time that passed. May wait for another thread's
    // update: never from the audio thread, except in an offline render.
    void update();

    kathos::meter::Snapshot snapshot() const;
    // No audio, and every reading has fallen to rest.
    bool settled() const;

    // Clear held maxima and clip lights.
    void resetPeaks();
    // Start a new loudness measurement.
    void resetLoudness();

private:
    struct State;
    std::shared_ptr<State> _state;   // the timer's too: a last tick can come late
    std::unique_ptr<kathos::RepeatingTimer> _timer;
};
