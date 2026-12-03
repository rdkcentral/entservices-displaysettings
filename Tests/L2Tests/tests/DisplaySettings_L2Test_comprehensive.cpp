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

#include "L2Tests.h"
#include "L2TestsMock.h"
#include <cerrno>
#include <condition_variable>
#include <cstdlib>
#include <fstream>
#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include <unistd.h>

#define EVNT_TIMEOUT (5000)
#define DISPLAYSETTINGS_CALLSIGN _T("org.rdk.DisplaySettings.1")
#define DISPLAYSETTINGS_L2TEST_CALLSIGN _T("L2tests.1")

#define TEST_LOG(x, ...)                                                                                                                         \
    fprintf(stderr, "\033[1;32m[%s:%d](%s)<PID:%d><TID:%d>" x "\n\033[0m", __FILE__, __LINE__, __FUNCTION__, getpid(), gettid(), ##__VA_ARGS__); \
    fflush(stderr);

using ::testing::NiceMock;
using namespace WPEFramework;
using testing::StrictMock;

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
}

class DisplaySettingsL2Test : public L2TestMocks {
protected:
    void ConfigureDeviceSettingsHal()
    {
        ON_CALL(*p_dsAudioHalMock, dsGetAudioPort(::testing::_, ::testing::_, ::testing::_))
            .WillByDefault(::testing::Invoke([](dsAudioPortType_t, int, intptr_t* handle) {
                *handle = 2;
                return dsERR_NONE;
            }));
        ON_CALL(*p_dsVideoPortHalMock, dsGetVideoPort(::testing::_, ::testing::_, ::testing::_))
            .WillByDefault(::testing::Invoke([](dsVideoPortType_t, int, intptr_t* handle) {
                *handle = 1;
                return dsERR_NONE;
            }));
        ON_CALL(*p_dsVideoDeviceHalMock, dsGetVideoDevice(::testing::_, ::testing::_))
            .WillByDefault(::testing::Invoke([](int, intptr_t* handle) {
                *handle = 3;
                return dsERR_NONE;
            }));
        ON_CALL(*p_dsDisplayHalMock, dsGetDisplay(::testing::_, ::testing::_, ::testing::_))
            .WillByDefault(::testing::Invoke([](dsVideoPortType_t, int, intptr_t* handle) {
                *handle = 4;
                return dsERR_NONE;
            }));
        ON_CALL(*p_dsVideoPortHalMock, dsIsDisplayConnected(::testing::_, ::testing::_))
            .WillByDefault(::testing::Invoke([](intptr_t, bool* connected) {
                *connected = true;
                return dsERR_NONE;
            }));
        ON_CALL(*p_dsVideoPortHalMock, dsIsVideoPortEnabled(::testing::_, ::testing::_))
            .WillByDefault(::testing::Invoke([](intptr_t, bool* enabled) {
                *enabled = true;
                return dsERR_NONE;
            }));
        ON_CALL(*p_dsAudioHalMock, dsIsAudioPortEnabled(::testing::_, ::testing::_))
            .WillByDefault(::testing::Invoke([](intptr_t, bool* enabled) {
                *enabled = true;
                return dsERR_NONE;
            }));
        ON_CALL(*p_dsAudioHalMock, dsGetAudioLevel(::testing::_, ::testing::_))
            .WillByDefault(::testing::Invoke([](intptr_t, float* level) {
                *level = 50.0F;
                return dsERR_NONE;
            }));
        ON_CALL(*p_dsAudioHalMock, dsSetAudioLevel(::testing::_, ::testing::_))
            .WillByDefault(::testing::Return(dsERR_NONE));
        ON_CALL(*p_dsVideoPortHalMock, dsGetTVHDRCapabilities(::testing::_, ::testing::_))
            .WillByDefault(::testing::Invoke([](intptr_t, int* capabilities) {
                *capabilities = dsHDRSTANDARD_HLG | dsHDRSTANDARD_HDR10;
                return dsERR_NONE;
            }));
        ON_CALL(*p_dsVideoDeviceHalMock, dsGetSupportedVideoCodingFormats(::testing::_, ::testing::_))
            .WillByDefault(::testing::Invoke([](intptr_t, unsigned int* formats) {
                *formats = dsVIDEO_CODEC_MPEGHPART2 | dsVIDEO_CODEC_MPEG4PART10 | dsVIDEO_CODEC_MPEG2;
                return dsERR_NONE;
            }));
        ON_CALL(*p_dsVideoDeviceHalMock, dsGetVideoCodecInfo(::testing::_, ::testing::_, ::testing::_))
            .WillByDefault(::testing::Invoke([](intptr_t, dsVideoCodingFormat_t, dsVideoCodecInfo_t* info) {
                info->num_entries = 1;
                info->entries[0].profile = static_cast<decltype(info->entries[0].profile)>(1);
                info->entries[0].level = 42;
                return dsERR_NONE;
            }));
    }

