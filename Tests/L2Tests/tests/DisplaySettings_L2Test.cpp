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
#include <chrono>
#include <thread>

#include "L2Tests.h"
#include "L2TestsMock.h"
#include "DisplaySettings.h"

using namespace WPEFramework;

namespace {
constexpr const char* kDisplaySettingsCallsign = "org.rdk.DisplaySettings.1";
constexpr const char* kDisplaySettingsV2Callsign = "org.rdk.DisplaySettings.2";
}

class WPEFramework::Plugin::DisplaySettingsL2TestAccess {
public:
    static void AudioLifecycle(WPEFramework::Plugin::DisplaySettings& plugin)
    {
        plugin.AudioPortsReInitialize();
        plugin.InitAudioPorts();
        plugin.onPowerModeChanged(
            Exchange::IPowerManager::POWER_STATE_STANDBY,
            Exchange::IPowerManager::POWER_STATE_STANDBY);
        WPEFramework::Plugin::DisplaySettings::initAudioPortsWorker();
    }

    static void ResolutionAndDisplay(
        WPEFramework::Plugin::DisplaySettings& plugin)
    {
        plugin.OnDSResolutionPreChange();
        plugin.OnDSResolutionPostChange(1920, 1080);
        plugin.OnDSDisplayRxSense(
            static_cast<uint32_t>(
                Exchange::IDeviceSettingsDisplay::DS_DISPLAY_RXSENSE_ON));
        plugin.OnDSDisplayRxSense(
            static_cast<uint32_t>(
                Exchange::IDeviceSettingsDisplay::DS_DISPLAY_RXSENSE_OFF));
        plugin.OnDSHDMIInEventHotPlug(0, true);
        plugin.OnDSHDMIInEventHotPlug(0, false);
        plugin.OnDSAudioPortStateChanged(
            static_cast<uint32_t>(
                Exchange::IDeviceSettingsAudio::AUDIO_PORT_STATE_INITIALIZED));
        plugin.registerDsEventHandlers();
    }

    static void CECUnavailablePaths(WPEFramework::Plugin::DisplaySettings& plugin)
    {
        plugin.getHdmiCecSinkPlugin();
        (void)plugin.subscribeForHdmiCecSinkEvent("unsupportedEvent");
        (void)plugin.getHdmiCecSinkCecEnableStatus();
        (void)plugin.getHdmiCecSinkAudioDeviceConnectedStatus();
        (void)plugin.setUpHdmiCecSinkArcRouting(true);
        (void)plugin.setUpHdmiCecSinkArcRouting(false);
        (void)plugin.requestShortAudioDescriptor();
        (void)plugin.requestAudioDevicePowerStatus();
        (void)plugin.requestDeviceAudioStatus();
        (void)plugin.sendHdmiCecSinkAudioDevicePowerOn();
        (void)plugin.sendUserControlPressCommand(67);
        plugin.checkCecEnabledAndNotifyAudioPowerOn();
        plugin.onTimer();
        plugin.onWarmupTimerExpired();
        plugin.checkAudioDeviceDetectionTimer();
        plugin.checkAudioDevicePowerStatusTimer();
    }

    static void StateMachinePaths(WPEFramework::Plugin::DisplaySettings& plugin)
    {
        plugin.m_systemAudioMode_Power_RequestedAndReceived = true;
        plugin.m_currentArcRoutingState = plugin.ARC_STATE_ARC_TERMINATED;
        plugin.m_AudioDeviceSADState = plugin.AUDIO_DEVICE_SAD_UNKNOWN;
        JsonObject arc;
        arc["status"] = "success";
        plugin.processARCInitiationEvent(arc);

        plugin.m_AudioDeviceSADState = plugin.AUDIO_DEVICE_SAD_REQUESTED;
        JsonArray descriptors;
        descriptors.Add(0x107);
        JsonObject sad;
        sad["shortAudioDescriptor"] = descriptors;
        plugin.processShortAudioDescriptorEvent(sad);

        JsonObject power;
        power["powerStatus"] = "0";
        plugin.processAudioDevicePowerStatusEvent(power);
        power["powerStatus"] = "1";
        plugin.processAudioDevicePowerStatusEvent(power);
        power["powerStatus"] = "2";
        plugin.processAudioDevicePowerStatusEvent(power);

        JsonObject mode;
        mode["audioMode"] = "On";
        plugin.onSystemAudioModeEventHandler(mode);
        mode["audioMode"] = "Off";
        plugin.onSystemAudioModeEventHandler(mode);

        JsonObject status;
        status["volumeLevel"] = "50";
        status["muteStatus"] = "1";
        plugin.onArcAudioStatusEventHandler(status);

        JsonObject connected;
        connected["audioDeviceConnected"] = "true";
        plugin.onAudioDeviceConnectedStatusEventHandler(connected);
        connected["audioDeviceConnected"] = "false";
        plugin.onAudioDeviceConnectedStatusEventHandler(connected);

        JsonObject cec;
        cec["cecEnable"] = "true";
        plugin.onCecEnabledEventHandler(cec);
        cec["cecEnable"] = "false";
        plugin.onCecEnabledEventHandler(cec);

        plugin.m_currentArcRoutingState = plugin.ARC_STATE_ARC_INITIATED;
        plugin.onARCTerminationEventHandler(arc);
        plugin.processARCEarcDisabledEvent();
        plugin.checkSADUpdate();
        plugin.checkArcDeviceConnected();

        plugin.onARCInitiationEventHandler(arc);
        plugin.onShortAudioDescriptorEventHandler(sad);
        plugin.onAudioDevicePowerStatusEventHandler(power);
    }

    static void QueueAndRequestPaths(WPEFramework::Plugin::DisplaySettings& plugin)
    {
        plugin.sendMsgToQueue(
            WPEFramework::Plugin::DisplaySettings::REQUEST_SHORT_AUDIO_DESCRIPTOR,
            nullptr);
        plugin.sendMsgToQueue(
            WPEFramework::Plugin::DisplaySettings::REQUEST_AUDIO_DEVICE_POWER_STATUS,
            nullptr);
        plugin.sendMsgToQueue(
            WPEFramework::Plugin::DisplaySettings::SEND_DEVICE_AUDIO_STATUS,
            nullptr);
        plugin.sendMsgToQueue(
            WPEFramework::Plugin::DisplaySettings::SEND_REQUEST_ARC_INITIATION,
            nullptr);
        plugin.sendMsgToQueue(
            WPEFramework::Plugin::DisplaySettings::SEND_REQUEST_ARC_TERMINATION,
            nullptr);
        EXPECT_EQ(Core::ERROR_NONE, plugin.Request("GAME"));
        EXPECT_EQ(Core::ERROR_NONE, plugin.Request("VIDEO"));
    }

    static void HeaderDelegatePaths(WPEFramework::Plugin::DisplaySettings& plugin)
    {
        auto* optimizer =
            static_cast<Exchange::IDeviceOptimizeStateActivator*>(
                plugin.QueryInterface(Exchange::IDeviceOptimizeStateActivator::ID));
        ASSERT_NE(optimizer, nullptr);
        optimizer->Release();

        auto checkInterface = [](auto* notification, uint32_t id) {
            void* queried = notification->QueryInterface(id);
            ASSERT_NE(queried, nullptr);
            static_cast<Core::IUnknown*>(queried)->Release();
        };
        checkInterface(&plugin._DSAudioNotification,
            Exchange::IDeviceSettingsAudio::INotification::ID);
        checkInterface(&plugin._DSHDMIInNotification,
            Exchange::IDeviceSettingsHDMIIn::INotification::ID);
        checkInterface(&plugin._DSDisplayNotification,
            Exchange::IDeviceSettingsDisplay::INotification::ID);
        checkInterface(&plugin._DSDisplayHotPlugNotification,
            Exchange::IDeviceSettingsDisplay::IDisplayHDMIHotPlugNotification::ID);
        checkInterface(&plugin._DSVideoPortNotification,
            Exchange::IDeviceSettingsVideoPort::INotification::ID);
        checkInterface(&plugin._DSVideoDeviceNotification,
            Exchange::IDeviceSettingsVideoDevice::INotification::ID);

        (&plugin._DSVideoPortNotification)->OnHDCPStatusChange(
            static_cast<Exchange::IDeviceSettingsVideoPort::HDCPStatus>(0));
        (&plugin._DSVideoDeviceNotification)->OnDisplayFrameratePreChange("");
        (&plugin._DSVideoDeviceNotification)->OnDisplayFrameratePostChange("");

        auto* power = plugin._pwrMgrNotification.baseInterface<
            Exchange::IPowerManager::IModeChangedNotification>();
        ASSERT_NE(power, nullptr);
        checkInterface(power,
            Exchange::IPowerManager::IModeChangedNotification::ID);
        power->OnPowerModeChanged(
            Exchange::IPowerManager::POWER_STATE_STANDBY,
            Exchange::IPowerManager::POWER_STATE_STANDBY);
        EXPECT_TRUE(plugin.Information().empty());
    }

    static void CloseDeviceSettings(
        WPEFramework::Plugin::DisplaySettings& plugin)
    {
        plugin.Close();
    }
};

using DisplaySettingsL2TestAccess = WPEFramework::Plugin::DisplaySettingsL2TestAccess;

