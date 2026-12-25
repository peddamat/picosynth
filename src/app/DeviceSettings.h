// The file with the settings of the device: lines of a name and a number.
#pragma once
#include <string>

#include "ui/DeviceState.h"

namespace monad {

std::string WriteDeviceSettings(const DeviceSettings& settings);
// False if the text is damaged, and then settings has the defaults. Names from a newer version are left out.
bool ReadDeviceSettings(const std::string& text, DeviceSettings& settings);
// The same for a file. One that is not there gives the defaults too.
bool LoadDeviceSettings(const std::string& utf8, DeviceSettings& settings);

}  // namespace monad