    void ConfigurePowerManagerHal()
    {
        ON_CALL(*p_powerManagerHalMock, PLAT_DS_INIT())
            .WillByDefault(::testing::Return(DEEPSLEEPMGR_SUCCESS));
        ON_CALL(*p_powerManagerHalMock, PLAT_INIT())
            .WillByDefault(::testing::Return(PWRMGR_SUCCESS));
        ON_CALL(*p_powerManagerHalMock, PLAT_API_SetWakeupSrc(::testing::_, ::testing::_))
            .WillByDefault(::testing::Return(PWRMGR_SUCCESS));
        ON_CALL(*p_powerManagerHalMock, PLAT_API_GetPowerState(::testing::_))
            .WillByDefault(::testing::Invoke([](PWRMgr_PowerState_t* powerState) {
                *powerState = PWRMGR_POWERSTATE_ON;
                return PWRMGR_SUCCESS;
            }));
        ON_CALL(*p_powerManagerHalMock, PLAT_API_SetPowerState(::testing::_))
            .WillByDefault(::testing::Return(PWRMGR_SUCCESS));
        ON_CALL(*p_mfrMock, mfrGetTemperature(::testing::_, ::testing::_, ::testing::_))
            .WillByDefault(::testing::Invoke(
                [](mfrTemperatureState_t* state, int* temperature, int* wifiTemperature) {
                    *state = static_cast<mfrTemperatureState_t>(0);
                    *temperature = 90;
                    *wifiTemperature = 25;
                    return mfrERR_NONE;
                }));
    }

    void DeactivateAndWait(const char* callsign)
    {
        std::string state;
        const uint32_t stateStatus = GetPluginState(callsign, state);
        EXPECT_EQ(Core::ERROR_NONE, stateStatus);
        if (stateStatus != Core::ERROR_NONE || state == "deactivated") {
            return;
        }

        if (state == "activated" || state == "suspended") {
            (void)DeactivateService(callsign);
        }

        EXPECT_EQ(Core::ERROR_NONE,
            WaitForPluginState(callsign, "deactivated", 10000));
    }

    void ActivateAndWait(const char* callsign)
    {
        std::string state;
        if ((GetPluginState(callsign, state) == Core::ERROR_NONE) && (state == "activated")) {
            return;
        }

        (void)ActivateServiceWithRetry(callsign, 3, 500);
        EXPECT_EQ(Core::ERROR_NONE, WaitForPluginState(callsign, "activated", 10000));
    }

    DisplaySettingsL2Test()
    {
        ConfigureDeviceSettingsHal();
        ConfigurePowerManagerHal();
        ActivateAndWait("org.rdk.PowerManager");
        ActivateAndWait("org.rdk.DeviceSettings");
        ActivateAndWait("org.rdk.DisplaySettings");
    }

    ~DisplaySettingsL2Test() override
    {
        DeactivateAndWait("org.rdk.DisplaySettings");
        DeactivateAndWait("org.rdk.DeviceSettings");
        DeactivateAndWait("org.rdk.PowerManager");
    }
};

// L2 Test: Verify DisplaySettings plugin activation
TEST_F(DisplaySettingsL2Test, PluginActivationSuccess)
{
    std::string state;
    const uint32_t status = GetPluginState(DISPLAYSETTINGS_CALLSIGN, state);
    EXPECT_EQ(Core::ERROR_NONE, status);
    EXPECT_EQ(state, "activated");
}

