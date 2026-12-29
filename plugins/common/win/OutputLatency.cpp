//
//  OutputLatency.cpp
//  kathos-plugin-common
//
//  Windows gives no figure for what a Bluetooth device adds, nor the device
//  the host plays on: here the user sets the delay.
//

#include "kathos/plugin/OutputLatency.h"

namespace kathos {

struct OutputLatency::Impl {};

bool OutputLatency::available() { return false; }
OutputLatency::OutputLatency() = default;
OutputLatency::~OutputLatency() = default;
void OutputLatency::watch(Of) {}
void OutputLatency::stop() {}
double OutputLatency::seconds() const { return 0.0; }
bool OutputLatency::hasDevice() const { return false; }
int OutputLatency::correctionMs() const { return 0; }
void OutputLatency::setCorrectionMs(int) {}

} // namespace kathos
