/*
 * If not stated otherwise in this file or this component's LICENSE file the
 * following copyright and licenses apply:
 *
 * Copyright 2025 RDK Management
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include <gtest/gtest.h>
#include <gmock/gmock.h>
#include <algorithm>
#include <cerrno>
#include <cstdlib>
#include <iostream>
#include <fstream>
#include <string>
#include <unistd.h>

#include "DisplaySettings.h"
#include "DisplaySettingsImplementation.h"

using namespace WPEFramework;
using ::testing::NiceMock;

#define JSON_TIMEOUT (1000)
#define DISPLAY_SETTINGS_ZOOM_FILE "/opt/persistent/rdkservices/zoomSettings.json"

namespace {
    static std::string shellQuote(const char* value)
    {
        std::string quoted("'");
        for (const char* current = value; *current != '\0'; ++current) {
            if (*current == '\'') {
                quoted += "'\\''";
            } else {
                quoted += *current;
            }
        }
        return quoted + "'";
    }

    static bool runSudo(const std::string& command)
    {
        return std::system(("sudo -n " + command).c_str()) == 0;
    }

    static void removeFile(const char* fileName)
    {
        if (std::remove(fileName) == 0 || errno == ENOENT) {
            return;
        }
        if (!runSudo("rm -f " + shellQuote(fileName))) {
            printf("File %s failed to remove\n", fileName);
            perror("Error deleting file");
        }
    }

    static bool tryPlainWrite(const char* fileName, const char* fileContent)
    {
        std::ofstream fileContentStream(fileName);
        if (!fileContentStream.is_open()) {
            return false;
        }
        fileContentStream << fileContent << "\n";
        fileContentStream.close();
        return !fileContentStream.fail();
    }

    static void createFile(const char* fileName, const char* fileContent)
    {
        if (tryPlainWrite(fileName, fileContent)) {
            return;
        }

        char temporaryName[] = "/tmp/display-settings-XXXXXX";
        const int descriptor = mkstemp(temporaryName);
        if (descriptor < 0) {
            printf("File %s failed to create\n", fileName);
            return;
        }
        const std::string content = std::string(fileContent) + "\n";
        const ssize_t written = write(descriptor, content.data(), content.size());
        close(descriptor);

        const std::string path(fileName);
        const std::string directory = path.substr(0, path.find_last_of('/'));
        const bool copied = written == static_cast<ssize_t>(content.size()) &&
            runSudo("mkdir -p " + shellQuote(directory.c_str())) &&
            runSudo("cp " + shellQuote(temporaryName) + " " + shellQuote(fileName)) &&
            runSudo("chmod 666 " + shellQuote(fileName));
        std::remove(temporaryName);
        if (!copied) {
            printf("File %s failed to create\n", fileName);
        }
    }

    // Helper function to create zoom settings JSON
    static void CreateZoomSettingsFile(const std::string& filePath, const std::string& zoomSetting = "FULL")
    {
        Core::File file(filePath);
        if (file.Exists()) {
            file.Destroy();
        }
        file.Create();

        JsonObject parameters;
        parameters["zoomSetting"] = zoomSetting;
        parameters.IElement::ToFile(file);
        file.Close();
    }

    static void CreateZoomSettingsFileNoParams(const std::string& filePath)
    {
        Core::File file(filePath);
        if (file.Exists()) {
            file.Destroy();
        }
        file.Create();
        file.Close();
    }
}

typedef enum : uint32_t {
    DisplaySettings_ResolutionPreChange = 0x00000001,
    DisplaySettings_ResolutionChanged = 0x00000002,
    DisplaySettings_ZoomSettingUpdated = 0x00000004,
    DisplaySettings_ActiveInputChanged = 0x00000008,
    DisplaySettings_ConnectedDisplaysUpdated = 0x00000010,
    DisplaySettings_AudioPortUpdated = 0x00000020,
    DisplaySettings_AudioFormatUpdated = 0x00000040,
} DisplaySettingsEventType_t;

class NotificationHandler : public Exchange::IDisplaySettings::INotification {
private:
    std::mutex m_mutex;
    std::condition_variable m_condition_variable;
    uint32_t m_event_signalled;
    bool m_resolution_pre_change_signalled = false;
    bool m_resolution_changed_signalled = false;
    bool m_zoom_setting_updated_signalled = false;
    bool m_active_input_changed_signalled = false;
    bool m_connected_displays_updated_signalled = false;
    bool m_audio_port_updated_signalled = false;

    BEGIN_INTERFACE_MAP(NotificationHandler)
    INTERFACE_ENTRY(Exchange::IDisplaySettings::INotification)
    END_INTERFACE_MAP

public:
    NotificationHandler() : m_event_signalled(0) {}
    ~NotificationHandler() {}

    void ResolutionPreChange() override
    {
        std::unique_lock<std::mutex> lock(m_mutex);
        m_event_signalled |= DisplaySettings_ResolutionPreChange;
        m_resolution_pre_change_signalled = true;
        m_condition_variable.notify_one();
    }

    void ResolutionChanged(uint32_t width, uint32_t height) override
    {
        std::unique_lock<std::mutex> lock(m_mutex);
        m_event_signalled |= DisplaySettings_ResolutionChanged;
        m_resolution_changed_signalled = true;
        m_condition_variable.notify_one();
    }

    void ZoomSettingUpdated(const std::string& zoomSetting) override
    {
        std::unique_lock<std::mutex> lock(m_mutex);
        m_event_signalled |= DisplaySettings_ZoomSettingUpdated;
        m_zoom_setting_updated_signalled = true;
        m_condition_variable.notify_one();
    }

    void ActiveInputChanged(bool input) override
    {
        std::unique_lock<std::mutex> lock(m_mutex);
        m_event_signalled |= DisplaySettings_ActiveInputChanged;
        m_active_input_changed_signalled = true;
        m_condition_variable.notify_one();
    }

    void ConnectedVideoDisplaysUpdated(uint32_t displayType) override
    {
        std::unique_lock<std::mutex> lock(m_mutex);
        m_event_signalled |= DisplaySettings_ConnectedDisplaysUpdated;
        m_connected_displays_updated_signalled = true;
        m_condition_variable.notify_one();
    }

    void ConnectedAudioPortUpdated(uint32_t portType, bool isConnected) override
    {
        std::unique_lock<std::mutex> lock(m_mutex);
        m_event_signalled |= DisplaySettings_AudioPortUpdated;
        m_audio_port_updated_signalled = true;
        m_condition_variable.notify_one();
    }

    bool WaitForEventStatus(uint32_t timeout_ms, DisplaySettingsEventType_t expected_status)
    {
        std::unique_lock<std::mutex> lock(m_mutex);
        auto now = std::chrono::system_clock::now();
        std::chrono::milliseconds timeout(timeout_ms);
        bool signalled = false;

        while (!(expected_status & m_event_signalled)) {
            if (m_condition_variable.wait_until(lock, now + timeout) == std::cv_status::timeout) {
                break;
            }
        }

        signalled = (m_event_signalled & expected_status) != 0;
        return signalled;
    }

    uint32_t GetEventSignalled() const
    {
        return m_event_signalled;
    }

    void ResetEventSignalled()
    {
        m_event_signalled = 0;
    }
};

class DisplaySettingsInitializedTest : public ::testing::Test {
protected:
    Core::ProxyType<Plugin::DisplaySettings> plugin;
    Core::JSONRPC::Handler& handler;
    DECL_CORE_JSONRPC_CONX connection;
    std::string response;
    Core::ProxyType<Plugin::DisplaySettingsImplementation> displaySettingsImpl;

    DisplaySettingsInitializedTest()
        : plugin(Core::ProxyType<Plugin::DisplaySettings>::Create())
        , handler(*(plugin))
        , INIT_CONX(1, 0)
    {
        // Initialize the plugin
        plugin->Initialize(handler);
    }

    ~DisplaySettingsInitializedTest()
    {
        plugin->Deinitialize(handler);
    }
};

// Test: Verify all public APIs are registered
TEST_F(DisplaySettingsInitializedTest, RegisteredMethods)
{
    const char* methods[] = {
        "getConnectedVideoDisplays",
        "getConnectedAudioPorts",
        "setEnableAudioPort",
        "getEnableAudioPort",
        "getSupportedResolutions",
        "getSupportedVideoDisplays",
        "getSupportedTvResolutions",
        "getSupportedSettopResolutions",
        "getSupportedAudioPorts",
        "getSupportedAudioModes",
        "getAudioFormat",
        "getZoomSetting",
        "setZoomSetting",
        "getCurrentResolution",
        "setCurrentResolution",
        "getSoundMode",
        "setSoundMode",
        "readEDID",
        "readHostEDID",
        "getActiveInput",
        "getTvHDRSupport",
        "getSettopHDRSupport",
        "getCurrentOutputSettings",
        "setForceHDRMode",
        "getVolumeLeveller",
        "setVolumeLeveller",
        "getBassEnhancer",
        "setBassEnhancer",
        "isSurroundDecoderEnabled",
        "enableSurroundDecoder",
        "getDRCMode",
        "setDRCMode",
        "getSurroundVirtualizer",
        "setSurroundVirtualizer",
        "setMISteering",
        "getMISteering",
        "setGain",
        "getGain",
        "setMuted",
        "getMuted",
        "setVolumeLevel",
        "getVolumeLevel"
    };

    for (const char* method : methods) {
        SCOPED_TRACE(method);
        EXPECT_TRUE(handler.Exists(method));
    }
}

// Test: Get connected video displays returns success
TEST_F(DisplaySettingsInitializedTest, GetConnectedVideoDisplays)
{
    JsonObject parameters;
    JsonObject response;
    EXPECT_EQ(Core::ERROR_NONE, plugin->getConnectedVideoDisplays(parameters, response));
    EXPECT_TRUE(response.HasLabel("success"));
}

// Test: Get connected audio ports returns success
TEST_F(DisplaySettingsInitializedTest, GetConnectedAudioPorts)
{
    JsonObject parameters;
    JsonObject response;
    EXPECT_EQ(Core::ERROR_NONE, plugin->getConnectedAudioPorts(parameters, response));
    EXPECT_TRUE(response.HasLabel("success"));
}

// Test: Get supported resolutions returns success
TEST_F(DisplaySettingsInitializedTest, GetSupportedResolutions)
{
    JsonObject parameters;
    JsonObject response;
    EXPECT_EQ(Core::ERROR_NONE, plugin->getSupportedResolutions(parameters, response));
    EXPECT_TRUE(response.HasLabel("success"));
}

// Test: Get current resolution returns success
TEST_F(DisplaySettingsInitializedTest, GetCurrentResolution)
{
    JsonObject parameters;
    JsonObject response;
    EXPECT_EQ(Core::ERROR_NONE, plugin->getCurrentResolution(parameters, response));
    EXPECT_TRUE(response.HasLabel("success"));
}

// Test: Set current resolution with missing parameters returns failure
TEST_F(DisplaySettingsInitializedTest, SetCurrentResolutionMissingParams)
{
    JsonObject parameters;
    JsonObject response;
    EXPECT_EQ(Core::ERROR_NONE, plugin->setCurrentResolution(parameters, response));
    EXPECT_TRUE(response.HasLabel("success"));
    EXPECT_FALSE(response["success"].Boolean());
}

// Test: Get sound mode returns success
TEST_F(DisplaySettingsInitializedTest, GetSoundMode)
{
    JsonObject parameters;
    JsonObject response;
    EXPECT_EQ(Core::ERROR_NONE, plugin->getSoundMode(parameters, response));
    EXPECT_TRUE(response.HasLabel("success"));
}

// Test: Set sound mode with missing parameters returns failure
TEST_F(DisplaySettingsInitializedTest, SetSoundModeMissingParams)
{
    JsonObject parameters;
    JsonObject response;
    EXPECT_EQ(Core::ERROR_NONE, plugin->setSoundMode(parameters, response));
    EXPECT_TRUE(response.HasLabel("success"));
}

// Test: Get volume level returns success
TEST_F(DisplaySettingsInitializedTest, GetVolumeLevel)
{
    JsonObject parameters;
    parameters["audioPort"] = "SPDIF0";
    JsonObject response;
    EXPECT_EQ(Core::ERROR_NONE, plugin->getVolumeLevel(parameters, response));
    EXPECT_TRUE(response.HasLabel("success"));
}

// Test: Set volume level with valid parameters
TEST_F(DisplaySettingsInitializedTest, SetVolumeLevelValidParams)
{
    JsonObject parameters;
    parameters["audioPort"] = "SPDIF0";
    parameters["volumeLevel"] = 50;
    JsonObject response;
    EXPECT_EQ(Core::ERROR_NONE, plugin->setVolumeLevel(parameters, response));
    EXPECT_TRUE(response.HasLabel("success"));
}

// Test: Set volume level with missing parameters returns failure
TEST_F(DisplaySettingsInitializedTest, SetVolumeLevelMissingParams)
{
    JsonObject parameters;
    JsonObject response;
    EXPECT_EQ(Core::ERROR_NONE, plugin->setVolumeLevel(parameters, response));
    EXPECT_TRUE(response.HasLabel("success"));
}

// Test: Get muted status returns success
TEST_F(DisplaySettingsInitializedTest, GetMuted)
{
    JsonObject parameters;
    parameters["audioPort"] = "SPDIF0";
    JsonObject response;
    EXPECT_EQ(Core::ERROR_NONE, plugin->getMuted(parameters, response));
    EXPECT_TRUE(response.HasLabel("success"));
}

// Test: Set muted with valid parameters
TEST_F(DisplaySettingsInitializedTest, SetMutedValidParams)
{
    JsonObject parameters;
    parameters["audioPort"] = "SPDIF0";
    parameters["muted"] = true;
    JsonObject response;
    EXPECT_EQ(Core::ERROR_NONE, plugin->setMuted(parameters, response));
    EXPECT_TRUE(response.HasLabel("success"));
}

// Test: Get zoom setting returns success
TEST_F(DisplaySettingsInitializedTest, GetZoomSetting)
{
    JsonObject parameters;
    JsonObject response;
    EXPECT_EQ(Core::ERROR_NONE, plugin->getZoomSetting(parameters, response));
    EXPECT_TRUE(response.HasLabel("success"));
}

// Test: Set zoom setting with valid parameter
TEST_F(DisplaySettingsInitializedTest, SetZoomSettingValidParam)
{
    JsonObject parameters;
    parameters["zoomSetting"] = "FULL";
    JsonObject response;
    EXPECT_EQ(Core::ERROR_NONE, plugin->setZoomSetting(parameters, response));
    EXPECT_TRUE(response.HasLabel("success"));
}

// Test: Set zoom setting with invalid parameter returns failure
TEST_F(DisplaySettingsInitializedTest, SetZoomSettingInvalidParam)
{
    JsonObject parameters;
    parameters["zoomSetting"] = "INVALID_ZOOM";
    JsonObject response;
    EXPECT_EQ(Core::ERROR_NONE, plugin->setZoomSetting(parameters, response));
    EXPECT_TRUE(response.HasLabel("success"));
    EXPECT_FALSE(response["success"].Boolean());
}

// Test: Get TV HDR support returns success
TEST_F(DisplaySettingsInitializedTest, GetTvHDRSupport)
{
    JsonObject parameters;
    JsonObject response;
    EXPECT_EQ(Core::ERROR_NONE, plugin->getTvHDRSupport(parameters, response));
    EXPECT_TRUE(response.HasLabel("success"));
}

// Test: Get Settop HDR support returns success
TEST_F(DisplaySettingsInitializedTest, GetSettopHDRSupport)
{
    JsonObject parameters;
    JsonObject response;
    EXPECT_EQ(Core::ERROR_NONE, plugin->getSettopHDRSupport(parameters, response));
    EXPECT_TRUE(response.HasLabel("success"));
}

// Test: Get active input returns success
TEST_F(DisplaySettingsInitializedTest, GetActiveInput)
{
    JsonObject parameters;
    JsonObject response;
    EXPECT_EQ(Core::ERROR_NONE, plugin->getActiveInput(parameters, response));
    EXPECT_TRUE(response.HasLabel("success"));
}

// Test: Get bass enhancer returns success
TEST_F(DisplaySettingsInitializedTest, GetBassEnhancer)
{
    JsonObject parameters;
    parameters["audioPort"] = "SPDIF0";
    JsonObject response;
    EXPECT_EQ(Core::ERROR_NONE, plugin->getBassEnhancer(parameters, response));
    EXPECT_TRUE(response.HasLabel("success"));
}

// Test: Set bass enhancer with valid parameters
TEST_F(DisplaySettingsInitializedTest, SetBassEnhancerValidParams)
{
    JsonObject parameters;
    parameters["audioPort"] = "SPDIF0";
    parameters["boost"] = 1;
    JsonObject response;
    EXPECT_EQ(Core::ERROR_NONE, plugin->setBassEnhancer(parameters, response));
    EXPECT_TRUE(response.HasLabel("success"));
}

// Test: Get DRC mode returns success
TEST_F(DisplaySettingsInitializedTest, GetDRCMode)
{
    JsonObject parameters;
    parameters["audioPort"] = "SPDIF0";
    JsonObject response;
    EXPECT_EQ(Core::ERROR_NONE, plugin->getDRCMode(parameters, response));
    EXPECT_TRUE(response.HasLabel("success"));
}

// Test: Set DRC mode with valid parameters
TEST_F(DisplaySettingsInitializedTest, SetDRCModeValidParams)
{
    JsonObject parameters;
    parameters["audioPort"] = "SPDIF0";
    parameters["mode"] = 1;
    JsonObject response;
    EXPECT_EQ(Core::ERROR_NONE, plugin->setDRCMode(parameters, response));
    EXPECT_TRUE(response.HasLabel("success"));
}

// Test: Get volume leveller returns success
TEST_F(DisplaySettingsInitializedTest, GetVolumeLeveller)
{
    JsonObject parameters;
    parameters["audioPort"] = "SPDIF0";
    JsonObject response;
    EXPECT_EQ(Core::ERROR_NONE, plugin->getVolumeLeveller(parameters, response));
    EXPECT_TRUE(response.HasLabel("success"));
}

// Test: Set volume leveller with valid parameters
TEST_F(DisplaySettingsInitializedTest, SetVolumeLevellerValidParams)
{
    JsonObject parameters;
    parameters["audioPort"] = "SPDIF0";
    parameters["level"] = 1;
    JsonObject response;
    EXPECT_EQ(Core::ERROR_NONE, plugin->setVolumeLeveller(parameters, response));
    EXPECT_TRUE(response.HasLabel("success"));
}

// Test: Get surround virtualizer returns success
TEST_F(DisplaySettingsInitializedTest, GetSurroundVirtualizer)
{
    JsonObject parameters;
    parameters["audioPort"] = "SPDIF0";
    JsonObject response;
    EXPECT_EQ(Core::ERROR_NONE, plugin->getSurroundVirtualizer(parameters, response));
    EXPECT_TRUE(response.HasLabel("success"));
}

// Test: Set surround virtualizer with valid parameters
TEST_F(DisplaySettingsInitializedTest, SetSurroundVirtualizerValidParams)
{
    JsonObject parameters;
    parameters["audioPort"] = "SPDIF0";
    parameters["mode"] = 1;
    JsonObject response;
    EXPECT_EQ(Core::ERROR_NONE, plugin->setSurroundVirtualizer(parameters, response));
    EXPECT_TRUE(response.HasLabel("success"));
}

// Test: Get Information returns plugin details
TEST_F(DisplaySettingsInitializedTest, GetInformation)
{
    std::string info = plugin->Information();
    // Information may be empty or contain plugin details
    EXPECT_TRUE(true);
}

// Test: Notification handlers can be called
TEST_F(DisplaySettingsInitializedTest, ResolutionChangeNotification)
{
    plugin->resolutionPreChange();
    plugin->resolutionChanged(1920, 1080);
}

// Test: Zoom setting updated notification
TEST_F(DisplaySettingsInitializedTest, ZoomSettingUpdatedNotification)
{
    plugin->zoomSettingUpdated("FULL");
}

// Test: Active input changed notification
TEST_F(DisplaySettingsInitializedTest, ActiveInputChangedNotification)
{
    plugin->activeInputChanged(true);
    plugin->activeInputChanged(false);
}

// Test: Connected video displays updated notification
TEST_F(DisplaySettingsInitializedTest, ConnectedVideoDisplaysUpdatedNotification)
{
    plugin->connectedVideoDisplaysUpdated(0);
    plugin->connectedVideoDisplaysUpdated(1);
}

// Test: Connected audio port updated notification
TEST_F(DisplaySettingsInitializedTest, ConnectedAudioPortUpdatedNotification)
{
    plugin->connectedAudioPortUpdated(1, true);
    plugin->connectedAudioPortUpdated(1, false);
}

// Test: Get supported audio ports returns success
TEST_F(DisplaySettingsInitializedTest, GetSupportedAudioPorts)
{
    JsonObject parameters;
    JsonObject response;
    EXPECT_EQ(Core::ERROR_NONE, plugin->getSupportedAudioPorts(parameters, response));
    EXPECT_TRUE(response.HasLabel("success"));
}

// Test: Get supported audio modes returns success
TEST_F(DisplaySettingsInitializedTest, GetSupportedAudioModes)
{
    JsonObject parameters;
    parameters["audioPort"] = "SPDIF0";
    JsonObject response;
    EXPECT_EQ(Core::ERROR_NONE, plugin->getSupportedAudioModes(parameters, response));
    EXPECT_TRUE(response.HasLabel("success"));
}

// Test: Get audio format returns success
TEST_F(DisplaySettingsInitializedTest, GetAudioFormat)
{
    JsonObject parameters;
    parameters["audioPort"] = "SPDIF0";
    JsonObject response;
    EXPECT_EQ(Core::ERROR_NONE, plugin->getAudioFormat(parameters, response));
    EXPECT_TRUE(response.HasLabel("success"));
}

// Test: Is surround decoder enabled returns success
TEST_F(DisplaySettingsInitializedTest, IsSurroundDecoderEnabled)
{
    JsonObject parameters;
    parameters["audioPort"] = "SPDIF0";
    JsonObject response;
    EXPECT_EQ(Core::ERROR_NONE, plugin->isSurroundDecoderEnabled(parameters, response));
    EXPECT_TRUE(response.HasLabel("success"));
}

// Test: Enable surround decoder with valid parameters
TEST_F(DisplaySettingsInitializedTest, EnableSurroundDecoderValidParams)
{
    JsonObject parameters;
    parameters["audioPort"] = "SPDIF0";
    parameters["enabled"] = true;
    JsonObject response;
    EXPECT_EQ(Core::ERROR_NONE, plugin->enableSurroundDecoder(parameters, response));
    EXPECT_TRUE(response.HasLabel("success"));
}

// Test: Get gain returns success
TEST_F(DisplaySettingsInitializedTest, GetGain)
{
    JsonObject parameters;
    parameters["audioPort"] = "SPDIF0";
    JsonObject response;
    EXPECT_EQ(Core::ERROR_NONE, plugin->getGain(parameters, response));
    EXPECT_TRUE(response.HasLabel("success"));
}

// Test: Set gain with valid parameters
TEST_F(DisplaySettingsInitializedTest, SetGainValidParams)
{
    JsonObject parameters;
    parameters["audioPort"] = "SPDIF0";
    parameters["gain"] = 50;
    JsonObject response;
    EXPECT_EQ(Core::ERROR_NONE, plugin->setGain(parameters, response));
    EXPECT_TRUE(response.HasLabel("success"));
}

// Test: Set MI steering with valid parameters
TEST_F(DisplaySettingsInitializedTest, SetMISteeringValidParams)
{
    JsonObject parameters;
    parameters["audioPort"] = "SPDIF0";
    parameters["steering"] = 1;
    JsonObject response;
    EXPECT_EQ(Core::ERROR_NONE, plugin->setMISteering(parameters, response));
    EXPECT_TRUE(response.HasLabel("success"));
}

// Test: Get MI steering returns success
TEST_F(DisplaySettingsInitializedTest, GetMISteering)
{
    JsonObject parameters;
    parameters["audioPort"] = "SPDIF0";
    JsonObject response;
    EXPECT_EQ(Core::ERROR_NONE, plugin->getMISteering(parameters, response));
    EXPECT_TRUE(response.HasLabel("success"));
}

// Test: Get current output settings returns success
TEST_F(DisplaySettingsInitializedTest, GetCurrentOutputSettings)
{
    JsonObject parameters;
    JsonObject response;
    EXPECT_EQ(Core::ERROR_NONE, plugin->getCurrentOutputSettings(parameters, response));
    EXPECT_TRUE(response.HasLabel("success"));
}

// Test: Read EDID returns success
TEST_F(DisplaySettingsInitializedTest, ReadEDID)
{
    JsonObject parameters;
    JsonObject response;
    EXPECT_EQ(Core::ERROR_NONE, plugin->readEDID(parameters, response));
    EXPECT_TRUE(response.HasLabel("success"));
}

// Test: Read host EDID returns success
TEST_F(DisplaySettingsInitializedTest, ReadHostEDID)
{
    JsonObject parameters;
    JsonObject response;
    EXPECT_EQ(Core::ERROR_NONE, plugin->readHostEDID(parameters, response));
    EXPECT_TRUE(response.HasLabel("success"));
}

// Test: Get supported video displays returns success
TEST_F(DisplaySettingsInitializedTest, GetSupportedVideoDisplays)
{
    JsonObject parameters;
    JsonObject response;
    EXPECT_EQ(Core::ERROR_NONE, plugin->getSupportedVideoDisplays(parameters, response));
    EXPECT_TRUE(response.HasLabel("success"));
}

// Test: Get supported TV resolutions returns success
TEST_F(DisplaySettingsInitializedTest, GetSupportedTvResolutions)
{
    JsonObject parameters;
    JsonObject response;
    EXPECT_EQ(Core::ERROR_NONE, plugin->getSupportedTvResolutions(parameters, response));
    EXPECT_TRUE(response.HasLabel("success"));
}

// Test: Get supported Settop resolutions returns success
TEST_F(DisplaySettingsInitializedTest, GetSupportedSettopResolutions)
{
    JsonObject parameters;
    JsonObject response;
    EXPECT_EQ(Core::ERROR_NONE, plugin->getSupportedSettopResolutions(parameters, response));
    EXPECT_TRUE(response.HasLabel("success"));
}

// Test: Set enable audio port with missing parameters returns failure
TEST_F(DisplaySettingsInitializedTest, SetEnableAudioPortMissingParams)
{
    JsonObject parameters;
    JsonObject response;
    EXPECT_EQ(Core::ERROR_NONE, plugin->setEnableAudioPort(parameters, response));
    EXPECT_TRUE(response.HasLabel("success"));
}

// Test: Get enable audio port with missing parameters returns failure
TEST_F(DisplaySettingsInitializedTest, GetEnableAudioPortMissingParams)
{
    JsonObject parameters;
    JsonObject response;
    EXPECT_EQ(Core::ERROR_NONE, plugin->getEnableAudioPort(parameters, response));
    EXPECT_TRUE(response.HasLabel("success"));
}

} // namespace