// L2 Test: Get connected video displays
TEST_F(DisplaySettingsL2Test, GetConnectedVideoDisplaysL2)
{
    JsonObject parameters;
    JsonObject result;

    const uint32_t status = InvokeServiceMethod(
        DISPLAYSETTINGS_CALLSIGN, "getConnectedVideoDisplays", parameters, result);

    EXPECT_EQ(Core::ERROR_NONE, status);
    ASSERT_TRUE(result.HasLabel("success"));
    EXPECT_TRUE(result["success"].Boolean());
}

// L2 Test: Get connected audio ports
TEST_F(DisplaySettingsL2Test, GetConnectedAudioPortsL2)
{
    JsonObject parameters;
    JsonObject result;

    const uint32_t status = InvokeServiceMethod(
        DISPLAYSETTINGS_CALLSIGN, "getConnectedAudioPorts", parameters, result);

    EXPECT_EQ(Core::ERROR_NONE, status);
    ASSERT_TRUE(result.HasLabel("success"));
    EXPECT_TRUE(result["success"].Boolean());
}

// L2 Test: Get current resolution
TEST_F(DisplaySettingsL2Test, GetCurrentResolutionL2)
{
    JsonObject parameters;
    JsonObject result;

    const uint32_t status = InvokeServiceMethod(
        DISPLAYSETTINGS_CALLSIGN, "getCurrentResolution", parameters, result);

    EXPECT_EQ(Core::ERROR_NONE, status);
    ASSERT_TRUE(result.HasLabel("success"));
    EXPECT_TRUE(result["success"].Boolean());
}

// L2 Test: Set current resolution requires parameters
TEST_F(DisplaySettingsL2Test, SetCurrentResolutionRequiresParameters)
{
    JsonObject parameters;
    JsonObject result;

    const uint32_t status = InvokeServiceMethod(
        DISPLAYSETTINGS_CALLSIGN, "setCurrentResolution", parameters, result);

    EXPECT_EQ(Core::ERROR_NONE, status);
    ASSERT_TRUE(result.HasLabel("success"));
    EXPECT_FALSE(result["success"].Boolean());
}

// L2 Test: Set current resolution with valid parameters
TEST_F(DisplaySettingsL2Test, SetCurrentResolutionValidParameters)
{
    JsonObject parameters;
    JsonObject result;
    parameters["videoDisplay"] = "HDMI0";
    parameters["resolution"] = "1920x1080";

    const uint32_t status = InvokeServiceMethod(
        DISPLAYSETTINGS_CALLSIGN, "setCurrentResolution", parameters, result);

    EXPECT_EQ(Core::ERROR_NONE, status);
    ASSERT_TRUE(result.HasLabel("success"));
}

// L2 Test: Get zoom setting
TEST_F(DisplaySettingsL2Test, GetZoomSettingL2)
{
    JsonObject parameters;
    JsonObject result;

    const uint32_t status = InvokeServiceMethod(
        DISPLAYSETTINGS_CALLSIGN, "getZoomSetting", parameters, result);

    EXPECT_EQ(Core::ERROR_NONE, status);
    ASSERT_TRUE(result.HasLabel("success"));
    EXPECT_TRUE(result["success"].Boolean());
}

// L2 Test: Set zoom setting with valid parameter
TEST_F(DisplaySettingsL2Test, SetZoomSettingValid)
{
    JsonObject parameters;
    JsonObject result;
    parameters["zoomSetting"] = "FULL";

    const uint32_t status = InvokeServiceMethod(
        DISPLAYSETTINGS_CALLSIGN, "setZoomSetting", parameters, result);

    EXPECT_EQ(Core::ERROR_NONE, status);
    ASSERT_TRUE(result.HasLabel("success"));
}

// L2 Test: Set zoom setting with invalid parameter
TEST_F(DisplaySettingsL2Test, SetZoomSettingInvalid)
{
    JsonObject parameters;
    JsonObject result;
    parameters["zoomSetting"] = "INVALID";

    const uint32_t status = InvokeServiceMethod(
        DISPLAYSETTINGS_CALLSIGN, "setZoomSetting", parameters, result);

    EXPECT_EQ(Core::ERROR_NONE, status);
    ASSERT_TRUE(result.HasLabel("success"));
    EXPECT_FALSE(result["success"].Boolean());
}

