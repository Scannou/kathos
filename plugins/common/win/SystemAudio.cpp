//
//  SystemAudio.cpp
//  kathos-plugin-common
//
//  There is no standalone app for Windows yet, and only that would record what
//  the PC plays.
//

#include "kathos/plugin/SystemAudio.h"

namespace kathos {

struct SystemAudioCapture::Impl {};

bool SystemAudioCapture::available() { return false; }

SystemAudioCapture::SystemAudioCapture(Sink, void*) {}
SystemAudioCapture::~SystemAudioCapture() = default;

bool SystemAudioCapture::start() { return false; }
void SystemAudioCapture::stop() {}

} // namespace kathos