class DisplaySettingsL2Test : public L2TestMocks {
protected:
    dsVideoFormatUpdateCB_t m_videoFormatUpdateCB = nullptr;
    dsAudioOutPortConnectCB_t m_audioOutConnectCB = nullptr;
    dsAudioFormatUpdateCB_t m_audioFormatUpdateCB = nullptr;
    dsAtmosCapsChangeCB_t m_atmosCapabilityCB = nullptr;
    dsDisplayEventCallback_t m_displayEventCB = nullptr;
    dsHdmiInConnectCB_t m_hdmiInConnectCB = nullptr;
    dsRegisterFrameratePreChangeCB_t m_frameRatePreCB = nullptr;
    dsRegisterFrameratePostChangeCB_t m_frameRatePostCB = nullptr;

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
        ON_CALL(*p_dsAudioHalMock, dsGetAudioFormat(::testing::_, ::testing::_))
            .WillByDefault(::testing::Invoke([](intptr_t, dsAudioFormat_t* format) {
                *format = dsAUDIO_FORMAT_PCM;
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
        ON_CALL(*p_dsVideoPortHalMock, dsVideoFormatUpdateRegisterCB(::testing::_))
            .WillByDefault(::testing::Invoke(
                [&](dsVideoFormatUpdateCB_t callback) {
                    m_videoFormatUpdateCB = callback;
                    return dsERR_NONE;
                }));
        ON_CALL(*p_dsAudioHalMock, dsAudioOutRegisterConnectCB(::testing::_))
            .WillByDefault(::testing::Invoke(
                [&](dsAudioOutPortConnectCB_t callback) {
                    m_audioOutConnectCB = callback;
                    return dsERR_NONE;
                }));
        ON_CALL(*p_dsAudioHalMock, dsAudioFormatUpdateRegisterCB(::testing::_))
            .WillByDefault(::testing::Invoke(
                [&](dsAudioFormatUpdateCB_t callback) {
                    m_audioFormatUpdateCB = callback;
                    return dsERR_NONE;
                }));
        ON_CALL(*p_dsAudioHalMock, dsAudioAtmosCapsChangeRegisterCB(::testing::_))
            .WillByDefault(::testing::Invoke(
                [&](dsAtmosCapsChangeCB_t callback) {
                    m_atmosCapabilityCB = callback;
                    return dsERR_NONE;
                }));
        ON_CALL(*p_dsDisplayHalMock, dsRegisterDisplayEventCallback(::testing::_, ::testing::_))
            .WillByDefault(::testing::Invoke(
                [&](intptr_t, dsDisplayEventCallback_t callback) {
                    m_displayEventCB = callback;
                    return dsERR_NONE;
                }));
        ON_CALL(*p_dsHdmiInHalMock, dsHdmiInRegisterConnectCB(::testing::_))
            .WillByDefault(::testing::Invoke(
                [&](dsHdmiInConnectCB_t callback) {
                    m_hdmiInConnectCB = callback;
                    return dsERR_NONE;
                }));
        ON_CALL(*p_dsVideoDeviceHalMock,
                dsRegisterFrameratePreChangeCB(::testing::_))
            .WillByDefault(::testing::Invoke(
                [&](dsRegisterFrameratePreChangeCB_t callback) {
                    m_frameRatePreCB = callback;
                    return dsERR_NONE;
                }));
        ON_CALL(*p_dsVideoDeviceHalMock,
                dsRegisterFrameratePostChangeCB(::testing::_))
            .WillByDefault(::testing::Invoke(
                [&](dsRegisterFrameratePostChangeCB_t callback) {
                    m_frameRatePostCB = callback;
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

    void WaitForEventDispatch()
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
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

TEST_F(DisplaySettingsL2Test, SetAudioDuckingRejectsMissingMode)
{
    JsonObject parameters;
    JsonObject result;

    const uint32_t status = InvokeServiceMethod(
        kDisplaySettingsCallsign, "setAudioDucking", parameters, result);

    EXPECT_EQ(Core::ERROR_NONE, status);
    ASSERT_TRUE(result.HasLabel("success"));
    EXPECT_FALSE(result["success"].Boolean());
}

TEST_F(DisplaySettingsL2Test, SetEnableVideoPortRejectsMissingDisplay)
{
    JsonObject parameters;
    JsonObject result;
    parameters["enable"] = true;

    const uint32_t status = InvokeServiceMethod(
        kDisplaySettingsCallsign, "setEnableVideoPort", parameters, result);

    EXPECT_EQ(Core::ERROR_NONE, status);
    ASSERT_TRUE(result.HasLabel("success"));
    EXPECT_FALSE(result["success"].Boolean());
}

TEST_F(DisplaySettingsL2Test, SetAudioDuckingRejectsInvalidMode)
{
    JsonObject parameters;
    JsonObject result;
    parameters["mode"] = "invalid_mode";

    const uint32_t status = InvokeServiceMethod(
        kDisplaySettingsCallsign, "setAudioDucking", parameters, result);

    EXPECT_EQ(Core::ERROR_NONE, status);
    ASSERT_TRUE(result.HasLabel("success"));
    EXPECT_FALSE(result["success"].Boolean());
}

TEST_F(DisplaySettingsL2Test, SetAudioDuckingRejectsMissingMute)
{
    JsonObject parameters;
    JsonObject result;
    parameters["mode"] = "mute";

    const uint32_t status = InvokeServiceMethod(
        kDisplaySettingsCallsign, "setAudioDucking", parameters, result);

    EXPECT_EQ(Core::ERROR_NONE, status);
    ASSERT_TRUE(result.HasLabel("success"));
    EXPECT_FALSE(result["success"].Boolean());
}

TEST_F(DisplaySettingsL2Test, SetAudioDuckingMuteSucceeds)
{
    JsonObject parameters;
    JsonObject result;
    parameters["mode"] = "mute";
    parameters["mute"] = true;
    parameters["audioPort"] = "SPDIF0";

    const uint32_t status = InvokeServiceMethod(
        kDisplaySettingsCallsign, "setAudioDucking", parameters, result);

    EXPECT_EQ(Core::ERROR_NONE, status);
    ASSERT_TRUE(result.HasLabel("success"));
    EXPECT_TRUE(result["success"].Boolean());
}

TEST_F(DisplaySettingsL2Test, SetAudioDuckingAttenuateSucceeds)
{
    JsonObject parameters;
    JsonObject result;
    parameters["mode"] = "attenuate";
    parameters["enable"] = true;
    parameters["relative"] = true;
    parameters["volume"] = 0.37;
    parameters["audioPort"] = "SPDIF0";

    const uint32_t status = InvokeServiceMethod(
        kDisplaySettingsCallsign, "setAudioDucking", parameters, result);

    EXPECT_EQ(Core::ERROR_NONE, status);
    ASSERT_TRUE(result.HasLabel("success"));
    EXPECT_TRUE(result["success"].Boolean());
}

TEST_F(DisplaySettingsL2Test, SetAudioDuckingRawRelativeStartSucceeds)
{
    JsonObject parameters;
    JsonObject result;
    parameters["mode"] = "raw";
    parameters["action"] = "start";
    parameters["duckingType"] = "relative";
    parameters["level"] = 56;
    parameters["audioPort"] = "SPDIF0";

    const uint32_t status = InvokeServiceMethod(
        kDisplaySettingsCallsign, "setAudioDucking", parameters, result);

    EXPECT_EQ(Core::ERROR_NONE, status);
    ASSERT_TRUE(result.HasLabel("success"));
    EXPECT_TRUE(result["success"].Boolean());
}

TEST_F(DisplaySettingsL2Test, SetAudioDuckingRawAbsoluteStopSucceeds)
{
    JsonObject parameters;
    JsonObject result;
    parameters["mode"] = "raw";
    parameters["action"] = "stop";
    parameters["duckingType"] = "absolute";
    parameters["level"] = 100;
    parameters["audioPort"] = "SPDIF0";

    const uint32_t status = InvokeServiceMethod(
        kDisplaySettingsCallsign, "setAudioDucking", parameters, result);

    EXPECT_EQ(Core::ERROR_NONE, status);
    ASSERT_TRUE(result.HasLabel("success"));
    EXPECT_TRUE(result["success"].Boolean());
}

TEST_F(DisplaySettingsL2Test, SetAudioDuckingRejectsInvalidAttenuateVolume)
{
    JsonObject parameters;
    JsonObject result;
    parameters["mode"] = "attenuate";
    parameters["enable"] = true;
    parameters["relative"] = false;
    parameters["volume"] = 1.5;

    const uint32_t status = InvokeServiceMethod(
        kDisplaySettingsCallsign, "setAudioDucking", parameters, result);

    EXPECT_EQ(Core::ERROR_NONE, status);
    ASSERT_TRUE(result.HasLabel("success"));
    EXPECT_FALSE(result["success"].Boolean());
}

TEST_F(DisplaySettingsL2Test, SetAudioDuckingRejectsInvalidRawLevel)
{
    JsonObject parameters;
    JsonObject result;
    parameters["mode"] = "raw";
    parameters["action"] = "start";
    parameters["duckingType"] = "absolute";
    parameters["level"] = 101;

    const uint32_t status = InvokeServiceMethod(
        kDisplaySettingsCallsign, "setAudioDucking", parameters, result);

    EXPECT_EQ(Core::ERROR_NONE, status);
    ASSERT_TRUE(result.HasLabel("success"));
    EXPECT_FALSE(result["success"].Boolean());
}

TEST_F(DisplaySettingsL2Test, SetAudioDuckingRejectsInvalidRawAction)
{
    JsonObject parameters;
    JsonObject result;
    parameters["mode"] = "raw";
    parameters["action"] = "pause";
    parameters["duckingType"] = "relative";
    parameters["level"] = 40;

    const uint32_t status = InvokeServiceMethod(
        kDisplaySettingsCallsign, "setAudioDucking", parameters, result);

    EXPECT_EQ(Core::ERROR_NONE, status);
    ASSERT_TRUE(result.HasLabel("success"));
    EXPECT_FALSE(result["success"].Boolean());
}

TEST_F(DisplaySettingsL2Test, SetAudioDuckingRejectsInvalidRawType)
{
    JsonObject parameters;
    JsonObject result;
    parameters["mode"] = "raw";
    parameters["action"] = "start";
    parameters["duckingType"] = "bad_type";
    parameters["level"] = 40;

    const uint32_t status = InvokeServiceMethod(
        kDisplaySettingsCallsign, "setAudioDucking", parameters, result);

    EXPECT_EQ(Core::ERROR_NONE, status);
    ASSERT_TRUE(result.HasLabel("success"));
    EXPECT_FALSE(result["success"].Boolean());
}

TEST_F(DisplaySettingsL2Test, SetEnableVideoPortDisablesConnectedDisplay)
{
    JsonObject parameters;
    JsonObject result;
    parameters["videoDisplay"] = "Internal0";
    parameters["enable"] = false;

    EXPECT_CALL(*p_dsVideoPortHalMock, dsEnableVideoPort(::testing::_, false))
        .WillOnce(::testing::Return(dsERR_NONE));

    const uint32_t status = InvokeServiceMethod(
        kDisplaySettingsCallsign, "setEnableVideoPort", parameters, result);

    EXPECT_EQ(Core::ERROR_NONE, status);
    ASSERT_TRUE(result.HasLabel("success"));
    EXPECT_TRUE(result["success"].Boolean());
}

TEST_F(DisplaySettingsL2Test, SetEnableVideoPortIgnoresDisplayConnectionState)
{
    // setEnableVideoPort enables/disables the video port itself and does not
    // gate on the display's connection state, so the call should still reach
    // the HAL and succeed even when the display is reported as disconnected.
    JsonObject parameters;
    JsonObject result;
    parameters["videoDisplay"] = "Internal0";
    parameters["enable"] = false;

    ON_CALL(*p_dsVideoPortHalMock, dsIsDisplayConnected(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke([](intptr_t, bool* connected) {
            *connected = false;
            return dsERR_NONE;
        }));
    EXPECT_CALL(*p_dsVideoPortHalMock, dsEnableVideoPort(::testing::_, false))
        .WillOnce(::testing::Return(dsERR_NONE));

    const uint32_t status = InvokeServiceMethod(
        kDisplaySettingsCallsign, "setEnableVideoPort", parameters, result);

    EXPECT_EQ(Core::ERROR_NONE, status);
    ASSERT_TRUE(result.HasLabel("success"));
    EXPECT_TRUE(result["success"].Boolean());
}

TEST_F(DisplaySettingsL2Test, SetEnableVideoPortReportsHalFailure)
{
    JsonObject parameters;
    JsonObject result;
    parameters["videoDisplay"] = "Internal0";
    parameters["enable"] = true;

    EXPECT_CALL(*p_dsVideoPortHalMock, dsEnableVideoPort(::testing::_, true))
        .WillOnce(::testing::Return(dsERR_GENERAL));

    const uint32_t status = InvokeServiceMethod(
        kDisplaySettingsCallsign, "setEnableVideoPort", parameters, result);

    EXPECT_EQ(Core::ERROR_NONE, status);
    ASSERT_TRUE(result.HasLabel("success"));
    EXPECT_FALSE(result["success"].Boolean());
}

TEST_F(DisplaySettingsL2Test, GetEnableVideoPortReturnsHalState)
{
    JsonObject parameters;
    JsonObject result;
    parameters["videoDisplay"] = "Internal0";

    ON_CALL(*p_dsVideoPortHalMock, dsIsVideoPortEnabled(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke([](intptr_t, bool* enabled) {
            *enabled = false;
            return dsERR_NONE;
        }));

    const uint32_t status = InvokeServiceMethod(
        kDisplaySettingsCallsign, "getEnableVideoPort", parameters, result);

    EXPECT_EQ(Core::ERROR_NONE, status);
    ASSERT_TRUE(result.HasLabel("success"));
    EXPECT_TRUE(result["success"].Boolean());
    ASSERT_TRUE(result.HasLabel("enable"));
    EXPECT_FALSE(result["enable"].Boolean());
}

TEST_F(DisplaySettingsL2Test, GetSupportedVideoCodingFormatsReturnsHalCapabilities)
{
    JsonObject parameters;
    JsonObject result;

    const uint32_t status = InvokeServiceMethod(
        kDisplaySettingsCallsign, "getSupportedVideoCodingFormats", parameters, result);

    EXPECT_EQ(Core::ERROR_NONE, status);
    ASSERT_TRUE(result.HasLabel("success"));
    EXPECT_TRUE(result["success"].Boolean());
    ASSERT_TRUE(result.HasLabel("supportedFormats"));
    EXPECT_EQ(3u, result["supportedFormats"].Array().Length());
}

TEST_F(DisplaySettingsL2Test, GetSupportedVideoCodingFormatsReportsMissingVideoDevice)
{
    JsonObject parameters;
    JsonObject result;

    ON_CALL(*p_dsVideoDeviceHalMock, dsGetVideoDevice(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));

    const uint32_t status = InvokeServiceMethod(
        kDisplaySettingsCallsign, "getSupportedVideoCodingFormats", parameters, result);

    EXPECT_EQ(Core::ERROR_NONE, status);
    ASSERT_TRUE(result.HasLabel("success"));
    EXPECT_FALSE(result["success"].Boolean());
}

TEST_F(DisplaySettingsL2Test, GetVideoCodecInfoRejectsUnsupportedCodec)
{
    JsonObject parameters;
    JsonObject result;
    parameters["codec"] = "VP9";

    const uint32_t status = InvokeServiceMethod(
        kDisplaySettingsCallsign, "getVideoCodecInfo", parameters, result);

    EXPECT_EQ(Core::ERROR_NONE, status);
    ASSERT_TRUE(result.HasLabel("success"));
    EXPECT_FALSE(result["success"].Boolean());
}

TEST_F(DisplaySettingsL2Test, GetVideoCodecInfoMapsH264)
{
    JsonObject parameters;
    JsonObject result;
    parameters["codec"] = "H264";

    const uint32_t status = InvokeServiceMethod(
        kDisplaySettingsCallsign, "getVideoCodecInfo", parameters, result);

    EXPECT_EQ(Core::ERROR_NONE, status);
    ASSERT_TRUE(result.HasLabel("success"));
    EXPECT_TRUE(result["success"].Boolean());
    ASSERT_TRUE(result.HasLabel("entries"));
    EXPECT_EQ(1u, result["entries"].Array().Length());
}

TEST_F(DisplaySettingsL2Test, GetVideoCodecInfoMapsMpeg2)
{
    JsonObject parameters;
    JsonObject result;
    parameters["codec"] = "MPEG2";

    const uint32_t status = InvokeServiceMethod(
        kDisplaySettingsCallsign, "getVideoCodecInfo", parameters, result);

    EXPECT_EQ(Core::ERROR_NONE, status);
    ASSERT_TRUE(result.HasLabel("success"));
    EXPECT_TRUE(result["success"].Boolean());
    ASSERT_TRUE(result.HasLabel("entries"));
    EXPECT_EQ(1u, result["entries"].Array().Length());
}

TEST_F(DisplaySettingsL2Test, GetSupportedResolutionsReturnsEmptyWhenDisplayDisconnected)
{
    JsonObject parameters;
    JsonObject result;

    ON_CALL(*p_dsVideoPortHalMock, dsIsDisplayConnected(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke([](intptr_t, bool* connected) {
            *connected = false;
            return dsERR_NONE;
        }));

    const uint32_t status = InvokeServiceMethod(
        kDisplaySettingsCallsign, "getSupportedResolutions", parameters, result);

    EXPECT_EQ(Core::ERROR_NONE, status);
    ASSERT_TRUE(result.HasLabel("success"));
    EXPECT_TRUE(result["success"].Boolean());
    ASSERT_TRUE(result.HasLabel("supportedResolutions"));
    EXPECT_EQ(0u, result["supportedResolutions"].Array().Length());
}

TEST_F(DisplaySettingsL2Test, GetSupportedResolutionsReturnsCapabilitiesWhenConnected)
{
    JsonObject parameters;
    JsonObject result;
    parameters["videoDisplay"] = "INTERNAL";

    const uint32_t status = InvokeServiceMethod(
        kDisplaySettingsCallsign, "getSupportedResolutions", parameters, result);

    EXPECT_EQ(Core::ERROR_NONE, status);
    ASSERT_TRUE(result.HasLabel("success"));
    EXPECT_TRUE(result["success"].Boolean());
    ASSERT_TRUE(result.HasLabel("supportedResolutions"));
}

TEST_F(DisplaySettingsL2Test, GetSupportedResolutionsUsesDefaultPort)
{
    JsonObject parameters;
    JsonObject result;

    const uint32_t status = InvokeServiceMethod(
        kDisplaySettingsCallsign, "getSupportedResolutions", parameters, result);

    EXPECT_EQ(Core::ERROR_NONE, status);
    ASSERT_TRUE(result.HasLabel("success"));
    EXPECT_TRUE(result["success"].Boolean());
    ASSERT_TRUE(result.HasLabel("supportedResolutions"));
}

TEST_F(DisplaySettingsL2Test, CoversDisplayInformationEndpoints)
{
    const std::vector<const char*> methods = {
        "getConnectedVideoDisplays",
        "getConnectedAudioPorts",
        "getSupportedVideoDisplays",
        "getSupportedTvResolutions",
        "getSupportedSettopResolutions",
        "getSupportedAudioPorts",
        "getSupportedAudioModes",
        "getCurrentResolution",
        "getAudioFormat",
        "getVideoFormat",
        "getColorDepthCapabilities",
        "getCurrentOutputSettings",
        "getZoomSetting",
        "getTVHDRCapabilities",
        "getSinkAtmosCapability",
    };

    for (const char* method : methods) {
        JsonObject parameters;
        JsonObject result;
        const uint32_t status = InvokeServiceMethod(
            kDisplaySettingsCallsign, method, parameters, result);

        SCOPED_TRACE(method);
        EXPECT_EQ(Core::ERROR_NONE, status);
        EXPECT_TRUE(result.HasLabel("success"));
    }
}

TEST_F(DisplaySettingsL2Test, CoversAudioControlEndpointsWithDefaultParameters)
{
    const std::vector<const char*> methods = {
        "getBassEnhancer", "isSurroundDecoderEnabled", "getDRCMode",
        "getSurroundVirtualizer", "getMISteering", "getGain", "getMuted",
        "getVolumeLevel", "getMS12AudioCompression", "getDolbyVolumeMode",
        "getDialogEnhancement", "getIntelligentEqualizerMode",
        "getGraphicEqualizerMode", "getMS12AudioProfile",
        "getSupportedMS12AudioProfiles", "getAssociatedAudioMixing",
        "getFaderControl", "getPrimaryLanguage", "getSecondaryLanguage",
        "getAudioDelay", "getSinkAtmosCapability", "getPreferredColorDepth",
        "getColorDepthCapabilities", "getSupportedMS12Config", "getAudioEncoding",
        "getDisplayAspectRatio"
    };

    for (const char* method : methods) {
        JsonObject parameters;
        JsonObject result;
        const uint32_t status = InvokeServiceMethod(
            kDisplaySettingsCallsign, method, parameters, result);

        SCOPED_TRACE(method);
        EXPECT_EQ(Core::ERROR_NONE, status);
        EXPECT_TRUE(result.HasLabel("success"));
    }
}

TEST_F(DisplaySettingsL2Test, RejectsInvalidZoomSetting)
{
    JsonObject parameters;
    JsonObject result;
    parameters["zoomSetting"] = "invalid";

    const uint32_t status = InvokeServiceMethod(
        kDisplaySettingsCallsign, "setZoomSetting", parameters, result);

    EXPECT_EQ(Core::ERROR_NONE, status);
    ASSERT_TRUE(result.HasLabel("success"));
    EXPECT_FALSE(result["success"].Boolean());
}

TEST_F(DisplaySettingsL2Test, CoversRegisteredDisplaySettingsEndpoints)
{
    const std::vector<const char*> endpoints = {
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
        "getVolumeLeveller",
        "getBassEnhancer",
        "isSurroundDecoderEnabled",
        "getDRCMode",
        "getSurroundVirtualizer",
        "setVolumeLeveller",
        "setBassEnhancer",
        "enableSurroundDecoder",
        "setSurroundVirtualizer",
        "setMISteering",
        "setGain",
        "getGain",
        "setMuted",
        "getMuted",
        "setVolumeLevel",
        "getVolumeLevel",
        "setDRCMode",
        "getMISteering",
        "setMS12AudioCompression",
        "getMS12AudioCompression",
        "setDolbyVolumeMode",
        "getDolbyVolumeMode",
        "setDialogEnhancement",
        "getDialogEnhancement",
        "setIntelligentEqualizerMode",
        "getIntelligentEqualizerMode",
        "setGraphicEqualizerMode",
        "getGraphicEqualizerMode",
        "setMS12AudioProfile",
        "getMS12AudioProfile",
        "getSupportedMS12AudioProfiles",
        "resetDialogEnhancement",
        "resetBassEnhancer",
        "resetSurroundVirtualizer",
        "resetVolumeLeveller",
        "setAssociatedAudioMixing",
        "getAssociatedAudioMixing",
        "setFaderControl",
        "getFaderControl",
        "setPrimaryLanguage",
        "getPrimaryLanguage",
        "setSecondaryLanguage",
        "getSecondaryLanguage",
        "getAudioDelay",
        "setAudioDelay",
        "getSinkAtmosCapability",
        "setAudioAtmosOutputMode",
        "setForceHDRMode",
        "getTVHDRCapabilities",
        "isConnectedDeviceRepeater",
        "getDefaultResolution",
        "setScartParameter",
        "getSettopMS12Capabilities",
        "getSettopAudioCapabilities",
        "setMS12ProfileSettingsOverride",
        "getVideoFormat",
        "setPreferredColorDepth",
        "getPreferredColorDepth",
        "getColorDepthCapabilities",
        "getSupportedMS12Config",
        "getAudioEncoding",
        "setAudioEncoding",
        "getDisplayAspectRatio"
    };

    for (const char* endpoint : endpoints) {
        JsonObject parameters;
        JsonObject response;
        const uint32_t status = InvokeServiceMethod(
            kDisplaySettingsCallsign, endpoint, parameters, response);

        EXPECT_EQ(Core::ERROR_NONE, status) << endpoint;
    }
}

TEST_F(DisplaySettingsL2Test, RejectsOutOfRangeAudioParameters)
{
    const auto expectInvalid = [this](const char* method, const char* label, const char* value) {
        JsonObject parameters;
        JsonObject result;
        parameters["audioPort"] = "HDMI0";
        parameters[label] = value;

        const uint32_t status = InvokeServiceMethod(
            kDisplaySettingsCallsign, method, parameters, result);
        SCOPED_TRACE(method);
        EXPECT_EQ(Core::ERROR_NONE, status);
        ASSERT_TRUE(result.HasLabel("success"));
        EXPECT_FALSE(result["success"].Boolean());
    };

    expectInvalid("setVolumeLeveller", "level", "999");
    expectInvalid("setDRCMode", "DRCMode", "999");
    expectInvalid("setVolumeLevel", "volumeLevel", "-1");
    expectInvalid("setFaderControl", "mixerBalance", "999");
    expectInvalid("setBassEnhancer", "bassBoost", "invalid");
    expectInvalid("setSurroundVirtualizer", "boost", "invalid");
}

TEST_F(DisplaySettingsL2Test, RejectsNonScalarBooleanParameters)
{
    auto invokeInvalidBoolean = [&](const char* method, const char* label, bool useArray) {
        JsonObject parameters;
        JsonObject result;
        parameters["audioPort"] = "HDMI0";
        if (useArray) {
            JsonArray invalidValue;
            invalidValue.Add(true);
            parameters[label] = invalidValue;
        } else {
            JsonObject invalidValue;
            invalidValue["value"] = true;
            parameters[label] = invalidValue;
        }

        const uint32_t status = InvokeServiceMethod(
            kDisplaySettingsCallsign, method, parameters, result);

        EXPECT_EQ(Core::ERROR_NONE, status);
        ASSERT_TRUE(result.HasLabel("success"));
        EXPECT_FALSE(result["success"].Boolean());
    };

    invokeInvalidBoolean("setAssociatedAudioMixing", "mixing", false);
    invokeInvalidBoolean("setMuted", "muted", true);
    invokeInvalidBoolean("enableSurroundDecoder", "surroundDecoderEnable", false);
    invokeInvalidBoolean("setMISteering", "MISteeringEnable", true);
    invokeInvalidBoolean("setEnableAudioPort", "enable", false);
}

TEST_F(DisplaySettingsL2Test, ExercisesExplicitDisplayAndAudioPortQueries)
{
    JsonObject video;
    video["videoDisplay"] = "HDMI0";
    video["videoPort"] = "HDMI0";
    video["codec"] = "H264";

    for (const char* method : {
             "getCurrentResolution",
             "getCurrentOutputSettings",
             "getTvHDRSupport",
             "getSettopHDRSupport",
             "getVideoFormat",
             "getVideoCodecInfo",
             "getDisplayAspectRatio"}) {
        JsonObject result;
        const uint32_t status = InvokeServiceMethod(
            kDisplaySettingsCallsign, method, video, result);
        SCOPED_TRACE(method);
        EXPECT_EQ(Core::ERROR_NONE, status);
    }

    JsonObject audio;
    audio["audioPort"] = "HDMI0";
    for (const char* method : {
             "getSoundMode",
             "getVolumeLeveller",
             "getBassEnhancer",
             "getMuted",
             "getVolumeLevel",
             "getDRCMode",
             "getSurroundVirtualizer",
             "getMISteering",
             "getAssociatedAudioMixing",
             "getFaderControl",
             "getPrimaryLanguage",
             "getSecondaryLanguage",
             "getAudioDelay",
             "getAudioEncoding"}) {
        JsonObject result;
        const uint32_t status = InvokeServiceMethod(
            kDisplaySettingsCallsign, method, audio, result);
        SCOPED_TRACE(method);
        EXPECT_EQ(Core::ERROR_NONE, status);
    }
}

TEST_F(DisplaySettingsL2Test, ExercisesValidAudioAndVideoSetters)
{
    const auto invoke = [this](const char* method, JsonObject& parameters,
                               bool expectedSuccess = true) {
        JsonObject result;
        const uint32_t status = InvokeServiceMethod(
            kDisplaySettingsCallsign, method, parameters, result);
        SCOPED_TRACE(method);
        EXPECT_EQ(Core::ERROR_NONE, status);
        ASSERT_TRUE(result.HasLabel("success"));
        EXPECT_EQ(expectedSuccess, result["success"].Boolean()) << method;
    };

    JsonObject volumeLeveller;
    volumeLeveller["audioPort"] = "HDMI0";
    volumeLeveller["level"] = "5";
    invoke("setVolumeLeveller", volumeLeveller);

    JsonObject bassEnhancer;
    bassEnhancer["audioPort"] = "HDMI0";
    bassEnhancer["bassBoost"] = "5";
    invoke("setBassEnhancer", bassEnhancer);

    JsonObject surroundDecoder;
    surroundDecoder["audioPort"] = "HDMI0";
    surroundDecoder["surroundDecoderEnable"] = "true";
    invoke("enableSurroundDecoder", surroundDecoder);

    JsonObject surroundVirtualizer;
    surroundVirtualizer["audioPort"] = "HDMI0";
    surroundVirtualizer["boost"] = "10";
    invoke("setSurroundVirtualizer", surroundVirtualizer);

    JsonObject miSteering;
    miSteering["audioPort"] = "HDMI0";
    miSteering["MISteeringEnable"] = "true";
    invoke("setMISteering", miSteering);

    JsonObject gain;
    gain["audioPort"] = "HDMI0";
    gain["gain"] = "0";
    invoke("setGain", gain);

    JsonObject muted;
    muted["audioPort"] = "HDMI0";
    muted["muted"] = "false";
    invoke("setMuted", muted);

    JsonObject volume;
    volume["audioPort"] = "HDMI0";
    volume["volumeLevel"] = "50";
    invoke("setVolumeLevel", volume);

    JsonObject drc;
    drc["audioPort"] = "HDMI0";
    drc["DRCMode"] = "0";
    invoke("setDRCMode", drc);

    JsonObject compression;
    compression["audioPort"] = "HDMI0";
    compression["compresionLevel"] = "5";
    invoke("setMS12AudioCompression", compression);

    JsonObject dolbyVolume;
    dolbyVolume["audioPort"] = "HDMI0";
    dolbyVolume["dolbyVolumeMode"] = "false";
    invoke("setDolbyVolumeMode", dolbyVolume);

    JsonObject dialog;
    dialog["audioPort"] = "HDMI0";
    dialog["enhancerlevel"] = "5";
    invoke("setDialogEnhancement", dialog);

    JsonObject intelligentEqualizer;
    intelligentEqualizer["audioPort"] = "HDMI0";
    intelligentEqualizer["intelligentEqualizerMode"] = "0";
    invoke("setIntelligentEqualizerMode", intelligentEqualizer);

    JsonObject graphicEqualizer;
    graphicEqualizer["audioPort"] = "HDMI0";
    graphicEqualizer["graphicEqualizerMode"] = "0";
    invoke("setGraphicEqualizerMode", graphicEqualizer);

    JsonObject profile;
    profile["audioPort"] = "HDMI0";
    profile["ms12AudioProfile"] = "movie";
    invoke("setMS12AudioProfile", profile);

    JsonObject mixing;
    mixing["audioPort"] = "HDMI0";
    mixing["mixing"] = "false";
    invoke("setAssociatedAudioMixing", mixing);

    JsonObject fader;
    fader["audioPort"] = "HDMI0";
    fader["mixerBalance"] = "0";
    invoke("setFaderControl", fader);

    JsonObject primaryLanguage;
    primaryLanguage["audioPort"] = "HDMI0";
    primaryLanguage["lang"] = "eng";
    invoke("setPrimaryLanguage", primaryLanguage);

    JsonObject secondaryLanguage;
    secondaryLanguage["audioPort"] = "HDMI0";
    secondaryLanguage["lang"] = "spa";
    invoke("setSecondaryLanguage", secondaryLanguage);

    JsonObject audioDelay;
    audioDelay["audioPort"] = "HDMI0";
    audioDelay["audioDelay"] = "0";
    invoke("setAudioDelay", audioDelay);

    JsonObject audioEncoding;
    audioEncoding["audioPort"] = "HDMI0";
    audioEncoding["encoding"] = "PCM";
    invoke("setAudioEncoding", audioEncoding, false);

    JsonObject forceHdr;
    forceHdr["videoPort"] = "HDMI0";
    forceHdr["hdr_mode"] = "auto";
    invoke("setForceHDRMode", forceHdr);

    JsonObject colorDepth;
    colorDepth["videoDisplay"] = "HDMI0";
    colorDepth["colorDepth"] = "8 Bit";
    invoke("setPreferredColorDepth", colorDepth);
}

TEST_F(DisplaySettingsL2Test, ExercisesDisplaySettingsVersion2AudioHandlers)
{
    const auto invoke = [this](const char* method, JsonObject& parameters) {
        JsonObject result;
        const uint32_t status = InvokeServiceMethod(
            kDisplaySettingsV2Callsign, method, parameters, result);
        SCOPED_TRACE(method);
        EXPECT_EQ(Core::ERROR_NONE, status);
        EXPECT_TRUE(result.HasLabel("success"));
    };

    JsonObject volumeLevellerOff;
    volumeLevellerOff["audioPort"] = "HDMI0";
    volumeLevellerOff["mode"] = "0";
    volumeLevellerOff["level"] = "0";
    invoke("setVolumeLeveller", volumeLevellerOff);

    JsonObject volumeLevellerOn;
    volumeLevellerOn["audioPort"] = "HDMI0";
    volumeLevellerOn["mode"] = "1";
    volumeLevellerOn["level"] = "5";
    invoke("setVolumeLeveller", volumeLevellerOn);

    JsonObject volumeLevellerAuto;
    volumeLevellerAuto["audioPort"] = "HDMI0";
    volumeLevellerAuto["mode"] = "2";
    volumeLevellerAuto["level"] = "0";
    invoke("setVolumeLeveller", volumeLevellerAuto);

    JsonObject getVolumeLeveller;
    getVolumeLeveller["audioPort"] = "HDMI0";
    invoke("getVolumeLeveller", getVolumeLeveller);

    JsonObject surroundVirtualizer;
    surroundVirtualizer["audioPort"] = "HDMI0";
    surroundVirtualizer["mode"] = "1";
    surroundVirtualizer["boost"] = "10";
    invoke("setSurroundVirtualizer", surroundVirtualizer);

    JsonObject getSurroundVirtualizer;
    getSurroundVirtualizer["audioPort"] = "HDMI0";
    invoke("getSurroundVirtualizer", getSurroundVirtualizer);
}

TEST_F(DisplaySettingsL2Test, ExercisesAdditionalValidDisplaySettingsPaths)
{
    const auto invoke = [this](const char* method, JsonObject& parameters) {
        JsonObject result;
        const uint32_t status = InvokeServiceMethod(
            kDisplaySettingsCallsign, method, parameters, result);
        SCOPED_TRACE(method);
        EXPECT_EQ(Core::ERROR_NONE, status);
        EXPECT_TRUE(result.HasLabel("success"));
    };

    JsonObject resolution;
    resolution["videoDisplay"] = "HDMI0";
    resolution["resolution"] = "1920x1080p60";
    resolution["persist"] = false;
    resolution["ignoreEdid"] = true;
    invoke("setCurrentResolution", resolution);

    JsonObject enableAudio;
    enableAudio["audioPort"] = "HDMI0";
    enableAudio["enable"] = false;
    invoke("setEnableAudioPort", enableAudio);
    enableAudio["enable"] = true;
    invoke("setEnableAudioPort", enableAudio);

    JsonObject enableArc;
    enableArc["audioPort"] = "HDMI_ARC0";
    enableArc["enable"] = false;
    invoke("setEnableAudioPort", enableArc);

    JsonObject codec;
    codec["codec"] = "HEVC";
    invoke("getVideoCodecInfo", codec);
    codec["codec"] = "MPEG4-Part10";
    invoke("getVideoCodecInfo", codec);
    codec["codec"] = "MPEG2";
    invoke("getVideoCodecInfo", codec);
}

TEST_F(DisplaySettingsL2Test, ExercisesZoomResolutionAndEdidBranches)
{
    const auto invoke = [this](const char* method, JsonObject& parameters) {
        JsonObject result;
        const uint32_t status = InvokeServiceMethod(
            kDisplaySettingsCallsign, method, parameters, result);
        SCOPED_TRACE(method);
        EXPECT_EQ(Core::ERROR_NONE, status);
        EXPECT_TRUE(result.HasLabel("success"));
    };

    for (const char* zoom : {
             "NONE", "FULL", "LB_16_9", "LB_14_9", "CCO",
             "PAN_SCAN", "PLATFORM", "16_9_ZOOM", "PILLARBOX_4_3", "WIDE_4_3"
         }) {
        JsonObject parameters;
        parameters["zoomSetting"] = zoom;
        invoke("setZoomSetting", parameters);
    }

    for (const char* resolution : {
             "480p", "576p", "720p", "768p", "1080p", "2160p", "4096x2160"
         }) {
        JsonObject parameters;
        parameters["videoDisplay"] = "HDMI0";
        parameters["resolution"] = resolution;
        parameters["persist"] = false;
        parameters["ignoreEdid"] = false;
        invoke("setCurrentResolution", parameters);
    }

    JsonObject readEdid;
    invoke("readEDID", readEdid);

    JsonObject readHostEdid;
    invoke("readHostEDID", readHostEdid);

    JsonObject activeInput;
    activeInput["videoDisplay"] = "HDMI0";
    invoke("getActiveInput", activeInput);

    JsonObject scart;
    scart["scartParameter"] = "aspectRatio";
    scart["scartParameterData"] = "16:9";
    JsonObject scartResult;
    const uint32_t scartStatus = InvokeServiceMethod(
        kDisplaySettingsCallsign, "setScartParameter", scart, scartResult);
    EXPECT_EQ(Core::ERROR_NONE, scartStatus);
    ASSERT_TRUE(scartResult.HasLabel("success"));
    EXPECT_FALSE(scartResult["success"].Boolean());
}

TEST_F(DisplaySettingsL2Test, ExercisesSoundModeBranches)
{
    const auto invokeSoundMode = [this](const char* audioPort, const char* soundMode, bool persist) {
        JsonObject parameters;
        JsonObject result;
        parameters["audioPort"] = audioPort;
        parameters["soundMode"] = soundMode;
        parameters["persist"] = persist;
        const uint32_t status = InvokeServiceMethod(
            kDisplaySettingsCallsign, "setSoundMode", parameters, result);
        SCOPED_TRACE(soundMode);
        EXPECT_EQ(Core::ERROR_NONE, status);
        EXPECT_TRUE(result.HasLabel("success"));
    };

    invokeSoundMode("HDMI0", "mono", true);
    invokeSoundMode("HDMI0", "stereo", false);
    invokeSoundMode("HDMI0", "surround", true);
    invokeSoundMode("HDMI0", "passthru", true);
    invokeSoundMode("HDMI0", "dolbydigital", true);
    invokeSoundMode("HDMI0", "dolbydigitalplus", true);
    invokeSoundMode("HDMI0", "dolby digital 5.1", true);
    invokeSoundMode("", "auto", true);
    invokeSoundMode("SPDIF0", "stereo", true);
    invokeSoundMode("HEADPHONE0", "stereo", true);
    invokeSoundMode("HDMI_ARC0", "stereo", true);
    invokeSoundMode("invalid", "stereo", true);
    invokeSoundMode("HDMI0", "unsupported", true);
}

TEST_F(DisplaySettingsL2Test, ExercisesAudioDuckingModesAndValidation)
{
    auto invoke = [this](JsonObject& parameters) {
        JsonObject result;
        const uint32_t status = InvokeServiceMethod(
            kDisplaySettingsCallsign, "setAudioDucking", parameters, result);
        EXPECT_EQ(Core::ERROR_NONE, status);
        EXPECT_TRUE(result.HasLabel("success"));
    };

    JsonObject mute;
    mute["audioPort"] = "HDMI0";
    mute["mode"] = "mute";
    mute["mute"] = false;
    invoke(mute);

    JsonObject attenuateAbsolute;
    attenuateAbsolute["audioPort"] = "HDMI0";
    attenuateAbsolute["mode"] = "attenuate";
    attenuateAbsolute["enable"] = true;
    attenuateAbsolute["relative"] = false;
    attenuateAbsolute["volume"] = 0.25;
    invoke(attenuateAbsolute);

    JsonObject rawStart;
    rawStart["audioPort"] = "HDMI0";
    rawStart["mode"] = "raw";
    rawStart["action"] = "start";
    rawStart["duckingType"] = "absolute";
    rawStart["level"] = 25;
    invoke(rawStart);

    JsonObject rawStop;
    rawStop["audioPort"] = "HDMI0";
    rawStop["mode"] = "raw";
    rawStop["action"] = "stop";
    rawStop["duckingType"] = "relative";
    rawStop["level"] = 75;
    invoke(rawStop);

    JsonObject invalidVolume;
    invalidVolume["audioPort"] = "HDMI0";
    invalidVolume["mode"] = "attenuate";
    invalidVolume["enable"] = true;
    invalidVolume["relative"] = true;
    invalidVolume["volume"] = 2.0;
    invoke(invalidVolume);

    JsonObject invalidRawLevel;
    invalidRawLevel["audioPort"] = "HDMI0";
    invalidRawLevel["mode"] = "raw";
    invalidRawLevel["action"] = "start";
    invalidRawLevel["duckingType"] = "absolute";
    invalidRawLevel["level"] = -1;
    invoke(invalidRawLevel);
}

TEST_F(DisplaySettingsL2Test, ExercisesColorDepthAndProfileBranches)
{
    const auto invoke = [this](const char* method, JsonObject& parameters) {
        JsonObject result;
        const uint32_t status = InvokeServiceMethod(
            kDisplaySettingsCallsign, method, parameters, result);
        SCOPED_TRACE(method);
        EXPECT_EQ(Core::ERROR_NONE, status);
        EXPECT_TRUE(result.HasLabel("success"));
    };

    for (const char* depth : {"8 Bit", "10 Bit", "12 Bit", "Auto", "unsupported"}) {
        JsonObject parameters;
        parameters["videoDisplay"] = "HDMI0";
        parameters["colorDepth"] = depth;
        parameters["persist"] = false;
        invoke("setPreferredColorDepth", parameters);
    }

    for (const char* operation : {"ADD", "REMOVE", "remove"}) {
        JsonObject parameters;
        parameters["audioPort"] = "HDMI0";
        parameters["operation"] = operation;
        parameters["profileName"] = "movie";
        parameters["ms12SettingsName"] = "dialogue";
        parameters["ms12SettingsValue"] = "1";
        invoke("setMS12ProfileSettingsOverride", parameters);
    }

    for (const char* mode : {"HDR10", "HDR10PLUS", "DV", "HLG", "TechnicolorPrime", "unsupported"}) {
        JsonObject parameters;
        parameters["videoPort"] = "HDMI0";
        parameters["hdr_mode"] = mode;
        invoke("setForceHDRMode", parameters);
    }
}

TEST_F(DisplaySettingsL2Test, ExercisesExplicitCapabilityAndPortQueries)
{
    const auto invoke = [this](const char* method, JsonObject& parameters) {
        JsonObject result;
        const uint32_t status = InvokeServiceMethod(
            kDisplaySettingsCallsign, method, parameters, result);
        SCOPED_TRACE(method);
        EXPECT_EQ(Core::ERROR_NONE, status);
        EXPECT_TRUE(result.HasLabel("success"));
    };

    for (const char* port : {"HDMI0", "SPDIF0", "HDMI_ARC0"}) {
        JsonObject audioPort;
        audioPort["audioPort"] = port;
        invoke("getSupportedAudioModes", audioPort);
        invoke("getSettopAudioCapabilities", audioPort);
        invoke("getSettopMS12Capabilities", audioPort);
        invoke("getAudioFormat", audioPort);
    }

    for (const char* display : {"HDMI0", "Internal0"}) {
        JsonObject videoDisplay;
        videoDisplay["videoDisplay"] = display;
        invoke("getSupportedResolutions", videoDisplay);
        invoke("getSupportedTvResolutions", videoDisplay);
        invoke("getSupportedSettopResolutions", videoDisplay);
        invoke("getActiveInput", videoDisplay);
        invoke("getTVHDRCapabilities", videoDisplay);
    }

    JsonObject emptyAudioPort;
    emptyAudioPort["audioPort"] = "";
    invoke("getSupportedAudioModes", emptyAudioPort);
}

TEST_F(DisplaySettingsL2Test, ExercisesVideoFormatUpdateEvent)
{
    ASSERT_NE(m_videoFormatUpdateCB, nullptr);
    m_videoFormatUpdateCB(static_cast<dsHDRStandard_t>(0));
    m_videoFormatUpdateCB(dsHDRSTANDARD_HDR10);
    m_videoFormatUpdateCB(dsHDRSTANDARD_HLG);
    WaitForEventDispatch();
}

TEST_F(DisplaySettingsL2Test, ExercisesAudioOutputHotPlugEvent)
{
    ASSERT_NE(m_audioOutConnectCB, nullptr);
    m_audioOutConnectCB(dsAUDIOPORT_TYPE_HDMI, 0, true);
    m_audioOutConnectCB(dsAUDIOPORT_TYPE_HDMI, 0, false);
    m_audioOutConnectCB(dsAUDIOPORT_TYPE_HDMI_ARC, 0, true);
    m_audioOutConnectCB(dsAUDIOPORT_TYPE_HDMI_ARC, 0, false);
    m_audioOutConnectCB(dsAUDIOPORT_TYPE_HEADPHONE, 0, true);
    m_audioOutConnectCB(dsAUDIOPORT_TYPE_HEADPHONE, 0, false);
    WaitForEventDispatch();
}

TEST_F(DisplaySettingsL2Test, ExercisesAudioFormatUpdateEvent)
{
    ASSERT_NE(m_audioFormatUpdateCB, nullptr);
    m_audioFormatUpdateCB(dsAUDIO_FORMAT_PCM);
    m_audioFormatUpdateCB(static_cast<dsAudioFormat_t>(1));
    WaitForEventDispatch();
}

TEST_F(DisplaySettingsL2Test, ExercisesAtmosCapabilityEvent)
{
    ASSERT_NE(m_atmosCapabilityCB, nullptr);
    m_atmosCapabilityCB(dsAUDIO_ATMOS_ATMOSMETADATA, true);
    m_atmosCapabilityCB(dsAUDIO_ATMOS_NOTSUPPORTED, false);
    WaitForEventDispatch();
}

TEST_F(DisplaySettingsL2Test, ExercisesDisplayHotPlugCallback)
{
    ASSERT_NE(m_displayEventCB, nullptr);
    m_displayEventCB(0, static_cast<dsDisplayEvent_t>(0), nullptr);
    m_displayEventCB(0, static_cast<dsDisplayEvent_t>(1), nullptr);
    WaitForEventDispatch();
}

TEST_F(DisplaySettingsL2Test, InitializesAudioPortsWhenDeviceSettingsActivatesWhilePowerIsOn)
{
    std::mutex initMutex;
    std::condition_variable initCv;
    bool initObserved = false;

    ON_CALL(*p_powerManagerHalMock, PLAT_API_GetPowerState(::testing::_))
        .WillByDefault(::testing::Invoke([](PWRMgr_PowerState_t* powerState) {
            *powerState = PWRMGR_POWERSTATE_ON;
            return PWRMGR_SUCCESS;
        }));
    ON_CALL(*p_dsAudioHalMock, dsGetAudioPort(::testing::_, ::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke(
            [&](dsAudioPortType_t, int, intptr_t* handle) {
                *handle = 2;
                {
                    std::lock_guard<std::mutex> lock(initMutex);
                    initObserved = true;
                }
                initCv.notify_all();
                return dsERR_NONE;
            }));

    DeactivateAndWait("org.rdk.DeviceSettings");
    ActivateAndWait("org.rdk.DeviceSettings");

    std::unique_lock<std::mutex> lock(initMutex);
    EXPECT_TRUE(initCv.wait_for(lock, std::chrono::seconds(2),
                                [&] { return initObserved; }));
}

TEST_F(DisplaySettingsL2Test, ExercisesEventsAfterDeviceSettingsRestart)
{
    DeactivateAndWait("org.rdk.DeviceSettings");
    m_videoFormatUpdateCB = nullptr;
    m_audioOutConnectCB = nullptr;
    m_audioFormatUpdateCB = nullptr;
    m_atmosCapabilityCB = nullptr;
    m_displayEventCB = nullptr;
    ActivateAndWait("org.rdk.DeviceSettings");

    ASSERT_NE(m_videoFormatUpdateCB, nullptr);
    ASSERT_NE(m_audioOutConnectCB, nullptr);
    ASSERT_NE(m_audioFormatUpdateCB, nullptr);
    ASSERT_NE(m_atmosCapabilityCB, nullptr);
    ASSERT_NE(m_displayEventCB, nullptr);

    m_videoFormatUpdateCB(dsHDRSTANDARD_HDR10);
    m_audioOutConnectCB(dsAUDIOPORT_TYPE_HDMI_ARC, 0, true);
    m_audioOutConnectCB(dsAUDIOPORT_TYPE_HDMI_ARC, 0, false);
    m_audioFormatUpdateCB(dsAUDIO_FORMAT_PCM);
    m_atmosCapabilityCB(dsAUDIO_ATMOS_ATMOSMETADATA, true);
    m_atmosCapabilityCB(dsAUDIO_ATMOS_NOTSUPPORTED, false);
    m_displayEventCB(0, static_cast<dsDisplayEvent_t>(0), nullptr);
    m_displayEventCB(0, static_cast<dsDisplayEvent_t>(1), nullptr);
    WaitForEventDispatch();

    JsonObject parameters;
    parameters["audioPort"] = "HDMI_ARC0";
    JsonObject result;
    EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
        kDisplaySettingsCallsign, "getEnableAudioPort", parameters, result));
    EXPECT_TRUE(result.HasLabel("success"));
}

TEST_F(DisplaySettingsL2Test, ExercisesCapabilityProfileAndResetScenarios)
{
    const auto invoke = [this](const char* method, JsonObject& parameters) {
        JsonObject result;
        const uint32_t status = InvokeServiceMethod(
            kDisplaySettingsCallsign, method, parameters, result);
        SCOPED_TRACE(method);
        EXPECT_EQ(Core::ERROR_NONE, status);
        EXPECT_TRUE(result.HasLabel("success"));
    };

    JsonObject audio;
    audio["audioPort"] = "HDMI0";
    for (const char* method : {
             "getSettopAudioCapabilities",
             "getSettopMS12Capabilities",
             "getSupportedMS12Config",
             "getMS12AudioProfile",
             "getSupportedMS12AudioProfiles",
             "resetBassEnhancer",
             "resetDialogEnhancement",
             "resetVolumeLeveller",
             "resetSurroundVirtualizer"}) {
        invoke(method, audio);
    }

    JsonObject profileOverride;
    profileOverride["audioPort"] = "HDMI0";
    profileOverride["operation"] = "set";
    profileOverride["profileName"] = "movie";
    profileOverride["ms12SettingsName"] = "dialog";
    profileOverride["ms12SettingsValue"] = "on";
    invoke("setMS12ProfileSettingsOverride", profileOverride);
}

TEST_F(DisplaySettingsL2Test, CoversPrivateStateMachineThroughActiveL2Plugin)
{
    Plugin::DisplaySettings* displaySettings =
        Plugin::DisplaySettings::_instance;
    ASSERT_NE(displaySettings, nullptr);

    DisplaySettingsL2TestAccess::AudioLifecycle(*displaySettings);
    DisplaySettingsL2TestAccess::ResolutionAndDisplay(*displaySettings);
    DisplaySettingsL2TestAccess::CECUnavailablePaths(*displaySettings);
    DisplaySettingsL2TestAccess::StateMachinePaths(*displaySettings);
    DisplaySettingsL2TestAccess::QueueAndRequestPaths(*displaySettings);
    DisplaySettingsL2TestAccess::HeaderDelegatePaths(*displaySettings);
    WaitForEventDispatch();

    JsonObject parameters;
    parameters["audioPort"] = "HDMI0";
    JsonObject result;
    EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
        kDisplaySettingsCallsign, "getAudioEncoding", parameters, result));
    EXPECT_TRUE(result.HasLabel("success"));
}

TEST_F(DisplaySettingsL2Test, CoversHalFailuresDisconnectedPortsAndBoundaries)
{
    ON_CALL(*p_dsVideoPortHalMock, dsIsDisplayConnected(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke([](intptr_t, bool* connected) {
            *connected = false;
            return dsERR_NONE;
        }));
    ON_CALL(*p_dsAudioHalMock, dsGetAudioLevel(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    ON_CALL(*p_dsAudioHalMock, dsIsAudioMute(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    ON_CALL(*p_dsVideoPortHalMock, dsGetTVHDRCapabilities(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    ON_CALL(*p_dsDisplayHalMock, dsGetDisplayAspectRatio(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));

    const auto invoke = [this](const char* method, const char* field,
                               const char* value) {
        JsonObject parameters;
        if (field != nullptr) {
            parameters[field] = value;
        }
        parameters["audioPort"] = "HDMI0";
        parameters["videoDisplay"] = "HDMI0";
        parameters["videoPort"] = "HDMI0";
        JsonObject result;
        EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
            kDisplaySettingsCallsign, method, parameters, result));
    };

    const std::vector<const char*> methods = {
        "getVolumeLevel",
        "getMuted",
        "getCurrentResolution",
        "getSupportedResolutions",
        "getSupportedTvResolutions",
        "getActiveInput",
        "getTvHDRSupport",
        "getTVHDRCapabilities",
        "getDisplayAspectRatio",
        "getCurrentOutputSettings",
        "readEDID",
        "readHostEDID",
    };
    for (const char* method : methods) {
        SCOPED_TRACE(method);
        invoke(method, nullptr, nullptr);
    }

    const std::vector<std::pair<const char*, std::pair<const char*, const char*>>> invalid = {
        {"setVolumeLevel", {"volumeLevel", "101"}},
        {"setGain", {"gain", "99999"}},
        {"setDRCMode", {"DRCMode", "9"}},
        {"setVolumeLeveller", {"level", "11"}},
        {"setSurroundVirtualizer", {"boost", "97"}},
        {"setMS12AudioCompression", {"compresionLevel", "11"}},
        {"setDialogEnhancement", {"enhancerlevel", "17"}},
        {"setAudioDelay", {"audioDelay", "-1"}},
        {"setPreferredColorDepth", {"colorDepth", "16"}},
    };
    for (const auto& call : invalid) {
        SCOPED_TRACE(call.first);
        invoke(call.first, call.second.first, call.second.second);
    }
}

TEST_F(DisplaySettingsL2Test, AudioEncodingMatrixCoversEveryMapping)
{
    const std::vector<dsAudioStereoMode_t> modes = {
        dsAUDIO_STEREO_UNKNOWN,
        dsAUDIO_STEREO_STEREO,
        dsAUDIO_STEREO_DD,
        dsAUDIO_STEREO_DDPLUS,
        dsAUDIO_STEREO_SURROUND,
        dsAUDIO_STEREO_PASSTHRU,
        static_cast<dsAudioStereoMode_t>(99),
    };

    for (const dsAudioStereoMode_t mode : modes) {
        ON_CALL(*p_dsAudioHalMock, dsGetStereoMode(::testing::_, ::testing::_))
            .WillByDefault(::testing::Invoke(
                [mode](intptr_t, dsAudioStereoMode_t* output) {
                    *output = mode;
                    return dsERR_NONE;
                }));

        JsonObject parameters;
        parameters["audioPort"] = "HDMI0";
        JsonObject result;
        EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
            kDisplaySettingsCallsign, "getAudioEncoding",
            parameters, result));
    }
}

TEST_F(DisplaySettingsL2Test, VideoCapabilityBitMatrix)
{
    const std::vector<int> masks = {
        0, dsHDRSTANDARD_HDR10, dsHDRSTANDARD_HLG,
        dsHDRSTANDARD_HDR10 | dsHDRSTANDARD_HLG, 0x3F, 0x7FFFFFFF,
    };

    for (const int mask : masks) {
        EXPECT_CALL(*p_dsVideoPortHalMock,
                    dsGetTVHDRCapabilities(::testing::_, ::testing::_))
            .WillOnce(::testing::Invoke(
                [mask](intptr_t, int* capabilities) {
                    *capabilities = mask;
                    return dsERR_NONE;
                }));

        JsonObject parameters;
        parameters["videoDisplay"] = "HDMI0";
        JsonObject result;
        EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
            kDisplaySettingsCallsign, "getTvHDRSupport",
            parameters, result));
    }
}

TEST_F(DisplaySettingsL2Test, AudioDuckingAndBoolBoundaryMatrix)
{
    const std::vector<std::pair<const char*, JsonObject>> calls = [&]() {
        std::vector<std::pair<const char*, JsonObject>> values;
        JsonObject mute;
        mute["mode"] = "mute";
        mute["mute"] = true;
        mute["audioPort"] = "HDMI0";
        values.emplace_back("setAudioDucking", mute);

        JsonObject attenuate;
        attenuate["mode"] = "attenuate";
        attenuate["enable"] = true;
        attenuate["relative"] = true;
        attenuate["volume"] = 0.0;
        attenuate["audioPort"] = "HDMI0";
        values.emplace_back("setAudioDucking", attenuate);
        attenuate["volume"] = 1.0;
        values.emplace_back("setAudioDucking", attenuate);
        return values;
    }();

    for (const auto& call : calls) {
        JsonObject parameters = call.second;
        JsonObject result;
        EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
            kDisplaySettingsCallsign, call.first, parameters, result));
    }

    for (const char* port : {"HDMI0", "SPDIF0", "HDMI_ARC0"}) {
        JsonObject parameters;
        parameters["audioPort"] = port;
        parameters["enable"] = false;
        JsonObject result;
        EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
            kDisplaySettingsCallsign, "setEnableAudioPort",
            parameters, result));
    }
}

TEST_F(DisplaySettingsL2Test, HalSetterFailureMatrix)
{
    ON_CALL(*p_dsAudioHalMock, dsSetAudioLevel(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    ON_CALL(*p_dsAudioHalMock, dsSetAudioMute(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    ON_CALL(*p_dsAudioHalMock, dsSetAudioGain(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    ON_CALL(*p_dsAudioHalMock, dsSetAudioDelay(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    ON_CALL(*p_dsAudioHalMock, dsSetBassEnhancer(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    ON_CALL(*p_dsAudioHalMock, dsSetSurroundVirtualizer(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    ON_CALL(*p_dsAudioHalMock, dsSetVolumeLeveller(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    ON_CALL(*p_dsAudioHalMock, dsSetDRCMode(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    ON_CALL(*p_dsAudioHalMock, dsSetMISteering(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    ON_CALL(*p_dsAudioHalMock, dsSetDialogEnhancement(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));

    const std::vector<std::pair<const char*, std::pair<const char*, const char*>>> calls = {
        {"setVolumeLevel", {"volumeLevel", "50"}},
        {"setMuted", {"muted", "true"}},
        {"setGain", {"gain", "2"}},
        {"setAudioDelay", {"audioDelay", "10"}},
        {"setBassEnhancer", {"bassBoost", "5"}},
        {"setSurroundVirtualizer", {"boost", "10"}},
        {"setVolumeLeveller", {"level", "5"}},
        {"setDRCMode", {"DRCMode", "1"}},
        {"setMISteering", {"MISteeringEnable", "true"}},
        {"setDialogEnhancement", {"enhancerlevel", "8"}},
    };
    for (const auto& call : calls) {
        JsonObject parameters;
        parameters["audioPort"] = "HDMI0";
        parameters[call.second.first] = call.second.second;
        JsonObject result;
        EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
            kDisplaySettingsCallsign, call.first, parameters, result));
        ASSERT_TRUE(result.HasLabel("success"));
        EXPECT_FALSE(result["success"].Boolean());
    }
}

TEST_F(DisplaySettingsL2Test, AudioGetterMinMaxAndFailureMatrix)
{
    auto invoke = [this](const char* method, const std::string& port,
                         bool includePort = true) {
        JsonObject parameters;
        if (includePort) {
            parameters["audioPort"] = port;
        }
        JsonObject result;
        EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
            kDisplaySettingsCallsign, method, parameters, result));
    };

    invoke("getVolumeLevel", "HDMI_ARC0");

    const std::vector<float> volumes = { 0.0F, 50.0F, 100.0F };
    for (const float volume : volumes) {
        ON_CALL(*p_dsAudioHalMock, dsGetAudioLevel(::testing::_, ::testing::_))
            .WillByDefault(::testing::Invoke([volume](intptr_t, float* output) {
                *output = volume;
                return dsERR_NONE;
            }));
        invoke("getVolumeLevel", "HDMI0");
    }

    const std::vector<int> delays = { 0, 100, 1000 };
    for (const int delay : delays) {
        ON_CALL(*p_dsAudioHalMock, dsGetAudioDelay(::testing::_, ::testing::_))
            .WillByDefault(::testing::Invoke([delay](intptr_t, uint32_t* output) {
                *output = static_cast<uint32_t>(delay);
                return dsERR_NONE;
            }));
        invoke("getAudioDelay", "HDMI0");
    }

    const std::vector<float> gains = { -2080.0F, 0.0F, 480.0F };
    for (const float gain : gains) {
        ON_CALL(*p_dsAudioHalMock, dsGetAudioGain(::testing::_, ::testing::_))
            .WillByDefault(::testing::Invoke([gain](intptr_t, float* output) {
                *output = gain;
                return dsERR_NONE;
            }));
        invoke("getGain", "HDMI0");
    }

    ON_CALL(*p_dsAudioHalMock, dsGetAudioLevel(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    ON_CALL(*p_dsAudioHalMock, dsGetAudioDelay(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    ON_CALL(*p_dsAudioHalMock, dsGetAudioGain(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    for (const char* method : {"getVolumeLevel", "getAudioDelay", "getGain"}) {
        invoke(method, "HDMI0");
        invoke(method, "UNKNOWN");
    }

    ON_CALL(*p_dsVideoPortHalMock, dsIsDisplayConnected(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke([](intptr_t, bool* connected) {
            *connected = false;
            return dsERR_NONE;
        }));
    invoke("getAudioDelay", "", false);
    invoke("getAudioDelay", "");
}

TEST_F(DisplaySettingsL2Test, AudioDelayDefaultAndUnavailableInterfaceBranches)
{
    ON_CALL(*p_dsVideoPortHalMock, dsIsDisplayConnected(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke([](intptr_t, bool* connected) {
            *connected = true;
            return dsERR_NONE;
        }));

    JsonObject emptyParameters;
    JsonObject result;
    EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
        kDisplaySettingsCallsign, "getAudioDelay",
        emptyParameters, result));

    Plugin::DisplaySettings* displaySettings =
        Plugin::DisplaySettings::_instance;
    ASSERT_NE(displaySettings, nullptr);
    DisplaySettingsL2TestAccess::CloseDeviceSettings(*displaySettings);

    JsonObject parameters;
    parameters["audioPort"] = "HDMI0";
    for (const char* method : {
             "getVolumeLevel", "getGain", "getAudioDelay"}) {
        JsonObject unavailableResult;
        EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
            kDisplaySettingsCallsign, method, parameters,
            unavailableResult));
    }
}

TEST_F(DisplaySettingsL2Test, MissingPortAndDisconnectedDisplayMatrix)
{
    ON_CALL(*p_dsVideoPortHalMock, dsIsDisplayConnected(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke([](intptr_t, bool* connected) {
            *connected = false;
            return dsERR_NONE;
        }));

    const std::vector<const char*> methods = {
        "getConnectedVideoDisplays",
        "getSupportedResolutions",
        "getActiveInput",
        "getTvHDRSupport",
        "getCurrentOutputSettings",
        "getEnableVideoPort",
    };
    for (const char* method : methods) {
        JsonObject parameters;
        parameters["videoDisplay"] = "HDMI0";
        parameters["videoPort"] = "HDMI0";
        JsonObject result;
        EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
            kDisplaySettingsCallsign, method, parameters, result));
    }

    for (const char* method : {
             "getVolumeLevel", "getMuted", "getAudioDelay",
             "getAudioEncoding", "getSupportedAudioModes"}) {
        JsonObject parameters;
        parameters["audioPort"] = "UNKNOWN";
        JsonObject result;
        EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
            kDisplaySettingsCallsign, method, parameters, result));
    }
}

TEST_F(DisplaySettingsL2Test, ProducerCallbacksCoverInlineNotificationPaths)
{
    if (m_hdmiInConnectCB != nullptr) {
        m_hdmiInConnectCB(dsHDMI_IN_PORT_0, true);
        m_hdmiInConnectCB(dsHDMI_IN_PORT_0, false);
    }

    if (m_frameRatePreCB != nullptr) {
        m_frameRatePreCB(0);
    }
    if (m_frameRatePostCB != nullptr) {
        m_frameRatePostCB(0);
    }

    WaitForEventDispatch();
}