// L2 Test: Get volume level
TEST_F(DisplaySettingsL2Test, GetVolumeLevelL2)
{
    JsonObject parameters;
    JsonObject result;
    parameters["audioPort"] = "SPDIF0";

    const uint32_t status = InvokeServiceMethod(
        DISPLAYSETTINGS_CALLSIGN, "getVolumeLevel", parameters, result);

    EXPECT_EQ(Core::ERROR_NONE, status);
    ASSERT_TRUE(result.HasLabel("success"));
}

// L2 Test: Set volume level
TEST_F(DisplaySettingsL2Test, SetVolumeLevelL2)
{
    JsonObject parameters;
    JsonObject result;
    parameters["audioPort"] = "SPDIF0";
    parameters["volumeLevel"] = 50;

    const uint32_t status = InvokeServiceMethod(
        DISPLAYSETTINGS_CALLSIGN, "setVolumeLevel", parameters, result);

    EXPECT_EQ(Core::ERROR_NONE, status);
    ASSERT_TRUE(result.HasLabel("success"));
}

// L2 Test: Get muted status
TEST_F(DisplaySettingsL2Test, GetMutedL2)
{
    JsonObject parameters;
    JsonObject result;
    parameters["audioPort"] = "SPDIF0";

    const uint32_t status = InvokeServiceMethod(
        DISPLAYSETTINGS_CALLSIGN, "getMuted", parameters, result);

    EXPECT_EQ(Core::ERROR_NONE, status);
    ASSERT_TRUE(result.HasLabel("success"));
}

// L2 Test: Set muted
TEST_F(DisplaySettingsL2Test, SetMutedL2)
{
    JsonObject parameters;
    JsonObject result;
    parameters["audioPort"] = "SPDIF0";
    parameters["muted"] = true;

    const uint32_t status = InvokeServiceMethod(
        DISPLAYSETTINGS_CALLSIGN, "setMuted", parameters, result);

    EXPECT_EQ(Core::ERROR_NONE, status);
    ASSERT_TRUE(result.HasLabel("success"));
}

// L2 Test: Get sound mode
TEST_F(DisplaySettingsL2Test, GetSoundModeL2)
{
    JsonObject parameters;
    JsonObject result;

    const uint32_t status = InvokeServiceMethod(
        DISPLAYSETTINGS_CALLSIGN, "getSoundMode", parameters, result);

    EXPECT_EQ(Core::ERROR_NONE, status);
    ASSERT_TRUE(result.HasLabel("success"));
}

// L2 Test: Set sound mode
TEST_F(DisplaySettingsL2Test, SetSoundModeL2)
{
    JsonObject parameters;
    JsonObject result;
    parameters["audioPort"] = "SPDIF0";
    parameters["soundMode"] = "MONO";

    const uint32_t status = InvokeServiceMethod(
        DISPLAYSETTINGS_CALLSIGN, "setSoundMode", parameters, result);

    EXPECT_EQ(Core::ERROR_NONE, status);
    ASSERT_TRUE(result.HasLabel("success"));
}

// L2 Test: Get TV HDR support
TEST_F(DisplaySettingsL2Test, GetTvHDRSupportL2)
{
    JsonObject parameters;
    JsonObject result;

    const uint32_t status = InvokeServiceMethod(
        DISPLAYSETTINGS_CALLSIGN, "getTvHDRSupport", parameters, result);

    EXPECT_EQ(Core::ERROR_NONE, status);
    ASSERT_TRUE(result.HasLabel("success"));
}

// L2 Test: Get active input
TEST_F(DisplaySettingsL2Test, GetActiveInputL2)
{
    JsonObject parameters;
    JsonObject result;

    const uint32_t status = InvokeServiceMethod(
        DISPLAYSETTINGS_CALLSIGN, "getActiveInput", parameters, result);

    EXPECT_EQ(Core::ERROR_NONE, status);
    ASSERT_TRUE(result.HasLabel("success"));
}

// L2 Test: Get supported resolutions
TEST_F(DisplaySettingsL2Test, GetSupportedResolutionsL2)
{
    JsonObject parameters;
    JsonObject result;

    const uint32_t status = InvokeServiceMethod(
        DISPLAYSETTINGS_CALLSIGN, "getSupportedResolutions", parameters, result);

    EXPECT_EQ(Core::ERROR_NONE, status);
    ASSERT_TRUE(result.HasLabel("success"));
    EXPECT_TRUE(result["success"].Boolean());
}

// L2 Test: Get supported audio ports
TEST_F(DisplaySettingsL2Test, GetSupportedAudioPortsL2)
{
    JsonObject parameters;
    JsonObject result;

    const uint32_t status = InvokeServiceMethod(
        DISPLAYSETTINGS_CALLSIGN, "getSupportedAudioPorts", parameters, result);

    EXPECT_EQ(Core::ERROR_NONE, status);
    ASSERT_TRUE(result.HasLabel("success"));
    EXPECT_TRUE(result["success"].Boolean());
}

// L2 Test: Get supported audio modes
TEST_F(DisplaySettingsL2Test, GetSupportedAudioModesL2)
{
    JsonObject parameters;
    JsonObject result;
    parameters["audioPort"] = "SPDIF0";

    const uint32_t status = InvokeServiceMethod(
        DISPLAYSETTINGS_CALLSIGN, "getSupportedAudioModes", parameters, result);

    EXPECT_EQ(Core::ERROR_NONE, status);
    ASSERT_TRUE(result.HasLabel("success"));
}

// L2 Test: Get audio ducking requires mode parameter
TEST_F(DisplaySettingsL2Test, SetAudioDuckingRejectsMissingMode)
{
    JsonObject parameters;
    JsonObject result;

    const uint32_t status = InvokeServiceMethod(
        DISPLAYSETTINGS_CALLSIGN, "setAudioDucking", parameters, result);

    EXPECT_EQ(Core::ERROR_NONE, status);
    ASSERT_TRUE(result.HasLabel("success"));
    EXPECT_FALSE(result["success"].Boolean());
}

// L2 Test: Set audio ducking mute mode
TEST_F(DisplaySettingsL2Test, SetAudioDuckingMuteMode)
{
    JsonObject parameters;
    JsonObject result;
    parameters["mode"] = "mute";
    parameters["mute"] = true;
    parameters["audioPort"] = "SPDIF0";

    const uint32_t status = InvokeServiceMethod(
        DISPLAYSETTINGS_CALLSIGN, "setAudioDucking", parameters, result);

    EXPECT_EQ(Core::ERROR_NONE, status);
    ASSERT_TRUE(result.HasLabel("success"));
}

// L2 Test: Get bass enhancer
TEST_F(DisplaySettingsL2Test, GetBassEnhancerL2)
{
    JsonObject parameters;
    JsonObject result;
    parameters["audioPort"] = "SPDIF0";

    const uint32_t status = InvokeServiceMethod(
        DISPLAYSETTINGS_CALLSIGN, "getBassEnhancer", parameters, result);

    EXPECT_EQ(Core::ERROR_NONE, status);
    ASSERT_TRUE(result.HasLabel("success"));
}

// L2 Test: Set bass enhancer
TEST_F(DisplaySettingsL2Test, SetBassEnhancerL2)
{
    JsonObject parameters;
    JsonObject result;
    parameters["audioPort"] = "SPDIF0";
    parameters["boost"] = 1;

    const uint32_t status = InvokeServiceMethod(
        DISPLAYSETTINGS_CALLSIGN, "setBassEnhancer", parameters, result);

    EXPECT_EQ(Core::ERROR_NONE, status);
    ASSERT_TRUE(result.HasLabel("success"));
}

// L2 Test: Get DRC mode
TEST_F(DisplaySettingsL2Test, GetDRCModeL2)
{
    JsonObject parameters;
    JsonObject result;
    parameters["audioPort"] = "SPDIF0";

    const uint32_t status = InvokeServiceMethod(
        DISPLAYSETTINGS_CALLSIGN, "getDRCMode", parameters, result);

    EXPECT_EQ(Core::ERROR_NONE, status);
    ASSERT_TRUE(result.HasLabel("success"));
}

// L2 Test: Set DRC mode
TEST_F(DisplaySettingsL2Test, SetDRCModeL2)
{
    JsonObject parameters;
    JsonObject result;
    parameters["audioPort"] = "SPDIF0";
    parameters["mode"] = 1;

    const uint32_t status = InvokeServiceMethod(
        DISPLAYSETTINGS_CALLSIGN, "setDRCMode", parameters, result);

    EXPECT_EQ(Core::ERROR_NONE, status);
    ASSERT_TRUE(result.HasLabel("success"));
}

} // namespace
