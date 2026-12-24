#ifdef HDMI_CEC_SINK_TEST_SERVICE

#include <plugins/plugins.h>

#ifndef MODULE_NAME
#define MODULE_NAME Plugin_HdmiCecSink
#endif

MODULE_NAME_DECLARATION(BUILD_REFERENCE)

namespace WPEFramework {
namespace Plugin {

class HdmiCecSink : public PluginHost::IPlugin, public PluginHost::JSONRPC {
public:
    HdmiCecSink(const HdmiCecSink&) = delete;
    HdmiCecSink& operator=(const HdmiCecSink&) = delete;

    HdmiCecSink()
        : PluginHost::JSONRPC()
    {
        Register<JsonObject, JsonObject>("setTestResult", &HdmiCecSink::SetTestResult, this);
        Register<JsonObject, JsonObject>("emitEvent", &HdmiCecSink::EmitEvent, this);
        Register<JsonObject, JsonObject>("setupARCRouting", &HdmiCecSink::Success, this);
        Register<JsonObject, JsonObject>("getEnabled", &HdmiCecSink::Enabled, this);
        Register<JsonObject, JsonObject>("getAudioDeviceConnectedStatus", &HdmiCecSink::Connected, this);
        Register<JsonObject, JsonObject>("sendAudioDevicePowerOnMessage", &HdmiCecSink::Success, this);
        Register<JsonObject, JsonObject>("requestShortAudioDescriptor", &HdmiCecSink::Success, this);
        Register<JsonObject, JsonObject>("requestAudioDevicePowerStatus", &HdmiCecSink::Success, this);
        Register<JsonObject, JsonObject>("sendGetAudioStatusMessage", &HdmiCecSink::Success, this);
        Register<JsonObject, JsonObject>("sendUserControlPressed", &HdmiCecSink::Success, this);
    }

    ~HdmiCecSink() override = default;
    const string Initialize(PluginHost::IShell*) override { return string(); }
    void Deinitialize(PluginHost::IShell*) override {}
    string Information() const override { return string(); }

    BEGIN_INTERFACE_MAP(HdmiCecSink)
        INTERFACE_ENTRY(PluginHost::IPlugin)
        INTERFACE_ENTRY(PluginHost::IDispatcher)
    END_INTERFACE_MAP

private:
    uint32_t SetTestResult(const JsonObject& parameters, JsonObject& response)
    {
        _success = parameters.HasLabel("success") ? parameters["success"].Boolean() : true;
        _enabled = parameters.HasLabel("enabled") ? parameters["enabled"].Boolean() : _success;
        _connected = parameters.HasLabel("connected") ? parameters["connected"].Boolean() : _success;
        response["success"] = true;
        return Core::ERROR_NONE;
    }

    uint32_t EmitEvent(const JsonObject& parameters, JsonObject& response)
    {
        const string event = parameters["event"].String();
        JsonObject payload;
        if (parameters.HasLabel("payload")) {
            payload = parameters["payload"].Object();
        } else {
            if (event == "arcInitiationEvent") payload["status"] = "success";
            else if (event == "arcTerminationEvent") payload["status"] = "success";
            else if (event == "shortAudiodescriptorEvent") {
                JsonArray descriptors;
                descriptors.Add(0x107);
                payload["shortAudioDescriptor"] = descriptors;
            } else if (event == "setSystemAudioModeEvent") payload["audioMode"] = "On";
            else if (event == "reportAudioDeviceConnectedStatus") payload["audioDeviceConnected"] = "true";
            else if (event == "reportCecEnabledEvent") payload["cecEnable"] = "true";
            else if (event == "reportAudioDevicePowerStatus") payload["powerStatus"] = "0";
            else if (event == "reportAudioStatusEvent") {
                payload["muteStatus"] = "0";
                payload["volumeLevel"] = "50";
            }
        }
        Notify(event, payload);
        response["success"] = true;
        return Core::ERROR_NONE;
    }

    uint32_t Success(const JsonObject&, JsonObject& response)
    {
        response["success"] = _success;
        return Core::ERROR_NONE;
    }

    uint32_t Enabled(const JsonObject&, JsonObject& response)
    {
        response["success"] = _success;
        response["enabled"] = _enabled;
        return Core::ERROR_NONE;
    }

    uint32_t Connected(const JsonObject&, JsonObject& response)
    {
        response["success"] = _success;
        response["connected"] = _connected;
        return Core::ERROR_NONE;
    }

    bool _success{true};
    bool _enabled{true};
    bool _connected{true};
};

SERVICE_REGISTRATION(HdmiCecSink, 1, 0, 0);

} // namespace Plugin
} // namespace WPEFramework

#else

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
#include <algorithm>
#include <chrono>
#include <cstring>
#include <functional>
#include <thread>
#include <type_traits>

#include "L2Tests.h"
#include "L2TestsMock.h"
#define private public
#define protected public
#include "DisplaySettings.h"
#undef protected
#undef private

using namespace WPEFramework;

namespace {
constexpr const char* kDisplaySettingsCallsign = "org.rdk.DisplaySettings.1";
constexpr const char* kDisplaySettingsV2Callsign = "org.rdk.DisplaySettings.2";
}

class DisplaySettingsL2TestAccess {
public:
    static void LoadDeviceSettingsConfiguration(
        WPEFramework::Plugin::DisplaySettings& plugin)
    {
        std::vector<WPEFramework::Plugin::AudioPortEntry> audioEntries;
        std::vector<WPEFramework::Plugin::VideoPortEntry> videoEntries;
        (void)plugin.getAudioPortEntries(audioEntries);
        (void)plugin.getVideoPortEntries(videoEntries);
    }

    static bool HasAudioPort(
        WPEFramework::Plugin::DisplaySettings& plugin,
        const std::string& port)
    {
        return plugin.hasAudioPortHandle(port);
    }

    static void SetArcState(
        WPEFramework::Plugin::DisplaySettings& plugin,
        bool connected,
        int deviceType,
        bool audioEnabled,
        int sadState,
        bool requestRetrigger = false)
    {
        {
            std::lock_guard<std::mutex> lock(
                plugin.m_AudioDeviceStatesUpdateMutex);
            plugin.m_hdmiInAudioDeviceConnected = connected;
            plugin.m_hdmiInAudioDeviceType = deviceType;
            plugin.m_arcEarcAudioEnabled = audioEnabled;
        }
        {
            std::lock_guard<std::mutex> lock(plugin.m_SadMutex);
            plugin.m_AudioDeviceSADState = sadState;
            plugin.m_requestSadRetrigger = requestRetrigger;
        }
    }

    static void SetArcRoutingState(
        WPEFramework::Plugin::DisplaySettings& plugin,
        int routingState)
    {
        std::lock_guard<std::mutex> lock(
            plugin.m_AudioDeviceStatesUpdateMutex);
        plugin.m_currentArcRoutingState = routingState;
    }

    static void ProcessShortAudioDescriptor(
        WPEFramework::Plugin::DisplaySettings& plugin,
        const JsonObject& parameters)
    {
        plugin.processShortAudioDescriptorEvent(parameters);
    }

    static void CheckSadUpdate(
        WPEFramework::Plugin::DisplaySettings& plugin)
    {
        plugin.checkSADUpdate();
    }

    static void SetCachedAudioHandle(
        WPEFramework::Plugin::DisplaySettings& plugin,
        const char* port,
        int32_t handle)
    {
        std::lock_guard<std::mutex> lock(plugin._configMutex);
        plugin._audioPortHandles[port] = handle;
        plugin._configLoaded.store(true, std::memory_order_release);
    }

    static void ProcessPowerStatus(
        WPEFramework::Plugin::DisplaySettings& plugin,
        const JsonObject& parameters)
    {
        plugin.processAudioDevicePowerStatusEvent(parameters);
    }

    static void CheckArcDeviceConnected(
        WPEFramework::Plugin::DisplaySettings& plugin)
    {
        plugin.checkArcDeviceConnected();
    }

    static void AudioFormatToString(
        WPEFramework::Plugin::DisplaySettings& plugin,
        uint32_t format,
        JsonObject& response)
    {
        plugin.audioFormatToString(format, response);
    }

    static void SetCachedDisplayHandle(
        WPEFramework::Plugin::DisplaySettings& plugin,
        const char* port,
        int32_t handle)
    {
        std::lock_guard<std::mutex> lock(plugin._configMutex);
        plugin._displayHandles[port] = handle;
        plugin._configLoaded.store(true, std::memory_order_release);
    }

    static const char* VideoFormatToString(
        WPEFramework::Plugin::DisplaySettings& plugin,
        uint32_t format)
    {
        return plugin.getVideoFormatTypeToString(format);
    }

    static uint32_t VideoFormatFromString(
        WPEFramework::Plugin::DisplaySettings& plugin,
        const char* format)
    {
        return plugin.getVideoFormatTypeFromString(format);
    }

    static void InitAudioPorts(
        WPEFramework::Plugin::DisplaySettings& plugin)
    {
        plugin.InitAudioPorts();
    }

    static void SetCecEnabled(
        WPEFramework::Plugin::DisplaySettings& plugin,
        bool enabled)
    {
        JsonObject parameters;
        parameters["cecEnable"] = enabled ? "true" : "false";
        plugin.onCecEnabledEventHandler(parameters);
    }

    static void SetSystemAudioMode(
        WPEFramework::Plugin::DisplaySettings& plugin,
        const char* mode)
    {
        JsonObject parameters;
        parameters["audioMode"] = mode;
        plugin.onSystemAudioModeEventHandler(parameters);
    }

    static void AudioDeviceConnected(
        WPEFramework::Plugin::DisplaySettings& plugin,
        bool connected)
    {
        JsonObject parameters;
        parameters["audioDeviceConnected"] = connected ? "true" : "false";
        plugin.onAudioDeviceConnectedStatusEventHandler(parameters);
    }

    static void ProcessAudioDeviceConnected(
        WPEFramework::Plugin::DisplaySettings& plugin,
        const JsonObject& parameters)
    {
        plugin.onAudioDeviceConnectedStatusEventHandler(parameters);
    }

    static void HdmiHotPlug(
        WPEFramework::Plugin::DisplaySettings& plugin,
        int port,
        bool connected)
    {
        plugin.OnDSHDMIInEventHotPlug(port, connected);
    }

    static void AudioOutHotPlug(
        WPEFramework::Plugin::DisplaySettings& plugin,
        int portType,
        bool connected)
    {
        plugin.OnDSAudioOutHotPlug(portType, 0, connected);
    }

    static void AudioPortStateChanged(
        WPEFramework::Plugin::DisplaySettings& plugin,
        uint32_t state)
    {
        plugin.dispatchEvent(
            WPEFramework::Plugin::DisplaySettings::
                EV_AUDIO_PORT_STATE_CHANGED,
            std::make_tuple(state));
    }

    static void ResolutionChanged(
        WPEFramework::Plugin::DisplaySettings& plugin,
        int width,
        int height)
    {
        plugin.resolutionChanged(width, height);
    }

    static void PowerModeChanged(
        WPEFramework::Plugin::DisplaySettings& plugin,
        Exchange::IPowerManager::PowerState current,
        Exchange::IPowerManager::PowerState next)
    {
        plugin.onPowerModeChanged(current, next);
    }

    static void CheckCec(
        WPEFramework::Plugin::DisplaySettings& plugin)
    {
        plugin.checkCecEnabledAndNotifyAudioPowerOn();
    }

    static void SetCecRuntimeState(
        WPEFramework::Plugin::DisplaySettings& plugin,
        bool subscribed,
        bool detected)
    {
        plugin.m_subscribed = subscribed;
        plugin.m_hdmiCecAudioDeviceDetected = detected;
    }

    static void SetCecEventState(
        WPEFramework::Plugin::DisplaySettings& plugin,
        bool powerRequestReceived,
        int routingState)
    {
        plugin.m_systemAudioMode_Power_RequestedAndReceived =
            powerRequestReceived;
        {
            std::lock_guard<std::mutex> lock(
                plugin.m_AudioDeviceStatesUpdateMutex);
            plugin.m_currentArcRoutingState = routingState;
        }
    }

    static int ArcRoutingState(
        WPEFramework::Plugin::DisplaySettings& plugin)
    {
        return plugin.getCurrentArcRoutingState();
    }

    static bool ArcDeviceConnected(
        WPEFramework::Plugin::DisplaySettings& plugin)
    {
        std::lock_guard<std::mutex> lock(
            plugin.m_AudioDeviceStatesUpdateMutex);
        return plugin.m_hdmiInAudioDeviceConnected;
    }

    static bool CecDeviceDetected(
        WPEFramework::Plugin::DisplaySettings& plugin)
    {
        return plugin.m_hdmiCecAudioDeviceDetected;
    }

    static bool CecSubscribed(
        WPEFramework::Plugin::DisplaySettings& plugin)
    {
        return plugin.m_subscribed;
    }

    static bool AudioDeviceDetectionTimerActive(
        WPEFramework::Plugin::DisplaySettings& plugin)
    {
        return plugin.m_AudioDeviceDetectTimer.isActive();
    }

    static bool AudioDevicePowerStatusTimerActive(
        WPEFramework::Plugin::DisplaySettings& plugin)
    {
        return plugin.m_AudioDevicePowerOnStatusTimer.isActive();
    }

    static void SetCecDeviceDetected(
        WPEFramework::Plugin::DisplaySettings& plugin,
        bool detected)
    {
        plugin.m_hdmiCecAudioDeviceDetected = detected;
    }

    static int ArcConnectionNotificationState(
        WPEFramework::Plugin::DisplaySettings& plugin)
    {
        return plugin.m_arcEarcConnectionNotifiedToUI;
    }

    static bool PowerRequestReceived(
        WPEFramework::Plugin::DisplaySettings& plugin)
    {
        return plugin.m_systemAudioMode_Power_RequestedAndReceived;
    }

    static int AudioDevicePowerState(
        WPEFramework::Plugin::DisplaySettings& plugin)
    {
        return plugin.m_hdmiInAudioDevicePowerState;
    }

    static int AudioDeviceSadState(
        WPEFramework::Plugin::DisplaySettings& plugin)
    {
        return plugin.getAudioDeviceSADState();
    }

    static uint32_t SubscribeCecEvent(
        WPEFramework::Plugin::DisplaySettings& plugin,
        const char* eventName)
    {
        return plugin.subscribeForHdmiCecSinkEvent(eventName);
    }

    static void TriggerComRpcNotifications(
        WPEFramework::Plugin::DisplaySettings& plugin)
    {
        Exchange::IDeviceSettingsVideoPort::ResolutionChange resolution;
        resolution.width = 1920;
        resolution.height = 1080;

        (&plugin._DSVideoPortNotification)->OnResolutionPreChange(resolution);
        (&plugin._DSVideoPortNotification)->OnResolutionPostChange(resolution);
        (&plugin._DSVideoPortNotification)->OnHDCPStatusChange(
            static_cast<Exchange::IDeviceSettingsVideoPort::HDCPStatus>(0));
        (&plugin._DSVideoPortNotification)->OnVideoFormatUpdate(
            Exchange::IDeviceSettingsVideoPort::HDRStandard::
                DS_HDRSTANDARD_HDR10);

        (&plugin._DSAudioNotification)->OnAudioOutHotPlug(
            Exchange::IDeviceSettingsAudio::AudioPortType::
                AUDIO_PORT_TYPE_HDMI,
            0, true);
        (&plugin._DSAudioNotification)->OnAudioOutHotPlug(
            Exchange::IDeviceSettingsAudio::AudioPortType::
                AUDIO_PORT_TYPE_HDMIARC,
            0, true);
        (&plugin._DSAudioNotification)->OnAudioFormatUpdate(
            Exchange::IDeviceSettingsAudio::AudioFormat::
                AUDIO_FORMAT_PCM);
        (&plugin._DSAudioNotification)->OnDolbyAtmosCapabilitiesChanged(
            static_cast<Exchange::IDeviceSettingsAudio::DolbyAtmosCapability>(0),
            true);
        (&plugin._DSAudioNotification)->OnAudioPortStateChanged(
            Exchange::IDeviceSettingsAudio::AudioPortState::
                AUDIO_PORT_STATE_INITIALIZED);
        (&plugin._DSAudioNotification)->OnAssociatedAudioMixingChanged(true);
        (&plugin._DSAudioNotification)->OnAudioFaderControlChanged(25);
        (&plugin._DSAudioNotification)->OnAudioPrimaryLanguageChanged("eng");
        (&plugin._DSAudioNotification)->OnAudioSecondaryLanguageChanged("spa");

        (&plugin._DSDisplayHotPlugNotification)->OnDisplayHDMIHotPlug(
            static_cast<Exchange::IDeviceSettingsDisplay::DisplayEvent>(0));
        (&plugin._DSDisplayNotification)->OnDisplayRxSense(
            static_cast<Exchange::IDeviceSettingsDisplay::DisplayEvent>(0));
        (&plugin._DSDisplayNotification)->OnDisplayRxSense(
            static_cast<Exchange::IDeviceSettingsDisplay::DisplayEvent>(1));

        (&plugin._DSVideoDeviceNotification)->OnDisplayFrameratePreChange("");
        (&plugin._DSVideoDeviceNotification)->OnDisplayFrameratePostChange("");
        (&plugin._DSVideoDeviceNotification)->OnZoomSettingsChanged(
            static_cast<Exchange::IDeviceSettingsVideoDevice::VideoZoom>(0));
        (&plugin._DSHDMIInNotification)->OnHDMIInEventHotPlug(
            static_cast<Exchange::IDeviceSettingsHDMIIn::HDMIInPort>(0),
            false);
        (&plugin._DSAudioNotification)->OnAudioOutHotPlug(
            Exchange::IDeviceSettingsAudio::AudioPortType::
                AUDIO_PORT_TYPE_HDMIARC,
            0, true);
    }

    static void ProcessArcInitiation(
        WPEFramework::Plugin::DisplaySettings& plugin,
        const JsonObject& parameters)
    {
        plugin.processARCInitiationEvent(parameters);
    }

    static void StartSadDetectionTimer(
        WPEFramework::Plugin::DisplaySettings& plugin)
    {
        std::lock_guard<std::mutex> lock(plugin.m_callMutex);
        if (!plugin.m_SADDetectionTimer.isActive()) {
            plugin.m_SADDetectionTimer.start(3000);
        }
    }

    static void StartArcCleanupTimers(
        WPEFramework::Plugin::DisplaySettings& plugin)
    {
        std::lock_guard<std::mutex> lock(plugin.m_callMutex);
        if (!plugin.m_timer.isActive()) {
            plugin.m_timer.start(30000);
        }
        if (!plugin.m_AudioDeviceDetectTimer.isActive()) {
            plugin.m_AudioDeviceDetectTimer.start(30000);
        }
        if (!plugin.m_SADDetectionTimer.isActive()) {
            plugin.m_SADDetectionTimer.start(30000);
        }
        if (!plugin.m_ArcDetectionTimer.isActive()) {
            plugin.m_ArcDetectionTimer.start(30000);
        }
        if (!plugin.m_AudioDevicePowerOnStatusTimer.isActive()) {
            plugin.m_AudioDevicePowerOnStatusTimer.start(30000);
        }
        if (!plugin.m_WarmupTimer.isActive()) {
            plugin.m_WarmupTimer.start(30000);
        }
    }

    static void ExpectArcCleanupTimersStopped(
        WPEFramework::Plugin::DisplaySettings& plugin)
    {
        EXPECT_FALSE(plugin.m_timer.isActive());
        EXPECT_FALSE(plugin.m_AudioDeviceDetectTimer.isActive());
        EXPECT_FALSE(plugin.m_SADDetectionTimer.isActive());
        EXPECT_FALSE(plugin.m_ArcDetectionTimer.isActive());
        EXPECT_FALSE(
            plugin.m_AudioDevicePowerOnStatusTimer.isActive());
        EXPECT_FALSE(plugin.m_WarmupTimer.isActive());
    }

    static Core::hresult SetPowerState(
        WPEFramework::Plugin::DisplaySettings& plugin,
        Exchange::IPowerManager::PowerState state)
    {
        plugin.m_powerState.store(state);
        if (!plugin._powerManagerPlugin) {
            return Core::ERROR_UNAVAILABLE;
        }
        return plugin._powerManagerPlugin->SetPowerState(
            0, state, "DisplaySettingsL2Test");
    }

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

    static bool RequestAudioDevicePowerStatus(
        WPEFramework::Plugin::DisplaySettings& plugin)
    {
        return plugin.requestAudioDevicePowerStatus();
    }

    static void ReinitializeCecClient(
        WPEFramework::Plugin::DisplaySettings& plugin)
    {
        plugin.stopCecTimeAndUnsubscribeEvent();
        plugin.getHdmiCecSinkPlugin();
    }

    static void RunCecTimerCallbacks(
        WPEFramework::Plugin::DisplaySettings& plugin)
    {
        plugin.onTimer();
        plugin.onWarmupTimerExpired();
    }

    static void StartReconnectAndWarmupTimers(
        WPEFramework::Plugin::DisplaySettings& plugin)
    {
        std::lock_guard<std::mutex> lock(plugin.m_callMutex);
        if (!plugin.m_timer.isActive()) {
            plugin.m_timer.start(30000);
        }
        if (!plugin.m_WarmupTimer.isActive()) {
            plugin.m_WarmupTimer.start(30000);
        }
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

};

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
        ON_CALL(*p_dsAudioHalMock, dsAudioOutIsConnected(::testing::_, ::testing::_))
            .WillByDefault(::testing::Invoke([](intptr_t, bool* connected) {
                *connected = true;
                return dsERR_NONE;
            }));
        ON_CALL(*p_dsAudioHalMock, dsIsAudioMute(::testing::_, ::testing::_))
            .WillByDefault(::testing::Invoke([](intptr_t, bool* muted) {
                *muted = false;
                return dsERR_NONE;
            }));
        ON_CALL(*p_dsAudioHalMock, dsGetStereoMode(::testing::_, ::testing::_))
            .WillByDefault(::testing::Invoke(
                [](intptr_t, dsAudioStereoMode_t* mode) {
                    *mode = dsAUDIO_STEREO_STEREO;
                    return dsERR_NONE;
                }));
        ON_CALL(*p_dsAudioHalMock, dsGetStereoAuto(::testing::_, ::testing::_))
            .WillByDefault(::testing::Invoke([](intptr_t, int* mode) {
                *mode = 0;
                return dsERR_NONE;
            }));
        ON_CALL(*p_dsAudioHalMock, dsGetSupportedARCTypes(::testing::_, ::testing::_))
            .WillByDefault(::testing::Invoke([](intptr_t, int* types) {
                *types = 3;
                return dsERR_NONE;
            }));
        ON_CALL(*p_dsAudioHalMock, dsSetStereoMode(::testing::_, ::testing::_))
            .WillByDefault(::testing::Return(dsERR_NONE));
        ON_CALL(*p_dsAudioHalMock, dsSetStereoAuto(::testing::_, ::testing::_))
            .WillByDefault(::testing::Return(dsERR_NONE));
        ON_CALL(*p_dsAudioHalMock, dsEnableAudioPort(::testing::_, ::testing::_))
            .WillByDefault(::testing::Return(dsERR_NONE));
        ON_CALL(*p_dsAudioHalMock, dsAudioEnableARC(::testing::_, ::testing::_))
            .WillByDefault(::testing::Return(dsERR_NONE));
        ON_CALL(*p_dsAudioHalMock, dsAudioSetSAD(::testing::_, ::testing::_))
            .WillByDefault(::testing::Return(dsERR_NONE));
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
        ON_CALL(*p_dsVideoPortHalMock, dsGetSurroundMode(::testing::_, ::testing::_))
            .WillByDefault(::testing::Invoke([](intptr_t, int* surround) {
                *surround = 2;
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

    void DeactivateAndWait(const char* callsign, bool reportFailures = true)
    {
        std::string state;
        const uint32_t stateStatus = GetPluginState(callsign, state);
        if (reportFailures) {
            EXPECT_EQ(Core::ERROR_NONE, stateStatus);
        }
        if (stateStatus != Core::ERROR_NONE || state == "deactivated") {
            return;
        }

        if (state == "activated" || state == "suspended") {
            (void)DeactivateService(callsign);
        }

        const uint32_t waitStatus =
            WaitForPluginState(callsign, "deactivated", 10000);
        if (reportFailures) {
            EXPECT_EQ(Core::ERROR_NONE, waitStatus);
        }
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

    bool WaitForCondition(
        const std::function<bool()>& condition,
        std::chrono::milliseconds timeout = std::chrono::seconds(3))
    {
        const auto deadline = std::chrono::steady_clock::now() + timeout;
        while (std::chrono::steady_clock::now() < deadline) {
            if (condition()) {
                return true;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
        return condition();
    }

    DisplaySettingsL2Test()
    {
        ConfigureDeviceSettingsHal();
        ConfigurePowerManagerHal();
        ActivateAndWait("org.rdk.PowerManager");
        ActivateAndWait("org.rdk.DeviceSettings");
        ActivateAndWait("org.rdk.DisplaySettings");
        if (Plugin::DisplaySettings::_instance != nullptr) {
            DisplaySettingsL2TestAccess::LoadDeviceSettingsConfiguration(
                *Plugin::DisplaySettings::_instance);
        }
    }

    ~DisplaySettingsL2Test() override
    {
        DeactivateAndWait("org.rdk.DisplaySettings", false);
        DeactivateAndWait("org.rdk.DeviceSettings", false);
        DeactivateAndWait("org.rdk.HdmiCecSink", false);
        DeactivateAndWait("org.rdk.PowerManager", false);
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
    parameters["audioPort"] = "HDMI0";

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
    parameters["audioPort"] = "HDMI0";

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
    parameters["audioPort"] = "HDMI0";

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
    parameters["audioPort"] = "HDMI0";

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
    parameters["volume"] = 2.0;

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
    parameters["videoDisplay"] = "HDMI0";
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
    parameters["videoDisplay"] = "HDMI0";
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
    parameters["videoDisplay"] = "HDMI0";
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
    parameters["videoDisplay"] = "HDMI0";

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

    ON_CALL(*p_dsVideoDeviceHalMock,
            dsGetSupportedVideoCodingFormats(::testing::_, ::testing::_))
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

TEST_F(DisplaySettingsL2Test, LoadsAllDeviceSettingsHandleCaches)
{
    Plugin::DisplaySettings* displaySettings =
        Plugin::DisplaySettings::_instance;
    ASSERT_NE(displaySettings, nullptr);

    const std::vector<std::string> audioPorts = {"HDMI0"};
    for (const std::string& port : audioPorts) {
        SCOPED_TRACE(port);
        EXPECT_TRUE(displaySettings->hasAudioPortHandle(port));
        EXPECT_NE(INVALID_DS_HANDLE,
                  displaySettings->getCachedAudioPortHandle(port));
    }

    const auto videoPorts = displaySettings->getVideoPortHandleEntries();
    EXPECT_NE(videoPorts.end(),
              std::find_if(videoPorts.begin(), videoPorts.end(),
                           [](const std::pair<std::string, int32_t>& entry) {
                               return entry.first == "HDMI0"
                                      && entry.second != INVALID_DS_HANDLE;
                           }));
    EXPECT_NE(INVALID_DS_HANDLE,
              displaySettings->getCachedVideoPortHandle("HDMI0"));
    EXPECT_NE(INVALID_DS_HANDLE,
              displaySettings->getCachedVideoDeviceHandle());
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

TEST_F(DisplaySettingsL2Test, ExercisesValidAudioAndVideoSetterHandlePaths)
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

TEST_F(DisplaySettingsL2Test, ReadHostEdidReturnsUnknownWhenProviderIsUnavailable)
{
    DeactivateAndWait("org.rdk.DeviceSettings");

    JsonObject parameters;
    JsonObject result;
    EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
        kDisplaySettingsCallsign, "readHostEDID",
        parameters, result));
    ASSERT_TRUE(result.HasLabel("success"));
    EXPECT_TRUE(result["success"].Boolean());
    ASSERT_TRUE(result.HasLabel("EDID"));
    EXPECT_EQ("dW5rbm93bg==", result["EDID"].String());
}

TEST_F(DisplaySettingsL2Test, Version2VolumeLevellerReportsHalFailureDefaults)
{
    ON_CALL(*p_dsAudioHalMock,
            dsGetVolumeLeveller(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));

    JsonObject parameters;
    parameters["audioPort"] = "HDMI0";
    JsonObject result;
    EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
        kDisplaySettingsV2Callsign, "getVolumeLeveller",
        parameters, result));
    ASSERT_TRUE(result.HasLabel("success"));
    EXPECT_FALSE(result["success"].Boolean());
    ASSERT_TRUE(result.HasLabel("mode"));
    ASSERT_TRUE(result.HasLabel("level"));
    EXPECT_EQ(0, result["mode"].Number());
    EXPECT_EQ(0, result["level"].Number());
}

TEST_F(DisplaySettingsL2Test, Version2VolumeLevellerRejectsMissingProviderAndPort)
{
    JsonObject parameters;
    parameters["audioPort"] = "UNKNOWN_AUDIO_PORT";
    JsonObject result;
    EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
        kDisplaySettingsV2Callsign, "getVolumeLeveller",
        parameters, result));
    ASSERT_TRUE(result.HasLabel("success"));
    EXPECT_FALSE(result["success"].Boolean());

    DeactivateAndWait("org.rdk.DeviceSettings");
    parameters["audioPort"] = "HDMI0";
    JsonObject unavailableResult;
    EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
        kDisplaySettingsV2Callsign, "getVolumeLeveller",
        parameters, unavailableResult));
    ASSERT_TRUE(unavailableResult.HasLabel("success"));
    EXPECT_FALSE(unavailableResult["success"].Boolean());
}

TEST_F(DisplaySettingsL2Test, Version2SurroundVirtualizerValidationAndModes)
{
    const auto invoke = [this](JsonObject& parameters, bool expectedSuccess) {
        JsonObject result;
        EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
            kDisplaySettingsV2Callsign, "setSurroundVirtualizer",
            parameters, result));
        ASSERT_TRUE(result.HasLabel("success"));
        EXPECT_EQ(expectedSuccess, result["success"].Boolean());
    };

    JsonObject missingMode;
    missingMode["audioPort"] = "HDMI0";
    invoke(missingMode, false);

    JsonObject invalidMode;
    invalidMode["audioPort"] = "HDMI0";
    invalidMode["mode"] = "3";
    invoke(invalidMode, false);

    JsonObject nonNumericMode;
    nonNumericMode["audioPort"] = "HDMI0";
    nonNumericMode["mode"] = "invalid";
    invoke(nonNumericMode, false);

    JsonObject missingBoost;
    missingBoost["audioPort"] = "HDMI0";
    missingBoost["mode"] = "1";
    invoke(missingBoost, false);

    JsonObject invalidBoost;
    invalidBoost["audioPort"] = "HDMI0";
    invalidBoost["mode"] = "1";
    invalidBoost["boost"] = "97";
    invoke(invalidBoost, false);

    JsonObject off;
    off["audioPort"] = "HDMI0";
    off["mode"] = "0";
    off["boost"] = "96";
    invoke(off, true);

    JsonObject automatic;
    automatic["audioPort"] = "HDMI0";
    automatic["mode"] = "2";
    automatic["boost"] = "invalid";
    invoke(automatic, true);
}

TEST_F(DisplaySettingsL2Test, Version2SurroundVirtualizerReportsProviderFailures)
{
    const auto invoke = [this](JsonObject& parameters) -> JsonObject {
        JsonObject result;
        EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
            kDisplaySettingsV2Callsign, "getSurroundVirtualizer",
            parameters, result));
        EXPECT_TRUE(result.HasLabel("success"));
        if (!result.HasLabel("success")) {
            return result;
        }
        EXPECT_FALSE(result["success"].Boolean());
        return result;
    };

    ON_CALL(*p_dsAudioHalMock,
            dsAudioOutIsConnected(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke(
            [](intptr_t, bool* connected) {
                *connected = false;
                return dsERR_NONE;
            }));
    JsonObject disconnected;
    disconnected["audioPort"] = "HDMI0";
    JsonObject disconnectedResult = invoke(disconnected);
    ASSERT_TRUE(disconnectedResult.HasLabel("mode"));
    ASSERT_TRUE(disconnectedResult.HasLabel("boost"));
    EXPECT_EQ(0, disconnectedResult["mode"].Number());
    EXPECT_EQ(0, disconnectedResult["boost"].Number());

    ON_CALL(*p_dsAudioHalMock,
            dsAudioOutIsConnected(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke(
            [](intptr_t, bool* connected) {
                *connected = true;
                return dsERR_NONE;
            }));
    ON_CALL(*p_dsAudioHalMock,
            dsGetSurroundVirtualizer(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    JsonObject halFailure = invoke(disconnected);
    ASSERT_TRUE(halFailure.HasLabel("mode"));
    ASSERT_TRUE(halFailure.HasLabel("boost"));
    EXPECT_EQ(0, halFailure["mode"].Number());
    EXPECT_EQ(0, halFailure["boost"].Number());

    DeactivateAndWait("org.rdk.DeviceSettings");
    JsonObject unavailable = invoke(disconnected);
    EXPECT_FALSE(unavailable["success"].Boolean());
}

TEST_F(DisplaySettingsL2Test, SetMutedValidationAndStateChangeMatrix)
{
    const auto invoke = [this](JsonObject& parameters, bool expectedSuccess) {
        JsonObject result;
        EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
            kDisplaySettingsCallsign, "setMuted",
            parameters, result));
        ASSERT_TRUE(result.HasLabel("success"));
        EXPECT_EQ(expectedSuccess, result["success"].Boolean());
    };

    JsonObject missing;
    missing["audioPort"] = "HDMI0";
    invoke(missing, false);

    JsonObject invalid;
    invalid["audioPort"] = "HDMI0";
    invalid["muted"] = "not-a-boolean";
    invoke(invalid, false);

    JsonArray invalidArray;
    invalidArray.Add(true);
    JsonObject nonScalar;
    nonScalar["audioPort"] = "HDMI0";
    nonScalar["muted"] = invalidArray;
    invoke(nonScalar, false);

    JsonObject unknownPort;
    unknownPort["audioPort"] = "UNKNOWN_AUDIO_PORT";
    unknownPort["muted"] = "true";
    invoke(unknownPort, false);

    ON_CALL(*p_dsAudioHalMock,
            dsSetAudioMute(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    JsonObject halFailure;
    halFailure["audioPort"] = "HDMI0";
    halFailure["muted"] = "true";
    invoke(halFailure, false);

    ON_CALL(*p_dsAudioHalMock,
            dsSetAudioMute(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_NONE));
    JsonObject changed;
    changed["audioPort"] = "HDMI0";
    changed["muted"] = "true";
    invoke(changed, true);
    changed["muted"] = "false";
    invoke(changed, true);
}

TEST_F(DisplaySettingsL2Test, SetVolumeLevelValidationAndChangeMatrix)
{
    const auto invoke = [this](JsonObject& parameters, bool expectedSuccess) {
        JsonObject result;
        EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
            kDisplaySettingsCallsign, "setVolumeLevel",
            parameters, result));
        ASSERT_TRUE(result.HasLabel("success"));
        EXPECT_EQ(expectedSuccess, result["success"].Boolean());
    };

    JsonObject missing;
    missing["audioPort"] = "HDMI0";
    invoke(missing, false);

    for (const char* invalidValue : {"-1", "101", "invalid"}) {
        JsonObject invalid;
        invalid["audioPort"] = "HDMI0";
        invalid["volumeLevel"] = invalidValue;
        invoke(invalid, false);
    }

    JsonObject unknownPort;
    unknownPort["audioPort"] = "UNKNOWN_AUDIO_PORT";
    unknownPort["volumeLevel"] = "50";
    invoke(unknownPort, false);

    ON_CALL(*p_dsAudioHalMock,
            dsGetAudioLevel(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    JsonObject getFailure;
    getFailure["audioPort"] = "HDMI0";
    getFailure["volumeLevel"] = "50";
    invoke(getFailure, false);

    ON_CALL(*p_dsAudioHalMock,
            dsGetAudioLevel(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke(
            [](intptr_t, float* level) {
                *level = 25.0F;
                return dsERR_NONE;
            }));
    ON_CALL(*p_dsAudioHalMock,
            dsSetAudioLevel(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    JsonObject setFailure;
    setFailure["audioPort"] = "HDMI0";
    setFailure["volumeLevel"] = "50";
    invoke(setFailure, false);

    ON_CALL(*p_dsAudioHalMock,
            dsSetAudioLevel(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_NONE));
    JsonObject changed;
    changed["audioPort"] = "HDMI0";
    changed["volumeLevel"] = "50";
    invoke(changed, true);

    ON_CALL(*p_dsAudioHalMock,
            dsGetAudioLevel(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke(
            [](intptr_t, float* level) {
                *level = 50.0F;
                return dsERR_NONE;
            }));
    JsonObject unchanged;
    unchanged["audioPort"] = "HDMI0";
    unchanged["volumeLevel"] = "50";
    invoke(unchanged, true);
}

TEST_F(DisplaySettingsL2Test, GetFaderControlReportsHandleAndHalFailures)
{
    JsonObject unknownPort;
    unknownPort["audioPort"] = "UNKNOWN_AUDIO_PORT";
    JsonObject unknownResult;
    EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
        kDisplaySettingsCallsign, "getFaderControl",
        unknownPort, unknownResult));
    ASSERT_TRUE(unknownResult.HasLabel("success"));
    EXPECT_FALSE(unknownResult["success"].Boolean());

    ON_CALL(*p_dsAudioHalMock,
            dsGetFaderControl(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    JsonObject parameters;
    parameters["audioPort"] = "HDMI0";
    JsonObject failureResult;
    EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
        kDisplaySettingsCallsign, "getFaderControl",
        parameters, failureResult));
    ASSERT_TRUE(failureResult.HasLabel("success"));
    EXPECT_FALSE(failureResult["success"].Boolean());
}

TEST_F(DisplaySettingsL2Test, CoversTvGetFaderControlUsesHostHandle)
{
    Plugin::DisplaySettings* displaySettings =
        Plugin::DisplaySettings::_instance;
    ASSERT_NE(displaySettings, nullptr);
    if (DisplaySettingsL2TestAccess::HasAudioPort(
            *displaySettings, "HDMI0")) {
        GTEST_SKIP() << "TV DeviceSettings profile not active";
    }

    ON_CALL(*p_dsAudioHalMock,
            dsGetFaderControl(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke(
            [](intptr_t handle, int* balance) {
                EXPECT_EQ(0, handle);
                *balance = -12;
                return dsERR_NONE;
            }));
    JsonObject parameters;
    JsonObject result;
    EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
        kDisplaySettingsCallsign, "getFaderControl",
        parameters, result));
    ASSERT_TRUE(result.HasLabel("success"));
    EXPECT_TRUE(result["success"].Boolean());
    EXPECT_EQ(-12, result["mixerBalance"].Number());

    ON_CALL(*p_dsAudioHalMock,
            dsGetFaderControl(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    JsonObject failureResult;
    EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
        kDisplaySettingsCallsign, "getFaderControl",
        parameters, failureResult));
    ASSERT_TRUE(failureResult.HasLabel("success"));
    EXPECT_FALSE(failureResult["success"].Boolean());
}

TEST_F(DisplaySettingsL2Test, GetPrimaryLanguageReportsStbFailures)
{
    JsonObject unknownPort;
    unknownPort["audioPort"] = "UNKNOWN_AUDIO_PORT";
    JsonObject unknownResult;
    EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
        kDisplaySettingsCallsign, "getPrimaryLanguage",
        unknownPort, unknownResult));
    ASSERT_TRUE(unknownResult.HasLabel("success"));
    EXPECT_FALSE(unknownResult["success"].Boolean());

    ON_CALL(*p_dsAudioHalMock,
            dsGetPrimaryLanguage(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    JsonObject parameters;
    parameters["audioPort"] = "HDMI0";
    JsonObject failureResult;
    EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
        kDisplaySettingsCallsign, "getPrimaryLanguage",
        parameters, failureResult));
    ASSERT_TRUE(failureResult.HasLabel("success"));
    EXPECT_FALSE(failureResult["success"].Boolean());
    ASSERT_TRUE(failureResult.HasLabel("lang"));
    EXPECT_EQ("None", failureResult["lang"].String());
}

TEST_F(DisplaySettingsL2Test, CoversTvGetPrimaryLanguageUsesHostHandle)
{
    Plugin::DisplaySettings* displaySettings =
        Plugin::DisplaySettings::_instance;
    ASSERT_NE(displaySettings, nullptr);
    if (DisplaySettingsL2TestAccess::HasAudioPort(
            *displaySettings, "HDMI0")) {
        GTEST_SKIP() << "TV DeviceSettings profile not active";
    }

    ON_CALL(*p_dsAudioHalMock,
            dsGetPrimaryLanguage(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke(
            [](intptr_t handle, char* language) {
                EXPECT_EQ(0, handle);
                std::strcpy(language, "eng");
                return dsERR_NONE;
            }));
    JsonObject parameters;
    JsonObject result;
    EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
        kDisplaySettingsCallsign, "getPrimaryLanguage",
        parameters, result));
    ASSERT_TRUE(result.HasLabel("success"));
    EXPECT_TRUE(result["success"].Boolean());
    EXPECT_EQ("eng", result["lang"].String());

    ON_CALL(*p_dsAudioHalMock,
            dsGetPrimaryLanguage(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    JsonObject failureResult;
    EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
        kDisplaySettingsCallsign, "getPrimaryLanguage",
        parameters, failureResult));
    ASSERT_TRUE(failureResult.HasLabel("success"));
    EXPECT_FALSE(failureResult["success"].Boolean());
    EXPECT_EQ("None", failureResult["lang"].String());
}

TEST_F(DisplaySettingsL2Test, SetSecondaryLanguageReportsStbFailures)
{
    JsonObject missingLanguage;
    missingLanguage["audioPort"] = "HDMI0";
    JsonObject missingResult;
    EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
        kDisplaySettingsCallsign, "setSecondaryLanguage",
        missingLanguage, missingResult));
    ASSERT_TRUE(missingResult.HasLabel("success"));
    EXPECT_FALSE(missingResult["success"].Boolean());

    JsonObject unknownPort;
    unknownPort["audioPort"] = "UNKNOWN_AUDIO_PORT";
    unknownPort["lang"] = "spa";
    JsonObject unknownResult;
    EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
        kDisplaySettingsCallsign, "setSecondaryLanguage",
        unknownPort, unknownResult));
    ASSERT_TRUE(unknownResult.HasLabel("success"));
    EXPECT_FALSE(unknownResult["success"].Boolean());

    ON_CALL(*p_dsAudioHalMock,
            dsSetSecondaryLanguage(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    JsonObject halFailure;
    halFailure["audioPort"] = "HDMI0";
    halFailure["lang"] = "spa";
    JsonObject failureResult;
    EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
        kDisplaySettingsCallsign, "setSecondaryLanguage",
        halFailure, failureResult));
    ASSERT_TRUE(failureResult.HasLabel("success"));
    EXPECT_FALSE(failureResult["success"].Boolean());
}

TEST_F(DisplaySettingsL2Test, CoversTvSetSecondaryLanguageUsesHostHandle)
{
    Plugin::DisplaySettings* displaySettings =
        Plugin::DisplaySettings::_instance;
    ASSERT_NE(displaySettings, nullptr);
    if (DisplaySettingsL2TestAccess::HasAudioPort(
            *displaySettings, "HDMI0")) {
        GTEST_SKIP() << "TV DeviceSettings profile not active";
    }

    EXPECT_CALL(*p_dsAudioHalMock,
                dsSetSecondaryLanguage(
                    ::testing::_, ::testing::_))
        .WillOnce(::testing::Invoke(
            [](intptr_t handle, const char* language) {
                EXPECT_EQ(0, handle);
                EXPECT_STREQ("spa", language);
                return dsERR_NONE;
            }));
    JsonObject parameters;
    parameters["lang"] = "spa";
    JsonObject result;
    EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
        kDisplaySettingsCallsign, "setSecondaryLanguage",
        parameters, result));
    ASSERT_TRUE(result.HasLabel("success"));
    EXPECT_TRUE(result["success"].Boolean());

    ON_CALL(*p_dsAudioHalMock,
            dsSetSecondaryLanguage(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    JsonObject failureResult;
    EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
        kDisplaySettingsCallsign, "setSecondaryLanguage",
        parameters, failureResult));
    ASSERT_TRUE(failureResult.HasLabel("success"));
    EXPECT_FALSE(failureResult["success"].Boolean());
}

TEST_F(DisplaySettingsL2Test, GetSecondaryLanguageReportsStbFailures)
{
    JsonObject unknownPort;
    unknownPort["audioPort"] = "UNKNOWN_AUDIO_PORT";
    JsonObject unknownResult;
    EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
        kDisplaySettingsCallsign, "getSecondaryLanguage",
        unknownPort, unknownResult));
    ASSERT_TRUE(unknownResult.HasLabel("success"));
    EXPECT_FALSE(unknownResult["success"].Boolean());

    ON_CALL(*p_dsAudioHalMock,
            dsGetSecondaryLanguage(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    JsonObject parameters;
    parameters["audioPort"] = "HDMI0";
    JsonObject failureResult;
    EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
        kDisplaySettingsCallsign, "getSecondaryLanguage",
        parameters, failureResult));
    ASSERT_TRUE(failureResult.HasLabel("success"));
    EXPECT_FALSE(failureResult["success"].Boolean());
    ASSERT_TRUE(failureResult.HasLabel("lang"));
    EXPECT_EQ("None", failureResult["lang"].String());
}

TEST_F(DisplaySettingsL2Test, CoversTvGetSecondaryLanguageUsesHostHandle)
{
    Plugin::DisplaySettings* displaySettings =
        Plugin::DisplaySettings::_instance;
    ASSERT_NE(displaySettings, nullptr);
    if (DisplaySettingsL2TestAccess::HasAudioPort(
            *displaySettings, "HDMI0")) {
        GTEST_SKIP() << "TV DeviceSettings profile not active";
    }

    ON_CALL(*p_dsAudioHalMock,
            dsGetSecondaryLanguage(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke(
            [](intptr_t handle, char* language) {
                EXPECT_EQ(0, handle);
                std::strcpy(language, "spa");
                return dsERR_NONE;
            }));
    JsonObject parameters;
    JsonObject result;
    EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
        kDisplaySettingsCallsign, "getSecondaryLanguage",
        parameters, result));
    ASSERT_TRUE(result.HasLabel("success"));
    EXPECT_TRUE(result["success"].Boolean());
    EXPECT_EQ("spa", result["lang"].String());

    ON_CALL(*p_dsAudioHalMock,
            dsGetSecondaryLanguage(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    JsonObject failureResult;
    EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
        kDisplaySettingsCallsign, "getSecondaryLanguage",
        parameters, failureResult));
    ASSERT_TRUE(failureResult.HasLabel("success"));
    EXPECT_FALSE(failureResult["success"].Boolean());
    EXPECT_EQ("None", failureResult["lang"].String());
}

TEST_F(DisplaySettingsL2Test, GetSinkAtmosCapabilityReportsStbFailures)
{
    JsonObject unknownPort;
    unknownPort["audioPort"] = "UNKNOWN_AUDIO_PORT";
    JsonObject unknownResult;
    EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
        kDisplaySettingsCallsign, "getSinkAtmosCapability",
        unknownPort, unknownResult));
    ASSERT_TRUE(unknownResult.HasLabel("success"));
    EXPECT_FALSE(unknownResult["success"].Boolean());

    ON_CALL(*p_dsAudioHalMock,
            dsAudioOutIsConnected(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke(
            [](intptr_t, bool* connected) {
                *connected = false;
                return dsERR_NONE;
            }));
    JsonObject disconnected;
    disconnected["audioPort"] = "HDMI0";
    JsonObject disconnectedResult;
    EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
        kDisplaySettingsCallsign, "getSinkAtmosCapability",
        disconnected, disconnectedResult));
    ASSERT_TRUE(disconnectedResult.HasLabel("success"));
    EXPECT_FALSE(disconnectedResult["success"].Boolean());

    ON_CALL(*p_dsAudioHalMock,
            dsAudioOutIsConnected(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke(
            [](intptr_t, bool* connected) {
                *connected = true;
                return dsERR_NONE;
            }));
    ON_CALL(*p_dsAudioHalMock,
            dsGetSinkDeviceAtmosCapability(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    JsonObject halResult;
    EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
        kDisplaySettingsCallsign, "getSinkAtmosCapability",
        disconnected, halResult));
    ASSERT_TRUE(halResult.HasLabel("success"));
    EXPECT_FALSE(halResult["success"].Boolean());
}

TEST_F(DisplaySettingsL2Test, CoversTvGetSinkAtmosCapabilityHostAndArcPaths)
{
    Plugin::DisplaySettings* displaySettings =
        Plugin::DisplaySettings::_instance;
    ASSERT_NE(displaySettings, nullptr);
    if (DisplaySettingsL2TestAccess::HasAudioPort(
            *displaySettings, "HDMI0")) {
        GTEST_SKIP() << "TV DeviceSettings profile not active";
    }

    ON_CALL(*p_dsAudioHalMock,
            dsGetSinkDeviceAtmosCapability(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke(
            [](intptr_t handle, dsATMOSCapability_t* capability) {
                EXPECT_EQ(0, handle);
                *capability = dsAUDIO_ATMOS_ATMOSMETADATA;
                return dsERR_NONE;
            }));
    JsonObject hostParameters;
    JsonObject hostResult;
    EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
        kDisplaySettingsCallsign, "getSinkAtmosCapability",
        hostParameters, hostResult));
    ASSERT_TRUE(hostResult.HasLabel("success"));
    EXPECT_TRUE(hostResult["success"].Boolean());

    ON_CALL(*p_dsAudioHalMock,
            dsAudioOutIsConnected(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke(
            [](intptr_t, bool* connected) {
                *connected = true;
                return dsERR_NONE;
            }));
    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, true,
        static_cast<int>(
            Exchange::IDeviceSettingsAudio::AudioARCType::AUDIO_ARCTYPE_ARC),
        true, Plugin::DisplaySettings::AUDIO_DEVICE_SAD_CLEARED);
    JsonObject arcParameters;
    arcParameters["audioPort"] = "HDMI_ARC0";
    JsonObject arcResult;
    EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
        kDisplaySettingsCallsign, "getSinkAtmosCapability",
        arcParameters, arcResult));
    ASSERT_TRUE(arcResult.HasLabel("success"));
    EXPECT_TRUE(arcResult["success"].Boolean());

    ON_CALL(*p_dsAudioHalMock,
            dsGetSinkDeviceAtmosCapability(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    JsonObject failureResult;
    EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
        kDisplaySettingsCallsign, "getSinkAtmosCapability",
        hostParameters, failureResult));
    ASSERT_TRUE(failureResult.HasLabel("success"));
    EXPECT_FALSE(failureResult["success"].Boolean());
}

TEST_F(DisplaySettingsL2Test, CoversPreferredColorDepthSwitchCases)
{
    const std::vector<std::pair<dsDisplayColorDepth_t, const char*>>
        colorDepthCases = {
        {dsDISPLAY_COLORDEPTH_8BIT, "8 Bit"},
        {dsDISPLAY_COLORDEPTH_10BIT, "10 Bit"},
        {dsDISPLAY_COLORDEPTH_12BIT, "12 Bit"},
        {dsDISPLAY_COLORDEPTH_AUTO, "Auto"},
    };

    for (const auto& depthCase : colorDepthCases) {
        SCOPED_TRACE(depthCase.second);
        ON_CALL(*p_dsVideoPortHalMock,
                dsGetPreferredColorDepth(::testing::_, ::testing::_))
            .WillByDefault(::testing::Invoke(
                [depthCase](
                    intptr_t, dsDisplayColorDepth_t* depth) {
                    *depth = depthCase.first;
                    return dsERR_NONE;
                }));

        JsonObject parameters;
        parameters["videoDisplay"] = "HDMI0";
        parameters["persist"] = false;
        JsonObject result;
        EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
            kDisplaySettingsCallsign, "getPreferredColorDepth",
            parameters, result));
        ASSERT_TRUE(result.HasLabel("success"));
        EXPECT_TRUE(result["success"].Boolean());
        ASSERT_TRUE(result.HasLabel("colorDepth"));
        EXPECT_EQ(std::string(depthCase.second),
                  result["colorDepth"].String());
    }

    ON_CALL(*p_dsVideoPortHalMock,
            dsGetPreferredColorDepth(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke(
            [](intptr_t, dsDisplayColorDepth_t* depth) {
                *depth = static_cast<dsDisplayColorDepth_t>(99);
                return dsERR_NONE;
            }));
    JsonObject unknownParameters;
    unknownParameters["videoDisplay"] = "HDMI0";
    unknownParameters["persist"] = false;
    JsonObject unknownResult;
    EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
        kDisplaySettingsCallsign, "getPreferredColorDepth",
        unknownParameters, unknownResult));
    ASSERT_TRUE(unknownResult.HasLabel("success"));
    EXPECT_FALSE(unknownResult["success"].Boolean());

    ON_CALL(*p_dsVideoPortHalMock,
            dsGetPreferredColorDepth(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    JsonObject failureResult;
    EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
        kDisplaySettingsCallsign, "getPreferredColorDepth",
        unknownParameters, failureResult));
    ASSERT_TRUE(failureResult.HasLabel("success"));
    EXPECT_FALSE(failureResult["success"].Boolean());
}

TEST_F(DisplaySettingsL2Test, CoversDisplayAspectRatioSwitchCases)
{
    Plugin::DisplaySettings* displaySettings =
        Plugin::DisplaySettings::_instance;
    ASSERT_NE(displaySettings, nullptr);
    DisplaySettingsL2TestAccess::SetCachedDisplayHandle(
        *displaySettings, "HDMI0", 4);

    const std::vector<std::pair<int, const char*>> aspectCases = {
        {0, "4x3"},
        {1, "16x9"},
        {99, "Unknown"},
    };
    for (const auto& aspectCase : aspectCases) {
        SCOPED_TRACE(aspectCase.second);
        ON_CALL(*p_dsDisplayHalMock,
                dsGetDisplayAspectRatio(::testing::_, ::testing::_))
            .WillByDefault(::testing::Invoke(
                [aspectCase](intptr_t, auto* aspectRatio) {
                    using Value =
                        typename std::decay<decltype(*aspectRatio)>::type;
                    *aspectRatio =
                        static_cast<Value>(aspectCase.first);
                    return dsERR_NONE;
                }));

        JsonObject parameters;
        parameters["videoDisplay"] = "HDMI0";
        JsonObject result;
        EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
            kDisplaySettingsCallsign, "getDisplayAspectRatio",
            parameters, result));
        ASSERT_TRUE(result.HasLabel("success"));
        EXPECT_TRUE(result["success"].Boolean());
        EXPECT_EQ(std::string(aspectCase.second),
                  result["aspectRatio"].String());
        EXPECT_EQ(aspectCase.first, result["aspectRatioValue"].Number());
    }

    ON_CALL(*p_dsDisplayHalMock,
            dsGetDisplayAspectRatio(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    JsonObject parameters;
    parameters["videoDisplay"] = "HDMI0";
    JsonObject failureResult;
    EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
        kDisplaySettingsCallsign, "getDisplayAspectRatio",
        parameters, failureResult));
    ASSERT_TRUE(failureResult.HasLabel("success"));
    EXPECT_FALSE(failureResult["success"].Boolean());
}

TEST_F(DisplaySettingsL2Test, CoversColorDepthCapabilityBits)
{
    const std::vector<std::pair<unsigned int, std::vector<std::string>>>
        capabilityCases = {
        {0u, {"none"}},
        {static_cast<unsigned int>(dsDISPLAY_COLORDEPTH_8BIT), {"8 Bit"}},
        {static_cast<unsigned int>(dsDISPLAY_COLORDEPTH_10BIT), {"10 Bit"}},
        {static_cast<unsigned int>(dsDISPLAY_COLORDEPTH_12BIT), {"12 Bit"}},
        {static_cast<unsigned int>(dsDISPLAY_COLORDEPTH_AUTO), {"Auto"}},
        {static_cast<unsigned int>(
             dsDISPLAY_COLORDEPTH_8BIT |
             dsDISPLAY_COLORDEPTH_10BIT |
             dsDISPLAY_COLORDEPTH_12BIT |
             dsDISPLAY_COLORDEPTH_AUTO),
         {"8 Bit", "10 Bit", "12 Bit", "Auto"}},
    };

    for (const auto& capabilityCase : capabilityCases) {
        ON_CALL(*p_dsVideoPortHalMock,
                dsColorDepthCapabilities(::testing::_, ::testing::_))
            .WillByDefault(::testing::Invoke(
                [capabilityCase](intptr_t, unsigned int* capabilities) {
                    *capabilities = capabilityCase.first;
                    return dsERR_NONE;
                }));

        JsonObject parameters;
        parameters["videoDisplay"] = "HDMI0";
        JsonObject result;
        EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
            kDisplaySettingsCallsign, "getColorDepthCapabilities",
            parameters, result));
        ASSERT_TRUE(result.HasLabel("success"));
        EXPECT_TRUE(result["success"].Boolean());
        const JsonArray actual = result["capabilities"].Array();
        ASSERT_EQ(capabilityCase.second.size(), actual.Length());
        for (uint32_t index = 0; index < actual.Length(); ++index) {
            EXPECT_EQ(capabilityCase.second[index],
                      actual[index].String());
        }
    }

    ON_CALL(*p_dsVideoPortHalMock,
            dsColorDepthCapabilities(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    JsonObject parameters;
    parameters["videoDisplay"] = "HDMI0";
    JsonObject failureResult;
    EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
        kDisplaySettingsCallsign, "getColorDepthCapabilities",
        parameters, failureResult));
    ASSERT_TRUE(failureResult.HasLabel("success"));
    EXPECT_TRUE(failureResult["success"].Boolean());
    EXPECT_EQ(1u, failureResult["capabilities"].Array().Length());
    EXPECT_EQ("none", failureResult["capabilities"].Array()[0].String());
}

TEST_F(DisplaySettingsL2Test, RequestAudioDevicePowerStatusFailsWhenCecUnavailable)
{
    Plugin::DisplaySettings* displaySettings =
        Plugin::DisplaySettings::_instance;
    ASSERT_NE(displaySettings, nullptr);
    DeactivateAndWait("org.rdk.HdmiCecSink");

    EXPECT_FALSE(
        DisplaySettingsL2TestAccess::RequestAudioDevicePowerStatus(
            *displaySettings));
}

TEST_F(DisplaySettingsL2Test, AcquiresCecClientWithoutSecurityAgent)
{
    Plugin::DisplaySettings* displaySettings =
        Plugin::DisplaySettings::_instance;
    ASSERT_NE(displaySettings, nullptr);
    DisplaySettingsL2TestAccess::ReinitializeCecClient(*displaySettings);
}

TEST_F(DisplaySettingsL2Test, CecTimerRetriesAndSubscriptionBranches)
{
    Plugin::DisplaySettings* displaySettings =
        Plugin::DisplaySettings::_instance;
    ASSERT_NE(displaySettings, nullptr);

    DeactivateAndWait("org.rdk.HdmiCecSink");
    DisplaySettingsL2TestAccess::SetCecRuntimeState(
        *displaySettings, false, false);
    DisplaySettingsL2TestAccess::StartReconnectAndWarmupTimers(
        *displaySettings);
    DisplaySettingsL2TestAccess::RunCecTimerCallbacks(*displaySettings);
    EXPECT_FALSE(DisplaySettingsL2TestAccess::CecSubscribed(
        *displaySettings));

    ActivateAndWait("org.rdk.HdmiCecSink");
    JsonObject configure;
    configure["success"] = true;
    configure["enabled"] = true;
    configure["connected"] = false;
    JsonObject configureResult;
    ASSERT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
        "org.rdk.HdmiCecSink.1", "setTestResult",
        configure, configureResult));

    DisplaySettingsL2TestAccess::SetCecRuntimeState(
        *displaySettings, false, false);
    DisplaySettingsL2TestAccess::RunCecTimerCallbacks(*displaySettings);
    EXPECT_TRUE(DisplaySettingsL2TestAccess::CecSubscribed(
        *displaySettings));
    EXPECT_FALSE(displaySettings->m_timer.isActive());
    EXPECT_FALSE(displaySettings->m_WarmupTimer.isActive());

    DisplaySettingsL2TestAccess::StartReconnectAndWarmupTimers(
        *displaySettings);
    DisplaySettingsL2TestAccess::RunCecTimerCallbacks(*displaySettings);
    EXPECT_FALSE(displaySettings->m_timer.isActive());
    EXPECT_FALSE(displaySettings->m_WarmupTimer.isActive());
}

TEST_F(DisplaySettingsL2Test, CoversTvStandbyCleansArcStateAndTimers)
{
    Plugin::DisplaySettings* displaySettings =
        Plugin::DisplaySettings::_instance;
    ASSERT_NE(displaySettings, nullptr);
    if (!DisplaySettingsL2TestAccess::HasAudioPort(
            *displaySettings, "HDMI_ARC0")) {
        GTEST_SKIP() << "HDMI ARC port is not configured";
    }

    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, true,
        static_cast<int>(
            Exchange::IDeviceSettingsAudio::AudioARCType::AUDIO_ARCTYPE_ARC),
        true, Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UPDATED);
    DisplaySettingsL2TestAccess::SetArcRoutingState(
        *displaySettings,
        Plugin::DisplaySettings::ARC_STATE_ARC_INITIATED);
    DisplaySettingsL2TestAccess::StartArcCleanupTimers(*displaySettings);

    DisplaySettingsL2TestAccess::PowerModeChanged(
        *displaySettings,
        Exchange::IPowerManager::POWER_STATE_ON,
        Exchange::IPowerManager::POWER_STATE_STANDBY);
    WaitForEventDispatch();

    EXPECT_EQ(
        Plugin::DisplaySettings::ARC_STATE_ARC_TERMINATED,
        DisplaySettingsL2TestAccess::ArcRoutingState(*displaySettings));
    EXPECT_FALSE(DisplaySettingsL2TestAccess::ArcDeviceConnected(
        *displaySettings));
    EXPECT_EQ(
        Plugin::DisplaySettings::ARC_EARC_DISCONNECTED,
        DisplaySettingsL2TestAccess::ArcConnectionNotificationState(
            *displaySettings));
    EXPECT_EQ(
        Plugin::DisplaySettings::AUDIO_DEVICE_POWER_STATE_UNKNOWN,
        DisplaySettingsL2TestAccess::AudioDevicePowerState(
            *displaySettings));
    DisplaySettingsL2TestAccess::ExpectArcCleanupTimersStopped(
        *displaySettings);
}

TEST_F(DisplaySettingsL2Test, IsConnectedDeviceRepeaterNegativeMatrix)
{
    ON_CALL(*p_dsVideoPortHalMock,
            dsIsDisplayConnected(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke(
            [](intptr_t, bool* connected) {
                *connected = false;
                return dsERR_NONE;
            }));
    JsonObject disconnectedParameters;
    JsonObject disconnectedResult;
    EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
        kDisplaySettingsCallsign, "isConnectedDeviceRepeater",
        disconnectedParameters, disconnectedResult));
    ASSERT_TRUE(disconnectedResult.HasLabel("success"));
    EXPECT_FALSE(disconnectedResult["success"].Boolean());

    ON_CALL(*p_dsVideoPortHalMock,
            dsIsDisplayConnected(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke(
            [](intptr_t, bool* connected) {
                *connected = true;
                return dsERR_NONE;
            }));
    ON_CALL(*p_dsDisplayHalMock,
            dsGetDisplay(::testing::_, ::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    JsonObject handleParameters;
    JsonObject handleFailure;
    EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
        kDisplaySettingsCallsign, "isConnectedDeviceRepeater",
        handleParameters, handleFailure));
    ASSERT_TRUE(handleFailure.HasLabel("success"));
    EXPECT_FALSE(handleFailure["success"].Boolean());

    ON_CALL(*p_dsDisplayHalMock,
            dsGetDisplay(::testing::_, ::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke(
            [](dsVideoPortType_t, int, intptr_t* handle) {
                *handle = 4;
                return dsERR_NONE;
            }));
    ASSERT_NE(m_displayEventCB, nullptr);
    m_displayEventCB(
        0, static_cast<dsDisplayEvent_t>(1), nullptr);
    ON_CALL(*p_dsDisplayHalMock, dsGetEDID(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    JsonObject edidParameters;
    JsonObject edidFailure;
    EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
        kDisplaySettingsCallsign, "isConnectedDeviceRepeater",
        edidParameters, edidFailure));
    ASSERT_TRUE(edidFailure.HasLabel("success"));
    EXPECT_TRUE(edidFailure["success"].Boolean());
    EXPECT_FALSE(edidFailure["HdcpRepeater"].Boolean());
}

TEST_F(DisplaySettingsL2Test, IsConnectedDeviceRepeaterMapsEdid)
{
    ASSERT_NE(m_displayEventCB, nullptr);
    m_displayEventCB(
        0, static_cast<dsDisplayEvent_t>(1), nullptr);
    ON_CALL(*p_dsVideoPortHalMock,
            dsIsDisplayConnected(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke(
            [](intptr_t, bool* connected) {
                *connected = true;
                return dsERR_NONE;
            }));
    ON_CALL(*p_dsDisplayHalMock,
            dsGetDisplay(::testing::_, ::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke(
            [](dsVideoPortType_t, int, intptr_t* handle) {
                *handle = 4;
                return dsERR_NONE;
            }));
    ON_CALL(*p_dsDisplayHalMock, dsGetEDID(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke(
            [](intptr_t, dsDisplayEDID_t* edid) {
                std::memset(edid, 0, sizeof(*edid));
                edid->isRepeater = true;
                return dsERR_NONE;
            }));

    JsonObject parameters;
    JsonObject result;
    EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
        kDisplaySettingsCallsign, "isConnectedDeviceRepeater",
        parameters, result));
    ASSERT_TRUE(result.HasLabel("success"));
    EXPECT_TRUE(result["success"].Boolean());
    EXPECT_TRUE(result["HdcpRepeater"].Boolean());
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
    const auto invokeSoundMode = [this](
        const char* audioPort, const char* soundMode, bool persist,
        bool expectedSuccess) {
        JsonObject parameters;
        JsonObject result;
        parameters["audioPort"] = audioPort;
        parameters["soundMode"] = soundMode;
        parameters["persist"] = persist;
        const uint32_t status = InvokeServiceMethod(
            kDisplaySettingsCallsign, "setSoundMode", parameters, result);
        SCOPED_TRACE(soundMode);
        EXPECT_EQ(Core::ERROR_NONE, status);
        ASSERT_TRUE(result.HasLabel("success"));
        EXPECT_EQ(expectedSuccess, result["success"].Boolean());
    };

    const std::vector<const char*> modes = {
        "mono", "stereo", "surround", "passthru",
        "dolbydigital", "dolbydigitalplus", "dolby digital 5.1",
        "auto"
    };
    for (const char* mode : modes) {
        invokeSoundMode("HDMI0", mode, true, true);
        invokeSoundMode("HDMI0", mode, false, true);
    }

    Plugin::DisplaySettings* displaySettings =
        Plugin::DisplaySettings::_instance;
    ASSERT_NE(displaySettings, nullptr);

    const auto arc =
        static_cast<int>(
            Exchange::IDeviceSettingsAudio::AudioARCType::AUDIO_ARCTYPE_ARC);
    const auto earc =
        static_cast<int>(
            Exchange::IDeviceSettingsAudio::AudioARCType::AUDIO_ARCTYPE_EARC);
    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, true, arc, false,
        Plugin::DisplaySettings::AUDIO_DEVICE_SAD_CLEARED);
    invokeSoundMode("HDMI_ARC0", "stereo", true, false);
    invokeSoundMode("HDMI_ARC0", "passthru", false, false);
    invokeSoundMode("HDMI_ARC0", "surround", true, false);

    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, true, earc, false,
        Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UNKNOWN);
    invokeSoundMode("HDMI_ARC0", "auto", true, false);

    invokeSoundMode("invalid", "stereo", true, false);
    invokeSoundMode("HDMI0", "unsupported", true, true);

    ON_CALL(*p_dsAudioHalMock, dsAudioOutIsConnected(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke([](intptr_t, bool* connected) {
            *connected = false;
            return dsERR_NONE;
        }));
    invokeSoundMode("HDMI0", "stereo", true, true);

    const std::vector<std::pair<const char*, int>> getterModes = {
        {"HDMI0", 0},
        {"HDMI0", 1},
        {"HDMI0", 0},
        {"HDMI_ARC0", 1},
    };
    for (const auto& testCase : getterModes) {
        ON_CALL(*p_dsAudioHalMock, dsGetStereoAuto(::testing::_, ::testing::_))
            .WillByDefault(::testing::Invoke(
                [testCase](intptr_t, int* autoMode) {
                    *autoMode = testCase.second;
                    return dsERR_NONE;
                }));
        JsonObject parameters;
        parameters["audioPort"] = testCase.first;
        JsonObject result;
        EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
            kDisplaySettingsCallsign, "getSoundMode",
            parameters, result));
        EXPECT_TRUE(result.HasLabel("soundMode"));
    }
}

TEST_F(DisplaySettingsL2Test, CoversHdmiSoundModeAndGetterAlternates)
{
    const auto invokeSetter = [this](const char* mode, bool persist,
                                     bool expectedSuccess) {
        JsonObject parameters;
        parameters["audioPort"] = "HDMI0";
        parameters["soundMode"] = mode;
        parameters["persist"] = persist;
        JsonObject result;
        EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
            kDisplaySettingsCallsign, "setSoundMode",
            parameters, result));
        ASSERT_TRUE(result.HasLabel("success"));
        EXPECT_EQ(expectedSuccess, result["success"].Boolean()) << mode;
    };

    ON_CALL(*p_dsVideoPortHalMock, dsIsDisplayConnected(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke([](intptr_t, bool* connected) {
            *connected = true;
            return dsERR_NONE;
        }));
    ON_CALL(*p_dsVideoPortHalMock, dsGetSurroundMode(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke([](intptr_t, int* surround) {
            *surround = 2;
            return dsERR_NONE;
        }));

    for (const char* mode : {
             "mono", "stereo", "surround", "passthru",
             "dolbydigital", "dolbydigitalplus",
             "dolby digital 5.1", "auto"}) {
        invokeSetter(mode, true, true);
    }

    JsonObject noPort;
    noPort["soundMode"] = "stereo";
    JsonObject noPortResult;
    EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
        kDisplaySettingsCallsign, "setSoundMode", noPort, noPortResult));

    ON_CALL(*p_dsAudioHalMock, dsSetStereoAuto(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    invokeSetter("auto", true, true);
    ON_CALL(*p_dsAudioHalMock, dsSetStereoAuto(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_NONE));
    ON_CALL(*p_dsAudioHalMock, dsSetStereoMode(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    invokeSetter("stereo", false, false);
    ON_CALL(*p_dsAudioHalMock, dsSetStereoMode(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_NONE));
    ON_CALL(*p_dsVideoPortHalMock, dsGetSurroundMode(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    invokeSetter("auto", true, false);

    const std::vector<dsAudioStereoMode_t> stereoModes = {
        dsAUDIO_STEREO_MONO,
        dsAUDIO_STEREO_STEREO,
        dsAUDIO_STEREO_SURROUND,
        dsAUDIO_STEREO_DD,
        dsAUDIO_STEREO_DDPLUS,
        dsAUDIO_STEREO_PASSTHRU
    };
    for (size_t index = 0; index < stereoModes.size(); ++index) {
        ON_CALL(*p_dsAudioHalMock, dsGetStereoMode(::testing::_, ::testing::_))
            .WillByDefault(::testing::Invoke(
                [index, &stereoModes](intptr_t, dsAudioStereoMode_t* mode) {
                    *mode = stereoModes[index];
                    return dsERR_NONE;
                }));
        ON_CALL(*p_dsAudioHalMock, dsGetStereoAuto(::testing::_, ::testing::_))
            .WillByDefault(::testing::Invoke(
                [index](intptr_t, int* autoMode) {
                    *autoMode = static_cast<int>(index == 2);
                    return dsERR_NONE;
                }));

        JsonObject parameters;
        parameters["audioPort"] = "HDMI0";
        JsonObject result;
        EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
            kDisplaySettingsCallsign, "getSoundMode",
            parameters, result));
        ASSERT_TRUE(result.HasLabel("soundMode"));
    }

    ON_CALL(*p_dsVideoPortHalMock, dsIsDisplayConnected(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke([](intptr_t, bool* connected) {
            *connected = false;
            return dsERR_NONE;
        }));
    for (const char* port : {"HDMI0", "HDMI_ARC0", "HDMI0", "UNKNOWN"}) {
        JsonObject parameters;
        parameters["audioPort"] = port;
        JsonObject result;
        EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
            kDisplaySettingsCallsign, "getSoundMode",
            parameters, result));
    }
}

TEST_F(DisplaySettingsL2Test, TransfersL1SoundAndAudioPortFailureMatrices)
{
    Plugin::DisplaySettings* displaySettings =
        Plugin::DisplaySettings::_instance;
    ASSERT_NE(displaySettings, nullptr);
    ASSERT_EQ(Core::ERROR_NONE, DisplaySettingsL2TestAccess::SetPowerState(
        *displaySettings, Exchange::IPowerManager::POWER_STATE_ON));
    WaitForEventDispatch();

    const auto setSound = [this](const char* port, const char* mode,
                                 bool persist) {
        JsonObject parameters;
        parameters["audioPort"] = port;
        parameters["soundMode"] = mode;
        parameters["persist"] = persist;
        JsonObject result;
        EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
            kDisplaySettingsCallsign, "setSoundMode", parameters, result));
        ASSERT_TRUE(result.HasLabel("success"));
    };

    ON_CALL(*p_dsAudioHalMock, dsSetStereoAuto(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_NONE));
    ON_CALL(*p_dsAudioHalMock, dsSetStereoMode(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_NONE));
    for (const char* port : {
             "HDMI0", "SPDIF0", "SPEAKER0", "HEADPHONE0"}) {
        if (!DisplaySettingsL2TestAccess::HasAudioPort(
                *displaySettings, port)) {
            continue;
        }
        for (const char* mode : {
                 "mono", "stereo", "surround", "passthru",
                 "dolbydigital", "dolbydigitalplus",
                 "dolby digital 5.1", "auto"}) {
            setSound(port, mode, false);
        }
    }
    setSound("missing", "stereo", false);

    ON_CALL(*p_dsAudioHalMock, dsSetStereoAuto(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    setSound("HDMI0", "auto", true);
    ON_CALL(*p_dsAudioHalMock, dsSetStereoAuto(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_NONE));
    ON_CALL(*p_dsAudioHalMock, dsSetStereoMode(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    setSound("HDMI0", "stereo", true);
    ON_CALL(*p_dsAudioHalMock, dsSetStereoMode(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_NONE));

    const auto setPort = [this](const char* port, bool enable) {
        JsonObject parameters;
        parameters["audioPort"] = port;
        parameters["enable"] = enable;
        JsonObject result;
        EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
            kDisplaySettingsCallsign, "setEnableAudioPort",
            parameters, result));
        ASSERT_TRUE(result.HasLabel("success"));
    };

    ON_CALL(*p_dsAudioHalMock, dsEnableAudioPort(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_NONE));
    for (const char* port : {
             "HDMI0", "SPDIF0", "SPEAKER0", "HEADPHONE0"}) {
        if (!DisplaySettingsL2TestAccess::HasAudioPort(
                *displaySettings, port)) {
            continue;
        }
        setPort(port, true);
        setPort(port, false);
    }
    ON_CALL(*p_dsAudioHalMock, dsEnableAudioPort(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    setPort("HDMI0", false);
    setPort("missing", false);
}

TEST_F(DisplaySettingsL2Test, ExercisesAudioEnableArcAndSadStateMatrix)
{
    Plugin::DisplaySettings* displaySettings =
        Plugin::DisplaySettings::_instance;
    ASSERT_NE(displaySettings, nullptr);
    ASSERT_EQ(Core::ERROR_NONE, DisplaySettingsL2TestAccess::SetPowerState(
        *displaySettings, Exchange::IPowerManager::POWER_STATE_ON));
    WaitForEventDispatch();

    const auto invoke = [this](const char* port, bool enable,
                               bool expectedSuccess) {
        ON_CALL(*p_dsAudioHalMock,
                dsIsAudioPortEnabled(::testing::_, ::testing::_))
            .WillByDefault(::testing::Invoke(
                [enable](intptr_t, bool* enabled) {
                    *enabled = enable;
                    return dsERR_NONE;
                }));
        JsonObject parameters;
        parameters["audioPort"] = port;
        parameters["enable"] = enable;
        JsonObject result;
        EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
            kDisplaySettingsCallsign, "setEnableAudioPort",
            parameters, result));
        ASSERT_TRUE(result.HasLabel("success"));
        EXPECT_EQ(expectedSuccess, result["success"].Boolean());
    };

    ON_CALL(*p_dsAudioHalMock, dsIsAudioMute(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke([](intptr_t, bool* muted) {
            *muted = true;
            return dsERR_NONE;
        }));
    ON_CALL(*p_dsAudioHalMock, dsSetAudioMute(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_NONE));
    invoke("HDMI0", true, true);
    invoke("HDMI0", false, true);

    const int arc =
        static_cast<int>(
            Exchange::IDeviceSettingsAudio::AudioARCType::AUDIO_ARCTYPE_ARC);
    const int earc =
        static_cast<int>(
            Exchange::IDeviceSettingsAudio::AudioARCType::AUDIO_ARCTYPE_EARC);

    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, false, 0, false,
        Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UNKNOWN);
    invoke("HDMI_ARC0", true, false);

    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, true, earc, false,
        Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UNKNOWN);
    invoke("HDMI_ARC0", true, false);
    invoke("HDMI_ARC0", true, false);

    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, true, arc, false,
        Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UPDATED);
    ON_CALL(*p_dsAudioHalMock, dsGetStereoMode(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke(
            [](intptr_t, dsAudioStereoMode_t* mode) {
                *mode = dsAUDIO_STEREO_PASSTHRU;
                return dsERR_NONE;
            }));
    invoke("HDMI_ARC0", true, false);

    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, true, arc, false,
        Plugin::DisplaySettings::AUDIO_DEVICE_SAD_RECEIVED);
    invoke("HDMI_ARC0", true, false);

    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, true, arc, false,
        Plugin::DisplaySettings::AUDIO_DEVICE_SAD_REQUESTED);
    invoke("HDMI_ARC0", true, false);

    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, true, arc, false,
        Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UNKNOWN);
    ON_CALL(*p_dsAudioHalMock, dsGetStereoMode(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke(
            [](intptr_t, dsAudioStereoMode_t* mode) {
                *mode = dsAUDIO_STEREO_STEREO;
                return dsERR_NONE;
            }));
    invoke("HDMI_ARC0", true, false);

    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, false, earc, true,
        Plugin::DisplaySettings::AUDIO_DEVICE_SAD_CLEARED);
    invoke("HDMI_ARC0", false, false);
    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, true, arc, true,
        Plugin::DisplaySettings::AUDIO_DEVICE_SAD_CLEARED);
    invoke("HDMI_ARC0", false, false);
    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, true, 0, false,
        Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UNKNOWN);
    invoke("HDMI_ARC0", false, false);

    ON_CALL(*p_dsAudioHalMock, dsIsAudioMute(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke([](intptr_t, bool* muted) {
            *muted = true;
            return dsERR_NONE;
        }));
    ON_CALL(*p_dsAudioHalMock, dsSetAudioMute(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    invoke("HDMI0", true, true);

    ON_CALL(*p_dsAudioHalMock, dsIsAudioMute(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    invoke("HDMI0", true, true);

    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, true, earc, false,
        Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UNKNOWN);
    ON_CALL(*p_dsAudioHalMock, dsAudioEnableARC(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    invoke("HDMI_ARC0", true, false);

    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, true, arc, false,
        Plugin::DisplaySettings::AUDIO_DEVICE_SAD_RECEIVED);
    ON_CALL(*p_dsAudioHalMock, dsGetStereoMode(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    ON_CALL(*p_dsAudioHalMock, dsGetStereoAuto(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    ON_CALL(*p_dsAudioHalMock, dsAudioSetSAD(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    ON_CALL(*p_dsAudioHalMock, dsSetStereoAuto(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    ON_CALL(*p_dsAudioHalMock, dsSetStereoMode(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    invoke("HDMI_ARC0", true, false);

    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, true, arc, false,
        Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UPDATED);
    invoke("HDMI_ARC0", true, false);
}

TEST_F(DisplaySettingsL2Test, ExercisesArcSadAndTimerStateMatrix)
{
    Plugin::DisplaySettings* displaySettings =
        Plugin::DisplaySettings::_instance;
    ASSERT_NE(displaySettings, nullptr);
    const int arc =
        static_cast<int>(
            Exchange::IDeviceSettingsAudio::AudioARCType::AUDIO_ARCTYPE_ARC);

    JsonObject missingSad;
    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, true, 0, false,
        Plugin::DisplaySettings::AUDIO_DEVICE_SAD_REQUESTED);
    DisplaySettingsL2TestAccess::ProcessShortAudioDescriptor(
        *displaySettings, missingSad);

    JsonArray descriptors;
    descriptors.Add(0x107);
    descriptors.Add(0x30A);
    JsonObject sad;
    sad["shortAudioDescriptor"] = descriptors;

    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, true, 0, false,
        Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UNKNOWN);
    DisplaySettingsL2TestAccess::ProcessShortAudioDescriptor(
        *displaySettings, sad);

    DisplaySettingsL2TestAccess::SetArcRoutingState(
        *displaySettings, Plugin::DisplaySettings::ARC_STATE_ARC_INITIATED);
    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, true, 0, false,
        Plugin::DisplaySettings::AUDIO_DEVICE_SAD_REQUESTED);
    DisplaySettingsL2TestAccess::StartSadDetectionTimer(*displaySettings);
    DisplaySettingsL2TestAccess::ProcessShortAudioDescriptor(
        *displaySettings, sad);

    ON_CALL(*p_dsAudioHalMock, dsGetStereoAuto(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke([](intptr_t, int* autoMode) {
            *autoMode = 1;
            return dsERR_NONE;
        }));
    DisplaySettingsL2TestAccess::SetArcRoutingState(
        *displaySettings, Plugin::DisplaySettings::ARC_STATE_ARC_INITIATED);
    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, true, 0, true,
        Plugin::DisplaySettings::AUDIO_DEVICE_SAD_REQUESTED);
    DisplaySettingsL2TestAccess::ProcessShortAudioDescriptor(
        *displaySettings, sad);

    DisplaySettingsL2TestAccess::SetArcRoutingState(
        *displaySettings, Plugin::DisplaySettings::ARC_STATE_ARC_TERMINATED);
    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, true, 0, false,
        Plugin::DisplaySettings::AUDIO_DEVICE_SAD_REQUESTED);
    DisplaySettingsL2TestAccess::ProcessShortAudioDescriptor(
        *displaySettings, sad);

    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, true, 0, false,
        Plugin::DisplaySettings::AUDIO_DEVICE_SAD_RECEIVED);
    DisplaySettingsL2TestAccess::CheckSadUpdate(*displaySettings);

    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, true, 0, false,
        Plugin::DisplaySettings::AUDIO_DEVICE_SAD_REQUESTED, false);
    DisplaySettingsL2TestAccess::CheckSadUpdate(*displaySettings);
    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, true, 0, false,
        Plugin::DisplaySettings::AUDIO_DEVICE_SAD_REQUESTED, true);
    DisplaySettingsL2TestAccess::CheckSadUpdate(*displaySettings);
    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, false, 0, true,
        Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UPDATED);
    DisplaySettingsL2TestAccess::CheckSadUpdate(*displaySettings);

    JsonObject power;
    for (const char* powerState : {"0", "1", "2", "invalid"}) {
        power["powerStatus"] = powerState;
        DisplaySettingsL2TestAccess::ProcessPowerStatus(
            *displaySettings, power);
    }

    ON_CALL(*p_dsAudioHalMock, dsGetSupportedARCTypes(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke([](intptr_t, int* types) {
            *types = 0;
            return dsERR_NONE;
        }));
    DisplaySettingsL2TestAccess::SetCecEnabled(*displaySettings, true);
    DisplaySettingsL2TestAccess::SetArcRoutingState(
        *displaySettings, Plugin::DisplaySettings::ARC_STATE_ARC_TERMINATED);
    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, false, 0, false,
        Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UNKNOWN);
    for (int retry = 0; retry < 4; ++retry) {
        DisplaySettingsL2TestAccess::CheckArcDeviceConnected(
            *displaySettings);
    }

    ON_CALL(*p_dsAudioHalMock, dsGetSupportedARCTypes(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke([](intptr_t, int* types) {
            *types = 2;
            return dsERR_NONE;
        }));
    DisplaySettingsL2TestAccess::SetArcRoutingState(
        *displaySettings, Plugin::DisplaySettings::ARC_STATE_ARC_TERMINATED);
    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, false, 0, false,
        Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UNKNOWN);
    DisplaySettingsL2TestAccess::CheckArcDeviceConnected(*displaySettings);

    ON_CALL(*p_dsAudioHalMock, dsGetStereoAuto(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    ON_CALL(*p_dsAudioHalMock, dsGetStereoMode(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    ON_CALL(*p_dsAudioHalMock, dsSetStereoMode(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    ON_CALL(*p_dsAudioHalMock, dsAudioSetSAD(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    ON_CALL(*p_dsAudioHalMock, dsAudioEnableARC(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    DisplaySettingsL2TestAccess::SetArcRoutingState(
        *displaySettings, Plugin::DisplaySettings::ARC_STATE_ARC_INITIATED);
    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, true, arc, false,
        Plugin::DisplaySettings::AUDIO_DEVICE_SAD_REQUESTED);
    DisplaySettingsL2TestAccess::StartSadDetectionTimer(*displaySettings);
    DisplaySettingsL2TestAccess::ProcessShortAudioDescriptor(
        *displaySettings, sad);
}

TEST_F(DisplaySettingsL2Test, CoversPriorityAtmosTvResolutionAndFormatBranches)
{
    Plugin::DisplaySettings* displaySettings =
        Plugin::DisplaySettings::_instance;
    ASSERT_NE(displaySettings, nullptr);

    const auto invokeAtmos = [this](const char* method,
                                    JsonObject& parameters,
                                    JsonObject& result) {
        EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
            kDisplaySettingsCallsign, method, parameters, result));
    };

    JsonObject atmosPort;
    atmosPort["audioPort"] = "HDMI0";
    JsonObject atmosMode;
    atmosMode["enable"] = true;

    ON_CALL(*p_dsAudioHalMock,
            dsGetSinkDeviceAtmosCapability(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke(
            [](intptr_t, dsATMOSCapability_t* capability) {
                *capability = dsAUDIO_ATMOS_ATMOSMETADATA;
                return dsERR_NONE;
            }));
    ON_CALL(*p_dsAudioHalMock,
            dsSetAudioAtmosOutputMode(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_NONE));
    JsonObject result;
    invokeAtmos("getSinkAtmosCapability", atmosPort, result);
    invokeAtmos("setAudioAtmosOutputMode", atmosMode, result);

    ON_CALL(*p_dsVideoPortHalMock, dsIsDisplayConnected(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke([](intptr_t, bool* connected) {
            *connected = false;
            return dsERR_NONE;
        }));
    JsonObject disabledAtmos;
    disabledAtmos["enable"] = false;
    invokeAtmos("getSinkAtmosCapability", atmosPort, result);
    invokeAtmos("setAudioAtmosOutputMode", disabledAtmos, result);

    ON_CALL(*p_dsAudioHalMock,
            dsGetSinkDeviceAtmosCapability(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    ON_CALL(*p_dsAudioHalMock,
            dsSetAudioAtmosOutputMode(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    ON_CALL(*p_dsVideoPortHalMock, dsIsDisplayConnected(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke([](intptr_t, bool* connected) {
            *connected = true;
            return dsERR_NONE;
        }));
    invokeAtmos("getSinkAtmosCapability", atmosPort, result);
    invokeAtmos("setAudioAtmosOutputMode", atmosMode, result);

    JsonObject unknownAtmos;
    unknownAtmos["audioPort"] = "UNKNOWN";
    JsonObject omittedAtmos;
    invokeAtmos("getSinkAtmosCapability", unknownAtmos, result);
    invokeAtmos("getSinkAtmosCapability", omittedAtmos, result);

    const std::vector<Exchange::IDeviceSettingsAudio::AudioFormat> formats = {
        Exchange::IDeviceSettingsAudio::AudioFormat::AUDIO_FORMAT_NONE,
        Exchange::IDeviceSettingsAudio::AudioFormat::AUDIO_FORMAT_PCM,
        Exchange::IDeviceSettingsAudio::AudioFormat::AUDIO_FORMAT_AAC,
        Exchange::IDeviceSettingsAudio::AudioFormat::AUDIO_FORMAT_VORBIS,
        Exchange::IDeviceSettingsAudio::AudioFormat::AUDIO_FORMAT_WMA,
        Exchange::IDeviceSettingsAudio::AudioFormat::AUDIO_FORMAT_UNKNOWN,
        Exchange::IDeviceSettingsAudio::AudioFormat::AUDIO_FORMAT_DOLBY_AC3,
        Exchange::IDeviceSettingsAudio::AudioFormat::AUDIO_FORMAT_DOLBY_EAC3,
        Exchange::IDeviceSettingsAudio::AudioFormat::AUDIO_FORMAT_DOLBY_AC4,
        Exchange::IDeviceSettingsAudio::AudioFormat::AUDIO_FORMAT_DOLBY_MAT,
        Exchange::IDeviceSettingsAudio::AudioFormat::AUDIO_FORMAT_DOLBY_TRUEHD,
        Exchange::IDeviceSettingsAudio::AudioFormat::AUDIO_FORMAT_DOLBY_EAC3_ATMOS,
        Exchange::IDeviceSettingsAudio::AudioFormat::AUDIO_FORMAT_DOLBY_TRUEHD_ATMOS,
        Exchange::IDeviceSettingsAudio::AudioFormat::AUDIO_FORMAT_DOLBY_MAT_ATMOS,
        Exchange::IDeviceSettingsAudio::AudioFormat::AUDIO_FORMAT_DOLBY_AC4_ATMOS,
        static_cast<Exchange::IDeviceSettingsAudio::AudioFormat>(99)
    };
    for (const auto format : formats) {
        JsonObject formatResponse;
        DisplaySettingsL2TestAccess::AudioFormatToString(
            *displaySettings, static_cast<uint32_t>(format), formatResponse);
        EXPECT_TRUE(formatResponse.HasLabel("currentAudioFormat"));
    }

    for (unsigned bit = 0; bit < 22; ++bit) {
        const int mask = static_cast<int>(
            bit == 21 ? 0x7FFFFFFF : (1u << bit));
        ON_CALL(*p_dsVideoPortHalMock,
                dsSupportedTvResolutions(::testing::_, ::testing::_))
            .WillByDefault(::testing::Invoke(
                [mask](intptr_t, int* resolutions) {
                    *resolutions = mask;
                    return dsERR_NONE;
                }));
        JsonObject parameters;
        parameters["videoDisplay"] = "HDMI0";
        invokeAtmos("getSupportedTvResolutions", parameters, result);
        EXPECT_TRUE(result.HasLabel("supportedTvResolutions"));
    }
    ON_CALL(*p_dsVideoPortHalMock,
            dsSupportedTvResolutions(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    JsonObject failedResolution;
    failedResolution["videoDisplay"] = "HDMI0";
    invokeAtmos("getSupportedTvResolutions", failedResolution, result);
}

TEST_F(DisplaySettingsL2Test, CoversInitAndMissingProviderPriorityBranches)
{
    Plugin::DisplaySettings* displaySettings =
        Plugin::DisplaySettings::_instance;
    ASSERT_NE(displaySettings, nullptr);

    DisplaySettingsL2TestAccess::InitAudioPorts(*displaySettings);

    DeactivateAndWait("org.rdk.DeviceSettings");
    DisplaySettingsL2TestAccess::InitAudioPorts(*displaySettings);

    JsonObject sound;
    sound["audioPort"] = "HDMI0";
    JsonObject soundResult;
    EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
        kDisplaySettingsCallsign, "getSoundMode", sound, soundResult));
    JsonObject setSound;
    setSound["audioPort"] = "HDMI0";
    setSound["soundMode"] = "auto";
    EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
        kDisplaySettingsCallsign, "setSoundMode", setSound, soundResult));

    JsonObject atmos;
    atmos["enable"] = true;
    EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
        kDisplaySettingsCallsign, "setAudioAtmosOutputMode",
        atmos, soundResult));
    JsonObject atmosQuery;
    EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
        kDisplaySettingsCallsign, "getSinkAtmosCapability",
        atmosQuery, soundResult));

    ActivateAndWait("org.rdk.DeviceSettings");
}

TEST_F(DisplaySettingsL2Test, CoversTvProfileArcAndAudioBranches)
{
    Plugin::DisplaySettings* displaySettings =
        Plugin::DisplaySettings::_instance;
    ASSERT_NE(displaySettings, nullptr);
    if (!DisplaySettingsL2TestAccess::HasAudioPort(
            *displaySettings, "HDMI_ARC0")) {
        GTEST_SKIP() << "TV DeviceSettings profile not active";
    }
    ASSERT_EQ(Core::ERROR_NONE, DisplaySettingsL2TestAccess::SetPowerState(
        *displaySettings, Exchange::IPowerManager::POWER_STATE_ON));
    WaitForEventDispatch();

    ON_CALL(*p_dsAudioHalMock, dsAudioOutIsConnected(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke([](intptr_t, bool* connected) {
            *connected = true;
            return dsERR_NONE;
        }));
    ON_CALL(*p_dsAudioHalMock, dsGetStereoAuto(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke([](intptr_t, int* automatic) {
            *automatic = 1;
            return dsERR_NONE;
        }));
    ON_CALL(*p_dsAudioHalMock, dsGetStereoMode(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke(
            [](intptr_t, dsAudioStereoMode_t* mode) {
                *mode = dsAUDIO_STEREO_PASSTHRU;
                return dsERR_NONE;
            }));
    ON_CALL(*p_dsAudioHalMock, dsSetStereoAuto(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_NONE));
    ON_CALL(*p_dsAudioHalMock, dsSetStereoMode(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_NONE));
    ON_CALL(*p_dsAudioHalMock, dsAudioEnableARC(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_NONE));
    ON_CALL(*p_dsAudioHalMock, dsAudioSetSAD(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_NONE));

    const auto invoke = [this](const char* method, JsonObject& parameters) {
        JsonObject result;
        EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
            kDisplaySettingsCallsign, method, parameters, result));
        EXPECT_TRUE(result.HasLabel("success"));
    };

    const int arc =
        static_cast<int>(
            Exchange::IDeviceSettingsAudio::AudioARCType::AUDIO_ARCTYPE_ARC);
    const int earc =
        static_cast<int>(
            Exchange::IDeviceSettingsAudio::AudioARCType::AUDIO_ARCTYPE_EARC);

    for (const char* mode : {"stereo", "surround", "passthru", "auto"}) {
        DisplaySettingsL2TestAccess::SetArcState(
            *displaySettings, true, arc, false,
            Plugin::DisplaySettings::AUDIO_DEVICE_SAD_CLEARED);
        JsonObject parameters;
        parameters["audioPort"] = "HDMI_ARC0";
        parameters["soundMode"] = mode;
        parameters["persist"] = true;
        invoke("setSoundMode", parameters);
    }

    const std::vector<int> types = {0, arc, earc};
    const std::vector<int> sadStates = {
        Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UNKNOWN,
        Plugin::DisplaySettings::AUDIO_DEVICE_SAD_REQUESTED,
        Plugin::DisplaySettings::AUDIO_DEVICE_SAD_RECEIVED,
        Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UPDATED,
        Plugin::DisplaySettings::AUDIO_DEVICE_SAD_CLEARED
    };
    for (const int type : types) {
        for (const int sadState : sadStates) {
            for (const bool connected : {false, true}) {
                for (const bool audioEnabled : {false, true}) {
                    for (const bool enable : {false, true}) {
                        DisplaySettingsL2TestAccess::SetArcState(
                            *displaySettings, connected, type,
                            audioEnabled, sadState);
                        JsonObject request;
                        request["audioPort"] = "HDMI_ARC0";
                        request["enable"] = enable;
                        invoke("setEnableAudioPort", request);
                    }
                }
            }
        }
    }

    for (const bool audioEnabled : {false, true}) {
        DisplaySettingsL2TestAccess::SetArcRoutingState(
            *displaySettings,
            Plugin::DisplaySettings::ARC_STATE_ARC_INITIATED);
        DisplaySettingsL2TestAccess::SetArcState(
            *displaySettings, true, arc, audioEnabled,
            Plugin::DisplaySettings::AUDIO_DEVICE_SAD_REQUESTED);
        DisplaySettingsL2TestAccess::StartSadDetectionTimer(
            *displaySettings);

        JsonArray descriptors;
        descriptors.Add(0x107);
        descriptors.Add(0x30A);
        JsonObject sad;
        sad["shortAudioDescriptor"] = descriptors;
        DisplaySettingsL2TestAccess::ProcessShortAudioDescriptor(
            *displaySettings, sad);

        DisplaySettingsL2TestAccess::SetArcState(
            *displaySettings, true, arc, audioEnabled,
            Plugin::DisplaySettings::AUDIO_DEVICE_SAD_REQUESTED, true);
        DisplaySettingsL2TestAccess::CheckSadUpdate(*displaySettings);
        DisplaySettingsL2TestAccess::SetArcState(
            *displaySettings, true, arc, audioEnabled,
            Plugin::DisplaySettings::AUDIO_DEVICE_SAD_REQUESTED, false);
        DisplaySettingsL2TestAccess::CheckSadUpdate(*displaySettings);
    }

    ON_CALL(*p_dsAudioHalMock, dsGetSupportedARCTypes(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke([](intptr_t, int* types) {
            *types = 3;
            return dsERR_NONE;
        }));
    for (const char* power : {"0", "1", "2", "invalid"}) {
        JsonObject status;
        status["powerStatus"] = power;
        DisplaySettingsL2TestAccess::ProcessPowerStatus(
            *displaySettings, status);
    }

    DisplaySettingsL2TestAccess::SetCecEnabled(*displaySettings, true);
    for (const int routingState : {
             Plugin::DisplaySettings::ARC_STATE_ARC_TERMINATED,
             Plugin::DisplaySettings::ARC_STATE_ARC_INITIATED}) {
        DisplaySettingsL2TestAccess::SetArcRoutingState(
            *displaySettings, routingState);
        DisplaySettingsL2TestAccess::SetArcState(
            *displaySettings, false, 0, false,
            Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UNKNOWN);
        for (int retry = 0; retry < 4; ++retry) {
            DisplaySettingsL2TestAccess::CheckArcDeviceConnected(
                *displaySettings);
        }
    }

    DisplaySettingsL2TestAccess::SetSystemAudioMode(
        *displaySettings, "On");
    DisplaySettingsL2TestAccess::SetSystemAudioMode(
        *displaySettings, "Off");
    DisplaySettingsL2TestAccess::SetSystemAudioMode(
        *displaySettings, "Invalid");
    DisplaySettingsL2TestAccess::AudioDeviceConnected(
        *displaySettings, true);
    DisplaySettingsL2TestAccess::AudioDeviceConnected(
        *displaySettings, false);

    DisplaySettingsL2TestAccess::InitAudioPorts(*displaySettings);

    for (const char* port : {
             "HDMI_ARC0", "SPDIF0", "SPEAKER0", "HEADPHONE0"}) {
        if (!DisplaySettingsL2TestAccess::HasAudioPort(
                *displaySettings, port)) {
            continue;
        }
        JsonObject getSound;
        getSound["audioPort"] = port;
        invoke("getSoundMode", getSound);

        JsonObject delay;
        delay["audioPort"] = port;
        delay["audioDelay"] = "10";
        invoke("setAudioDelay", delay);
    }

    ON_CALL(*p_dsAudioHalMock, dsAudioEnableARC(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    ON_CALL(*p_dsAudioHalMock, dsAudioSetSAD(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    ON_CALL(*p_dsAudioHalMock, dsGetStereoAuto(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    ON_CALL(*p_dsAudioHalMock, dsGetStereoMode(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    ON_CALL(*p_dsAudioHalMock, dsSetStereoAuto(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    ON_CALL(*p_dsAudioHalMock, dsSetStereoMode(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    for (const int sadState : {
             Plugin::DisplaySettings::AUDIO_DEVICE_SAD_RECEIVED,
             Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UPDATED}) {
        DisplaySettingsL2TestAccess::SetArcState(
            *displaySettings, true, arc, false, sadState);
        JsonObject enable;
        enable["audioPort"] = "HDMI_ARC0";
        enable["enable"] = true;
        invoke("setEnableAudioPort", enable);
    }

    JsonObject atmos;
    atmos["audioPort"] = "HDMI_ARC0";
    invoke("getSinkAtmosCapability", atmos);
    JsonObject atmosMode;
    atmosMode["enable"] = true;
    invoke("setAudioAtmosOutputMode", atmosMode);

    ON_CALL(*p_dsVideoDeviceHalMock,
            dsGetVideoCodecInfo(::testing::_, ::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    for (const char* codec : {
             "MPEGH-Part2", "HEVC", "MPEG4-Part10", "H264", "MPEG2"}) {
        JsonObject parameters;
        parameters["codec"] = codec;
        invoke("getVideoCodecInfo", parameters);
    }

    ON_CALL(*p_dsDisplayHalMock,
            dsGetDisplayAspectRatio(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    JsonObject displayAspect;
    displayAspect["videoDisplay"] = "Internal0";
    invoke("getDisplayAspectRatio", displayAspect);
}

TEST_F(DisplaySettingsL2Test, CoversTvLifecycleAndFailureRemainders)
{
    Plugin::DisplaySettings* displaySettings =
        Plugin::DisplaySettings::_instance;
    ASSERT_NE(displaySettings, nullptr);
    if (!DisplaySettingsL2TestAccess::HasAudioPort(
            *displaySettings, "HDMI_ARC0")) {
        GTEST_SKIP() << "TV DeviceSettings profile not active";
    }
    ASSERT_EQ(Core::ERROR_NONE, DisplaySettingsL2TestAccess::SetPowerState(
        *displaySettings, Exchange::IPowerManager::POWER_STATE_ON));
    WaitForEventDispatch();

    const int arc =
        static_cast<int>(
            Exchange::IDeviceSettingsAudio::AudioARCType::AUDIO_ARCTYPE_ARC);
    const int earc =
        static_cast<int>(
            Exchange::IDeviceSettingsAudio::AudioARCType::AUDIO_ARCTYPE_EARC);

    ON_CALL(*p_dsAudioHalMock, dsAudioOutIsConnected(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke([](intptr_t, bool* connected) {
            *connected = true;
            return dsERR_NONE;
        }));
    ON_CALL(*p_dsAudioHalMock, dsGetStereoAuto(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke([](intptr_t, int* automatic) {
            *automatic = 1;
            return dsERR_NONE;
        }));
    ON_CALL(*p_dsAudioHalMock, dsGetStereoMode(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke(
            [](intptr_t, dsAudioStereoMode_t* mode) {
                *mode = dsAUDIO_STEREO_PASSTHRU;
                return dsERR_NONE;
            }));
    ON_CALL(*p_dsAudioHalMock, dsGetSupportedARCTypes(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke([](intptr_t, int* types) {
            *types = 3;
            return dsERR_NONE;
        }));

    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, true, arc, true,
        Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UPDATED);
    DisplaySettingsL2TestAccess::SetArcRoutingState(
        *displaySettings, Plugin::DisplaySettings::ARC_STATE_ARC_INITIATED);
    DisplaySettingsL2TestAccess::PowerModeChanged(
        *displaySettings,
        Exchange::IPowerManager::POWER_STATE_ON,
        Exchange::IPowerManager::POWER_STATE_STANDBY);
    DisplaySettingsL2TestAccess::PowerModeChanged(
        *displaySettings,
        Exchange::IPowerManager::POWER_STATE_STANDBY,
        Exchange::IPowerManager::POWER_STATE_ON);
    WaitForEventDispatch();

    for (const bool subscribed : {false, true}) {
        for (const bool detected : {false, true}) {
            DisplaySettingsL2TestAccess::SetCecRuntimeState(
                *displaySettings, subscribed, detected);
            DisplaySettingsL2TestAccess::CheckCec(*displaySettings);
            DisplaySettingsL2TestAccess::InitAudioPorts(*displaySettings);
        }
    }

    JsonObject arcInitiation;
    for (const char* status : {"success", "failed"}) {
        arcInitiation["status"] = status;
        DisplaySettingsL2TestAccess::ProcessArcInitiation(
            *displaySettings, arcInitiation);
    }

    for (const int routingState : {
             Plugin::DisplaySettings::ARC_STATE_ARC_TERMINATED,
             Plugin::DisplaySettings::ARC_STATE_ARC_INITIATED,
             Plugin::DisplaySettings::ARC_STATE_REQUEST_ARC_TERMINATION}) {
        for (const int type : {0, arc, earc}) {
            for (const bool connected : {false, true}) {
                DisplaySettingsL2TestAccess::SetArcRoutingState(
                    *displaySettings, routingState);
                DisplaySettingsL2TestAccess::SetArcState(
                    *displaySettings, connected, type, false,
                    Plugin::DisplaySettings::AUDIO_DEVICE_SAD_REQUESTED);
                DisplaySettingsL2TestAccess::CheckArcDeviceConnected(
                    *displaySettings);
            }
        }
    }

    ON_CALL(*p_dsAudioHalMock, dsGetSupportedARCTypes(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, false, 0, false,
        Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UNKNOWN);
    DisplaySettingsL2TestAccess::CheckArcDeviceConnected(*displaySettings);

    JsonObject power;
    for (const char* value : {"0", "1", "2", "-1", "invalid"}) {
        power["powerStatus"] = value;
        DisplaySettingsL2TestAccess::ProcessPowerStatus(
            *displaySettings, power);
    }

    ON_CALL(*p_dsAudioHalMock, dsGetStereoAuto(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    ON_CALL(*p_dsAudioHalMock, dsGetStereoMode(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    ON_CALL(*p_dsAudioHalMock, dsSetStereoAuto(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    ON_CALL(*p_dsAudioHalMock, dsSetStereoMode(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    for (const char* port : {
             "HDMI_ARC0", "SPDIF0", "SPEAKER0", "HEADPHONE0"}) {
        if (!DisplaySettingsL2TestAccess::HasAudioPort(
                *displaySettings, port)) {
            continue;
        }
        for (const char* mode : {
                 "mono", "stereo", "surround", "passthru", "auto"}) {
            JsonObject parameters;
            parameters["audioPort"] = port;
            parameters["soundMode"] = mode;
            parameters["persist"] = false;
            JsonObject result;
            EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
                kDisplaySettingsCallsign, "setSoundMode",
                parameters, result));
        }
        JsonObject getSound;
        getSound["audioPort"] = port;
        JsonObject result;
        EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
            kDisplaySettingsCallsign, "getSoundMode",
            getSound, result));
    }

    for (const int state : {
             Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UNKNOWN,
             Plugin::DisplaySettings::AUDIO_DEVICE_SAD_REQUESTED,
             Plugin::DisplaySettings::AUDIO_DEVICE_SAD_RECEIVED,
             Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UPDATED,
             Plugin::DisplaySettings::AUDIO_DEVICE_SAD_CLEARED}) {
        DisplaySettingsL2TestAccess::SetArcState(
            *displaySettings, true, arc, false, state);
        DisplaySettingsL2TestAccess::CheckSadUpdate(*displaySettings);
        DisplaySettingsL2TestAccess::SetArcState(
            *displaySettings, false, arc, false, state);
        DisplaySettingsL2TestAccess::CheckSadUpdate(*displaySettings);
    }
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

TEST_F(DisplaySettingsL2Test, TransfersL1HdrAspectAndAtmosEnumMatrices)
{
    Plugin::DisplaySettings* displaySettings =
        Plugin::DisplaySettings::_instance;
    ASSERT_NE(displaySettings, nullptr);

    using HS = Exchange::IDeviceSettingsVideoPort::HDRStandard;
    const std::vector<std::pair<uint32_t, const char*>> formats = {
        {static_cast<uint32_t>(HS::DS_HDRSTANDARD_SDR), "SDR"},
        {static_cast<uint32_t>(HS::DS_HDRSTANDARD_HDR10), "HDR10"},
        {static_cast<uint32_t>(HS::DS_HDRSTANDARD_HDR10PLUS), "HDR10PLUS"},
        {static_cast<uint32_t>(HS::DS_HDRSTANDARD_HLG), "HLG"},
        {static_cast<uint32_t>(HS::DS_HDRSTANDARD_DOLBYVISION), "DV"},
        {static_cast<uint32_t>(HS::DS_HDRSTANDARD_TECHNICOLORPRIME),
         "TechnicolorPrime"},
        {0xFFFFFFFFu, "NONE"}
    };
    for (const auto& format : formats) {
        EXPECT_STREQ(
            format.second,
            DisplaySettingsL2TestAccess::VideoFormatToString(
                *displaySettings, format.first));
        EXPECT_EQ(
            format.first == 0xFFFFFFFFu
                ? static_cast<uint32_t>(HS::DS_HDRSTANDARD_NONE)
                : format.first,
            DisplaySettingsL2TestAccess::VideoFormatFromString(
                *displaySettings, format.second));
    }
    EXPECT_EQ(
        static_cast<uint32_t>(HS::DS_HDRSTANDARD_NONE),
        DisplaySettingsL2TestAccess::VideoFormatFromString(
            *displaySettings, "invalid"));

    for (const int ratio : {0, 1, 99}) {
        ON_CALL(*p_dsDisplayHalMock,
                dsGetDisplayAspectRatio(::testing::_, ::testing::_))
            .WillByDefault(::testing::Invoke(
                [ratio](intptr_t, auto* value) {
                    using Value = typename std::decay<decltype(*value)>::type;
                    *value = static_cast<Value>(ratio);
                    return dsERR_NONE;
                }));
        JsonObject parameters;
        parameters["videoDisplay"] = "HDMI0";
        JsonObject result;
        EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
            kDisplaySettingsCallsign, "getDisplayAspectRatio",
            parameters, result));
        ASSERT_TRUE(result.HasLabel("success"));
    }

    ASSERT_NE(m_atmosCapabilityCB, nullptr);
    for (const dsATMOSCapability_t capability : {
             dsAUDIO_ATMOS_NOTSUPPORTED,
             dsAUDIO_ATMOS_ATMOSMETADATA}) {
        m_atmosCapabilityCB(capability, true);
        m_atmosCapabilityCB(capability, false);
    }
    WaitForEventDispatch();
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

    for (const char* port : {"HDMI0", "HDMI0", "HDMI_ARC0"}) {
        JsonObject audioPort;
        audioPort["audioPort"] = port;
        invoke("getSupportedAudioModes", audioPort);
        invoke("getSettopAudioCapabilities", audioPort);
        invoke("getSettopMS12Capabilities", audioPort);
        invoke("getAudioFormat", audioPort);
    }

    for (const char* display : {"HDMI0", "HDMI0"}) {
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

TEST_F(DisplaySettingsL2Test, ExpandsHotPlugConnectedAndSadStateTransitions)
{
    Plugin::DisplaySettings* displaySettings =
        Plugin::DisplaySettings::_instance;
    ASSERT_NE(displaySettings, nullptr);

    for (const int portType : {
             static_cast<int>(
                 Exchange::IDeviceSettingsAudio::AudioPortType::AUDIO_PORT_TYPE_HDMI),
             static_cast<int>(
                 Exchange::IDeviceSettingsAudio::AudioPortType::AUDIO_PORT_TYPE_HDMIARC),
             static_cast<int>(
                 Exchange::IDeviceSettingsAudio::AudioPortType::AUDIO_PORT_TYPE_SPDIF),
             static_cast<int>(
                 Exchange::IDeviceSettingsAudio::AudioPortType::AUDIO_PORT_TYPE_HEADPHONE),
             99}) {
        for (const bool connected : {false, true}) {
            DisplaySettingsL2TestAccess::AudioOutHotPlug(
                *displaySettings, portType, connected);
        }
    }
    for (const int port : {-1, 0, 1, 8}) {
        for (const bool connected : {false, true}) {
            DisplaySettingsL2TestAccess::HdmiHotPlug(
                *displaySettings, port, connected);
        }
    }

    ON_CALL(*p_dsAudioHalMock, dsAudioOutIsConnected(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke(
            [](intptr_t, bool* connected) {
                *connected = false;
                return dsERR_NONE;
            }));
    for (const bool internalConnected : {false, true}) {
        DisplaySettingsL2TestAccess::SetArcState(
            *displaySettings, internalConnected,
            static_cast<int>(
                Exchange::IDeviceSettingsAudio::AudioARCType::AUDIO_ARCTYPE_ARC),
            false, Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UNKNOWN);
        JsonObject parameters;
        JsonObject result;
        EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
            kDisplaySettingsCallsign, "getConnectedAudioPorts",
            parameters, result));
        EXPECT_TRUE(result.HasLabel("connectedAudioPorts"));
    }

    JsonObject empty;
    JsonArray emptyDescriptors;
    empty["shortAudioDescriptor"] = emptyDescriptors;
    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, true,
        static_cast<int>(
            Exchange::IDeviceSettingsAudio::AudioARCType::AUDIO_ARCTYPE_ARC),
        false, Plugin::DisplaySettings::AUDIO_DEVICE_SAD_REQUESTED);
    DisplaySettingsL2TestAccess::ProcessShortAudioDescriptor(
        *displaySettings, empty);

    JsonArray descriptors;
    descriptors.Add(0x107);
    descriptors.Add(0x106);
    JsonObject sad;
    sad["shortAudioDescriptor"] = descriptors;
    for (const int routingState : {
             Plugin::DisplaySettings::ARC_STATE_ARC_INITIATED,
             Plugin::DisplaySettings::ARC_STATE_ARC_TERMINATED}) {
        for (const bool routed : {false, true}) {
            DisplaySettingsL2TestAccess::SetArcRoutingState(
                *displaySettings, routingState);
            DisplaySettingsL2TestAccess::SetArcState(
                *displaySettings, true,
                static_cast<int>(
                    Exchange::IDeviceSettingsAudio::AudioARCType::AUDIO_ARCTYPE_ARC),
                routed,
                Plugin::DisplaySettings::AUDIO_DEVICE_SAD_REQUESTED);
            DisplaySettingsL2TestAccess::StartSadDetectionTimer(
                *displaySettings);
            DisplaySettingsL2TestAccess::ProcessShortAudioDescriptor(
                *displaySettings, sad);
        }
    }

    DisplaySettingsL2TestAccess::InitAudioPorts(*displaySettings);
    DisplaySettingsL2TestAccess::InitAudioPorts(*displaySettings);
    WaitForEventDispatch();
}

TEST_F(DisplaySettingsL2Test, CoversInitArcAndEveryZoomSwitchBranch)
{
    Plugin::DisplaySettings* displaySettings =
        Plugin::DisplaySettings::_instance;
    ASSERT_NE(displaySettings, nullptr);
    ActivateAndWait("org.rdk.HdmiCecSink");

    JsonObject configure;
    configure["success"] = true;
    configure["enabled"] = true;
    configure["connected"] = true;
    JsonObject configureResult;
    ASSERT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
        "org.rdk.HdmiCecSink.1", "setTestResult",
        configure, configureResult));

    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, true,
        static_cast<int>(
            Exchange::IDeviceSettingsAudio::AudioARCType::AUDIO_ARCTYPE_ARC),
        false, Plugin::DisplaySettings::AUDIO_DEVICE_SAD_CLEARED);
    DisplaySettingsL2TestAccess::SetCecRuntimeState(
        *displaySettings, false, true);
    DisplaySettingsL2TestAccess::InitAudioPorts(*displaySettings);
    DisplaySettingsL2TestAccess::AudioPortStateChanged(
        *displaySettings,
        static_cast<uint32_t>(
            Exchange::IDeviceSettingsAudio::
                AUDIO_PORT_STATE_INITIALIZED));
    WaitForEventDispatch();

    ON_CALL(*p_dsAudioHalMock,
            dsAudioOutIsConnected(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke(
            [](intptr_t, bool* connected) {
                *connected = false;
                return dsERR_NONE;
            }));
    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, true,
        static_cast<int>(
            Exchange::IDeviceSettingsAudio::AudioARCType::AUDIO_ARCTYPE_ARC),
        false, Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UPDATED);
    JsonObject ports;
    JsonObject portResult;
    EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
        kDisplaySettingsCallsign, "getConnectedAudioPorts",
        ports, portResult));

    const std::vector<dsVideoZoom_t> zooms = {
        static_cast<dsVideoZoom_t>(0),
        static_cast<dsVideoZoom_t>(1),
        static_cast<dsVideoZoom_t>(2),
        static_cast<dsVideoZoom_t>(3),
        static_cast<dsVideoZoom_t>(4),
        static_cast<dsVideoZoom_t>(5),
        static_cast<dsVideoZoom_t>(8),
        static_cast<dsVideoZoom_t>(9),
        static_cast<dsVideoZoom_t>(10),
        static_cast<dsVideoZoom_t>(11),
        static_cast<dsVideoZoom_t>(99)
    };
    for (const auto zoom : zooms) {
        ON_CALL(*p_dsVideoDeviceHalMock,
                dsGetDFC(::testing::_, ::testing::_))
            .WillByDefault(::testing::Invoke(
                [zoom](intptr_t, dsVideoZoom_t* value) {
                    *value = zoom;
                    return dsERR_NONE;
                }));
        JsonObject parameters;
        JsonObject result;
        EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
            kDisplaySettingsCallsign, "getZoomSetting",
            parameters, result));
    }
    ON_CALL(*p_dsVideoDeviceHalMock,
            dsGetDFC(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    JsonObject zoomFailure;
    JsonObject zoomResult;
    EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
        kDisplaySettingsCallsign, "getZoomSetting",
        zoomFailure, zoomResult));
}

TEST_F(DisplaySettingsL2Test, CoversReachableZoomMappingsThroughDeviceSettings)
{
    const std::vector<const char*> zoomCases = {
        "NONE",
        "FULL",
        "16_9_ZOOM",
    };

    for (const char* zoom : zoomCases) {
        SCOPED_TRACE(zoom);
        JsonObject setParameters;
        setParameters["zoomSetting"] = zoom;
        JsonObject setResult;
        EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
            kDisplaySettingsCallsign, "setZoomSetting",
            setParameters, setResult));
        ASSERT_TRUE(setResult.HasLabel("success"));
        EXPECT_TRUE(setResult["success"].Boolean());

        JsonObject getParameters;
        JsonObject getResult;
        EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
            kDisplaySettingsCallsign, "getZoomSetting",
            getParameters, getResult));
        ASSERT_TRUE(getResult.HasLabel("success"));
        EXPECT_TRUE(getResult["success"].Boolean());
        ASSERT_TRUE(getResult.HasLabel("zoomSetting"));
        EXPECT_EQ(std::string(zoom), getResult["zoomSetting"].String());
    }
}

TEST_F(DisplaySettingsL2Test, RejectsUnknownAudioHandlesAcrossGetterEndpoints)
{
    const std::vector<const char*> methods = {
        "getVolumeLeveller",
        "getSurroundVirtualizer",
        "getMS12AudioCompression",
        "getDolbyVolumeMode",
        "getDialogEnhancement",
        "getIntelligentEqualizerMode",
        "getGraphicEqualizerMode",
        "getAssociatedAudioMixing",
        "getFaderControl",
        "getPrimaryLanguage",
        "getSecondaryLanguage",
        "getAudioEncoding",
    };

    for (const char* method : methods) {
        SCOPED_TRACE(method);
        JsonObject parameters;
        parameters["audioPort"] = "UNKNOWN_AUDIO_PORT";
        JsonObject result;
        EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
            kDisplaySettingsCallsign, method, parameters, result));
        ASSERT_TRUE(result.HasLabel("success"));
        EXPECT_FALSE(result["success"].Boolean()) << method;
    }
}

TEST_F(DisplaySettingsL2Test, CoversAudioSetterParseFailures)
{
    const std::vector<std::pair<const char*, const char*>> invalidCalls = {
        {"setGain", "not-a-number"},
        {"setIntelligentEqualizerMode", "invalid-mode"},
        {"setGraphicEqualizerMode", "invalid-mode"},
    };

    for (const auto& call : invalidCalls) {
        SCOPED_TRACE(call.first);
        JsonObject parameters;
        parameters["audioPort"] = "HDMI0";
        if (std::string(call.first) == "setGain") {
            parameters["gain"] = call.second;
        } else if (std::string(call.first)
                   == "setIntelligentEqualizerMode") {
            parameters["intelligentEqualizerMode"] = call.second;
        } else {
            parameters["graphicEqualizerMode"] = call.second;
        }
        JsonObject result;
        EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
            kDisplaySettingsCallsign, call.first, parameters, result));
        ASSERT_TRUE(result.HasLabel("success"));
    }

}

TEST_F(DisplaySettingsL2Test, CoversDisplayAspectRatioMappingsAndFailures)
{
    const std::vector<std::pair<int, const char*>> ratioCases = {
        {0, "4x3"},
        {1, "16x9"},
        {99, "Unknown"},
    };

    for (const auto& ratioCase : ratioCases) {
        SCOPED_TRACE(ratioCase.second);
        ON_CALL(*p_dsDisplayHalMock,
                dsGetDisplayAspectRatio(::testing::_, ::testing::_))
            .WillByDefault(::testing::Invoke(
                [ratioCase](intptr_t, auto* value) {
                    using Value =
                        typename std::decay<decltype(*value)>::type;
                    *value = static_cast<Value>(ratioCase.first);
                    return dsERR_NONE;
                }));
        JsonObject parameters;
        parameters["videoDisplay"] = "HDMI0";
        JsonObject result;
        EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
            kDisplaySettingsCallsign, "getDisplayAspectRatio",
            parameters, result));
        ASSERT_TRUE(result.HasLabel("success"));
        if (result["success"].Boolean()) {
            EXPECT_FALSE(result["aspectRatio"].String().empty());
            EXPECT_TRUE(result.HasLabel("aspectRatioValue"));
        }
    }

    ON_CALL(*p_dsDisplayHalMock,
            dsGetDisplayAspectRatio(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    JsonObject failureParameters;
    failureParameters["videoDisplay"] = "HDMI0";
    JsonObject failureResult;
    EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
        kDisplaySettingsCallsign, "getDisplayAspectRatio",
        failureParameters, failureResult));
    ASSERT_TRUE(failureResult.HasLabel("success"));

    ON_CALL(*p_dsVideoPortHalMock,
            dsIsDisplayConnected(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke(
            [](intptr_t, bool* connected) {
                *connected = false;
                return dsERR_NONE;
            }));
    JsonObject disconnectedResult;
    EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
        kDisplaySettingsCallsign, "getDisplayAspectRatio",
        failureParameters, disconnectedResult));
    ASSERT_TRUE(disconnectedResult.HasLabel("success"));
}

TEST_F(DisplaySettingsL2Test, CoversCodecProfileMappingsAndHalFailure)
{
    const std::vector<std::pair<int, const char*>> profileCases = {
        {0, "MAIN"},
        {1, "MAIN 10"},
        {2, "MAIN STILL PICTURE"},
        {99, "UNKNOWN"},
    };

    for (const auto& profileCase : profileCases) {
        SCOPED_TRACE(profileCase.second);
        ON_CALL(*p_dsVideoDeviceHalMock,
                dsGetVideoCodecInfo(
                    ::testing::_, ::testing::_, ::testing::_))
            .WillByDefault(::testing::Invoke(
                [profileCase](
                    intptr_t,
                    dsVideoCodingFormat_t,
                    dsVideoCodecInfo_t* info) {
                    info->num_entries = 1;
                    info->entries[0].profile =
                        static_cast<decltype(info->entries[0].profile)>(
                            profileCase.first);
                    info->entries[0].level = 42;
                    return dsERR_NONE;
                }));

        JsonObject parameters;
        parameters["codec"] = "MPEGH-Part2";
        JsonObject result;
        EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
            kDisplaySettingsCallsign, "getVideoCodecInfo",
            parameters, result));
        ASSERT_TRUE(result.HasLabel("success"));
        ASSERT_TRUE(result.HasLabel("entries"));
        if (result["success"].Boolean()) {
            const JsonArray entries = result["entries"].Array();
            if (entries.Length() > 0) {
                const JsonObject entry = entries[0].Object();
                EXPECT_FALSE(entry["profile"].String().empty());
                EXPECT_TRUE(entry.HasLabel("level"));
            }
        }
    }

    ON_CALL(*p_dsVideoDeviceHalMock,
            dsGetVideoCodecInfo(
                ::testing::_, ::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    JsonObject failureParameters;
    failureParameters["codec"] = "HEVC";
    JsonObject failureResult;
    EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
        kDisplaySettingsCallsign, "getVideoCodecInfo",
        failureParameters, failureResult));
    ASSERT_TRUE(failureResult.HasLabel("success"));
    EXPECT_TRUE(failureResult.HasLabel("entries"));
}

TEST_F(DisplaySettingsL2Test, CoversExactL2NegativeStateAndHalBranches)
{
    Plugin::DisplaySettings* displaySettings =
        Plugin::DisplaySettings::_instance;
    ASSERT_NE(displaySettings, nullptr);
    ASSERT_EQ(Core::ERROR_NONE, DisplaySettingsL2TestAccess::SetPowerState(
        *displaySettings, Exchange::IPowerManager::POWER_STATE_ON));
    WaitForEventDispatch();

    const auto invoke = [this](const char* method, JsonObject& parameters) {
        JsonObject result;
        EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
            kDisplaySettingsCallsign, method, parameters, result));
        EXPECT_TRUE(result.HasLabel("success"));
    };

    for (const bool connected : {true, false}) {
        ON_CALL(*p_dsVideoPortHalMock,
                dsIsDisplayConnected(::testing::_, ::testing::_))
            .WillByDefault(::testing::Invoke(
                [connected](intptr_t, bool* value) {
                    *value = connected;
                    return dsERR_NONE;
                }));
        ON_CALL(*p_dsAudioHalMock,
                dsAudioOutIsConnected(::testing::_, ::testing::_))
            .WillByDefault(::testing::Invoke(
                [connected](intptr_t, bool* value) {
                    *value = connected;
                    return dsERR_NONE;
                }));
        for (const char* port : {
                 "HDMI0", "HDMI_ARC0", "SPDIF0", "HEADPHONE0"}) {
            if (!DisplaySettingsL2TestAccess::HasAudioPort(
                    *displaySettings, port)) {
                continue;
            }
            for (const char* mode : {
                     "mono", "stereo", "surround", "passthru",
                     "dolbydigital", "dolbydigitalplus", "auto"}) {
                JsonObject parameters;
                parameters["audioPort"] = port;
                parameters["soundMode"] = mode;
                invoke("setSoundMode", parameters);
            }
            JsonObject parameters;
            parameters["audioPort"] = port;
            invoke("getSoundMode", parameters);
        }
    }

    ON_CALL(*p_dsAudioHalMock, dsSetStereoAuto(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    ON_CALL(*p_dsAudioHalMock, dsSetStereoMode(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    ON_CALL(*p_dsVideoPortHalMock, dsGetSurroundMode(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    for (const char* mode : {"auto", "passthru", "stereo"}) {
        JsonObject parameters;
        parameters["audioPort"] = "HDMI0";
        parameters["soundMode"] = mode;
        invoke("setSoundMode", parameters);
    }

    const int arc = static_cast<int>(
        Exchange::IDeviceSettingsAudio::AudioARCType::AUDIO_ARCTYPE_ARC);
    const int earc = static_cast<int>(
        Exchange::IDeviceSettingsAudio::AudioARCType::AUDIO_ARCTYPE_EARC);
    ON_CALL(*p_dsAudioHalMock, dsGetStereoMode(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke(
            [](intptr_t, dsAudioStereoMode_t* mode) {
                *mode = dsAUDIO_STEREO_PASSTHRU;
                return dsERR_GENERAL;
            }));
    ON_CALL(*p_dsAudioHalMock, dsGetStereoAuto(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke([](intptr_t, int* automatic) {
            *automatic = 1;
            return dsERR_GENERAL;
        }));
    ON_CALL(*p_dsAudioHalMock, dsAudioSetSAD(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    ON_CALL(*p_dsAudioHalMock, dsAudioEnableARC(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    for (const int type : {arc, earc, 0}) {
        for (const int sadState : {
                 Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UNKNOWN,
                 Plugin::DisplaySettings::AUDIO_DEVICE_SAD_REQUESTED,
                 Plugin::DisplaySettings::AUDIO_DEVICE_SAD_RECEIVED,
                 Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UPDATED,
                 Plugin::DisplaySettings::AUDIO_DEVICE_SAD_CLEARED}) {
            DisplaySettingsL2TestAccess::SetArcState(
                *displaySettings, true, type, false, sadState);
            JsonObject enable;
            enable["audioPort"] = "HDMI_ARC0";
            enable["enable"] = true;
            invoke("setEnableAudioPort", enable);
        }
    }
    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, false, arc, true,
        Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UPDATED);
    JsonObject disable;
    disable["audioPort"] = "HDMI_ARC0";
    disable["enable"] = false;
    invoke("setEnableAudioPort", disable);

    ON_CALL(*p_dsDisplayHalMock,
            dsGetDisplayAspectRatio(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    JsonObject aspect;
    aspect["videoDisplay"] = "HDMI0";
    invoke("getDisplayAspectRatio", aspect);

    ON_CALL(*p_dsVideoDeviceHalMock, dsGetDFC(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    JsonObject getZoom;
    invoke("getZoomSetting", getZoom);
    ON_CALL(*p_dsVideoDeviceHalMock, dsSetDFC(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    for (const char* zoom : {
             "NONE", "FULL", "PLATFORM", "invalid"}) {
        JsonObject parameters;
        parameters["zoomSetting"] = zoom;
        invoke("setZoomSetting", parameters);
    }

    ON_CALL(*p_dsVideoDeviceHalMock,
            dsGetVideoCodecInfo(::testing::_, ::testing::_,
                                ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    for (const char* codec : {
             "MPEGH-Part2", "HEVC", "MPEG4-Part10", "H264",
             "MPEG2", "invalid"}) {
        JsonObject parameters;
        parameters["codec"] = codec;
        invoke("getVideoCodecInfo", parameters);
    }

    JsonArray descriptors;
    descriptors.Add(0x107);
    descriptors.Add(0x106);
    JsonObject sad;
    sad["shortAudioDescriptor"] = descriptors;
    for (const int state : {
             Plugin::DisplaySettings::ARC_STATE_ARC_INITIATED,
             Plugin::DisplaySettings::ARC_STATE_ARC_TERMINATED}) {
        for (const bool routed : {false, true}) {
            DisplaySettingsL2TestAccess::SetArcRoutingState(
                *displaySettings, state);
            DisplaySettingsL2TestAccess::SetArcState(
                *displaySettings, true, arc, routed,
                Plugin::DisplaySettings::AUDIO_DEVICE_SAD_REQUESTED);
            DisplaySettingsL2TestAccess::StartSadDetectionTimer(
                *displaySettings);
            DisplaySettingsL2TestAccess::ProcessShortAudioDescriptor(
                *displaySettings, sad);
        }
    }

    for (const char* status : {
             "0", "1", "2", "-1", "invalid", ""}) {
        JsonObject power;
        power["powerStatus"] = status;
        DisplaySettingsL2TestAccess::ProcessPowerStatus(
            *displaySettings, power);
    }
    WaitForEventDispatch();
}

TEST_F(DisplaySettingsL2Test, CoversAttachmentReachableNegativeClusters)
{
    Plugin::DisplaySettings* displaySettings =
        Plugin::DisplaySettings::_instance;
    ASSERT_NE(displaySettings, nullptr);

    const auto invoke = [this](const char* method, JsonObject& parameters) {
        JsonObject result;
        EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
            kDisplaySettingsCallsign, method, parameters, result));
        EXPECT_TRUE(result.HasLabel("success"));
    };

    ON_CALL(*p_dsAudioHalMock,
            dsAudioOutIsConnected(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    JsonObject connected;
    invoke("getConnectedAudioPorts", connected);
    ON_CALL(*p_dsAudioHalMock,
            dsAudioOutIsConnected(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke(
            [](intptr_t, bool* value) {
                *value = false;
                return dsERR_NONE;
            }));
    invoke("getConnectedAudioPorts", connected);

    for (const char* method : {
             "setAssociatedAudioMixing", "getAssociatedAudioMixing",
             "setFaderControl", "getFaderControl",
             "setPrimaryLanguage", "getPrimaryLanguage",
             "setSecondaryLanguage", "getSecondaryLanguage"}) {
        JsonObject parameters;
        parameters["audioPort"] = "missing";
        parameters["mixing"] = true;
        parameters["mixerBalance"] = "0";
        parameters["lang"] = "eng";
        invoke(method, parameters);
    }

    for (const char* method : {
             "setAssociatedAudioMixing", "getAssociatedAudioMixing"}) {
        JsonObject parameters;
        parameters["audioPort"] = "HDMI0";
        parameters["mixing"] = true;
        invoke(method, parameters);
    }

    ON_CALL(*p_dsAudioHalMock, dsGetAudioFormat(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    JsonObject audioFormat;
    invoke("getAudioFormat", audioFormat);

    for (const int zoom : {0, 1, 2, 3, 4, 5, 8, 9, 10, 11, 99}) {
        ON_CALL(*p_dsVideoDeviceHalMock, dsGetDFC(::testing::_, ::testing::_))
            .WillByDefault(::testing::Invoke(
                [zoom](intptr_t, dsVideoZoom_t* value) {
                    *value = static_cast<dsVideoZoom_t>(zoom);
                    return dsERR_NONE;
                }));
        JsonObject parameters;
        invoke("getZoomSetting", parameters);
    }
    ON_CALL(*p_dsVideoDeviceHalMock, dsGetDFC(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    JsonObject zoomFailure;
    invoke("getZoomSetting", zoomFailure);

    ON_CALL(*p_dsDisplayHalMock,
            dsGetDisplayAspectRatio(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    JsonObject aspect;
    aspect["videoDisplay"] = "HDMI0";
    invoke("getDisplayAspectRatio", aspect);

    ON_CALL(*p_dsVideoDeviceHalMock,
            dsGetHDRCapabilities(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    JsonObject format;
    invoke("getVideoFormat", format);
    ON_CALL(*p_dsVideoDeviceHalMock,
            dsGetHDRCapabilities(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke(
            [](intptr_t, int* capabilities) {
                *capabilities = 0x7FFFFFFF;
                return dsERR_NONE;
            }));
    invoke("getVideoFormat", format);

    ON_CALL(*p_dsVideoPortHalMock,
            dsIsDisplayConnected(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    for (const std::pair<int, int>& dimensions : {
             std::pair<int, int>{720, 480},
             std::pair<int, int>{720, 576},
             std::pair<int, int>{1280, 720},
             std::pair<int, int>{1366, 768},
             std::pair<int, int>{1920, 1080},
             std::pair<int, int>{3840, 2160},
             std::pair<int, int>{4096, 2160}}) {
        DisplaySettingsL2TestAccess::ResolutionChanged(
            *displaySettings, dimensions.first, dimensions.second);
    }
    WaitForEventDispatch();
}

TEST_F(DisplaySettingsL2Test, CoversAttachmentSoundArcAndResolutionEdges)
{
    Plugin::DisplaySettings* displaySettings =
        Plugin::DisplaySettings::_instance;
    ASSERT_NE(displaySettings, nullptr);

    for (const char* resolution : {
             "2160p60", "4096x2160", "unknown"}) {
        ON_CALL(*p_dsVideoPortHalMock,
                dsGetResolution(::testing::_, ::testing::_))
            .WillByDefault(::testing::Invoke(
                [resolution](intptr_t, dsVideoPortResolution_t* value) {
                    std::strncpy(
                        value->name, resolution, sizeof(value->name) - 1);
                    value->name[sizeof(value->name) - 1] = '\0';
                    return dsERR_NONE;
                }));
        JsonObject parameters;
        JsonObject result;
        EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
            kDisplaySettingsCallsign, "getCurrentResolution",
            parameters, result));
    }

    ON_CALL(*p_dsAudioHalMock, dsAudioOutIsConnected(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke([](intptr_t, bool* connected) {
            *connected = true;
            return dsERR_NONE;
        }));
    ON_CALL(*p_dsAudioHalMock, dsSetStereoAuto(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    ON_CALL(*p_dsAudioHalMock, dsSetStereoMode(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));

    const int arc = static_cast<int>(
        Exchange::IDeviceSettingsAudio::AudioARCType::AUDIO_ARCTYPE_ARC);
    const int earc = static_cast<int>(
        Exchange::IDeviceSettingsAudio::AudioARCType::AUDIO_ARCTYPE_EARC);
    for (const int type : {arc, earc}) {
        for (const int sadState : {
                 Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UNKNOWN,
                 Plugin::DisplaySettings::AUDIO_DEVICE_SAD_CLEARED,
                 Plugin::DisplaySettings::AUDIO_DEVICE_SAD_RECEIVED,
                 Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UPDATED}) {
            DisplaySettingsL2TestAccess::SetArcState(
                *displaySettings, true, type, false, sadState);
            for (const char* mode : {
                     "surround", "passthru", "stereo", "auto"}) {
                JsonObject parameters;
                parameters["audioPort"] = "HDMI_ARC0";
                parameters["soundMode"] = mode;
                JsonObject result;
                EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
                    kDisplaySettingsCallsign, "setSoundMode",
                    parameters, result));
                EXPECT_TRUE(result.HasLabel("success"));
            }
        }
    }

    JsonObject omittedPort;
    omittedPort["soundMode"] = "stereo";
    JsonObject omittedResult;
    EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
        kDisplaySettingsCallsign, "setSoundMode",
        omittedPort, omittedResult));

    ON_CALL(*p_dsVideoPortHalMock,
            dsIsDisplayConnected(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke([](intptr_t, bool* connected) {
            *connected = false;
            return dsERR_NONE;
        }));
    JsonObject getEmpty;
    JsonObject getResult;
    EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
        kDisplaySettingsCallsign, "getSoundMode",
        getEmpty, getResult));
}

TEST_F(DisplaySettingsL2Test, CoversTvAudioFormatPriorityEdges)
{
    Plugin::DisplaySettings* displaySettings =
        Plugin::DisplaySettings::_instance;
    ASSERT_NE(displaySettings, nullptr);
    if (DisplaySettingsL2TestAccess::HasAudioPort(
            *displaySettings, "HDMI0")) {
        GTEST_SKIP() << "TV DeviceSettings profile not active";
    }

    ON_CALL(*p_dsAudioHalMock, dsIsAudioPortEnabled(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    JsonObject parameters;
    JsonObject result;
    EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
        kDisplaySettingsCallsign, "getAudioFormat",
        parameters, result));

    ON_CALL(*p_dsAudioHalMock, dsIsAudioPortEnabled(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke([](intptr_t, bool* enabled) {
            *enabled = true;
            return dsERR_NONE;
        }));
    ON_CALL(*p_dsAudioHalMock, dsAudioOutIsConnected(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke([](intptr_t, bool* connected) {
            *connected = true;
            return dsERR_NONE;
        }));
    for (const dsAudioFormat_t format : {
             dsAUDIO_FORMAT_NONE,
             dsAUDIO_FORMAT_PCM,
             dsAUDIO_FORMAT_AAC,
             static_cast<dsAudioFormat_t>(99)}) {
        ON_CALL(*p_dsAudioHalMock, dsGetAudioFormat(::testing::_, ::testing::_))
            .WillByDefault(::testing::Invoke(
                [format](intptr_t, dsAudioFormat_t* value) {
                    *value = format;
                    return dsERR_NONE;
                }));
        JsonObject currentResult;
        EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
            kDisplaySettingsCallsign, "getAudioFormat",
            parameters, currentResult));
    }

    ON_CALL(*p_dsAudioHalMock, dsAudioOutIsConnected(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke([](intptr_t, bool* connected) {
            *connected = false;
            return dsERR_NONE;
        }));
    JsonObject disconnectedResult;
    EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
        kDisplaySettingsCallsign, "getAudioFormat",
        parameters, disconnectedResult));
}

TEST_F(DisplaySettingsL2Test, ExercisesExternalCecJsonRpcSuccessAndEvents)
{
    Plugin::DisplaySettings* displaySettings =
        Plugin::DisplaySettings::_instance;
    ASSERT_NE(displaySettings, nullptr);
    ActivateAndWait("org.rdk.HdmiCecSink");

    const auto configure = [this](
        bool success, bool enabled, bool connected) {
        JsonObject parameters;
        parameters["success"] = success;
        parameters["enabled"] = enabled;
        parameters["connected"] = connected;
        JsonObject result;
        ASSERT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
            "org.rdk.HdmiCecSink.1", "setTestResult",
            parameters, result));
        EXPECT_TRUE(result["success"].Boolean());
    };
    const auto emit = [this](const char* event, JsonObject payload) {
        JsonObject parameters;
        parameters["event"] = event;
        parameters["payload"] = payload;
        JsonObject result;
        EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
            "org.rdk.HdmiCecSink.1", "emitEvent",
            parameters, result));
        EXPECT_TRUE(result["success"].Boolean());
    };

    configure(true, true, true);
    DisplaySettingsL2TestAccess::InitAudioPorts(*displaySettings);
    for (const char* event : {
             "arcInitiationEvent",
             "arcTerminationEvent",
             "shortAudiodescriptorEvent",
             "setSystemAudioModeEvent",
             "reportAudioDeviceConnectedStatus",
             "reportCecEnabledEvent",
             "reportAudioDevicePowerStatus",
             "reportAudioStatusEvent"}) {
        EXPECT_EQ(Core::ERROR_NONE,
                  DisplaySettingsL2TestAccess::SubscribeCecEvent(
                      *displaySettings, event))
            << event;
    }

    JsonObject malformed;
    DisplaySettingsL2TestAccess::SetCecEventState(
        *displaySettings, true,
        Plugin::DisplaySettings::ARC_STATE_ARC_TERMINATED);
    emit("arcInitiationEvent", malformed);
    JsonObject failedInitiation;
    failedInitiation["status"] = "failure";
    emit("arcInitiationEvent", failedInitiation);
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    EXPECT_EQ(
        Plugin::DisplaySettings::ARC_STATE_ARC_TERMINATED,
        DisplaySettingsL2TestAccess::ArcRoutingState(*displaySettings));

    JsonObject invalidMode;
    invalidMode["audioMode"] = "Invalid";
    emit("setSystemAudioModeEvent", invalidMode);
    JsonObject missingMode;
    emit("setSystemAudioModeEvent", missingMode);

    JsonObject missingConnected;
    emit("reportAudioDeviceConnectedStatus", missingConnected);
    JsonObject invalidPower;
    invalidPower["powerStatus"] = "not-an-int";
    emit("reportAudioDevicePowerStatus", invalidPower);

    DisplaySettingsL2TestAccess::SetCecEventState(
        *displaySettings, true,
        Plugin::DisplaySettings::ARC_STATE_ARC_INITIATED);
    JsonObject failedTermination;
    failedTermination["status"] = "failure";
    emit("arcTerminationEvent", failedTermination);
    emit("arcTerminationEvent", malformed);
    EXPECT_TRUE(WaitForCondition([displaySettings] {
        return DisplaySettingsL2TestAccess::ArcRoutingState(*displaySettings)
               == Plugin::DisplaySettings::ARC_STATE_ARC_TERMINATED;
    })) << "ARC termination handler did not process the failure event";

    DisplaySettingsL2TestAccess::SetCecEventState(
        *displaySettings, true,
        Plugin::DisplaySettings::ARC_STATE_ARC_TERMINATED);
    JsonObject arcInitiated;
    arcInitiated["status"] = "success";
    emit("arcInitiationEvent", arcInitiated);
    EXPECT_TRUE(WaitForCondition([displaySettings] {
        return DisplaySettingsL2TestAccess::ArcRoutingState(*displaySettings)
                   == Plugin::DisplaySettings::ARC_STATE_ARC_INITIATED
               && DisplaySettingsL2TestAccess::ArcDeviceConnected(
                   *displaySettings);
    })) << "ARC initiation event was not delivered";

    DisplaySettingsL2TestAccess::SetCecEventState(
        *displaySettings, false,
        Plugin::DisplaySettings::ARC_STATE_ARC_INITIATED);
    JsonObject audioMode;
    audioMode["audioMode"] = "On";
    emit("setSystemAudioModeEvent", audioMode);
    EXPECT_TRUE(WaitForCondition([displaySettings] {
        return DisplaySettingsL2TestAccess::PowerRequestReceived(
            *displaySettings);
    }));

    DisplaySettingsL2TestAccess::SetCecDeviceDetected(
        *displaySettings, false);
    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, false,
        static_cast<int>(
            Exchange::IDeviceSettingsAudio::AudioARCType::AUDIO_ARCTYPE_ARC),
        false, Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UNKNOWN);
    JsonObject connected;
    connected["audioDeviceConnected"] = "true";
    emit("reportAudioDeviceConnectedStatus", connected);
    EXPECT_TRUE(WaitForCondition([displaySettings] {
        return DisplaySettingsL2TestAccess::CecDeviceDetected(*displaySettings);
    })) << "CEC device connection event was not delivered";

    JsonObject powerStatus;
    powerStatus["powerStatus"] = "0";
    emit("reportAudioDevicePowerStatus", powerStatus);
    EXPECT_TRUE(WaitForCondition([displaySettings] {
        return DisplaySettingsL2TestAccess::AudioDevicePowerState(
                   *displaySettings)
               == Plugin::DisplaySettings::AUDIO_DEVICE_POWER_STATE_ON;
    }));

    JsonArray descriptors;
    descriptors.Add(0x107);
    JsonObject sad;
    sad["shortAudioDescriptor"] = descriptors;
    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, true,
        static_cast<int>(
            Exchange::IDeviceSettingsAudio::AudioARCType::AUDIO_ARCTYPE_ARC),
        false, Plugin::DisplaySettings::AUDIO_DEVICE_SAD_REQUESTED);
    emit("shortAudiodescriptorEvent", sad);
    EXPECT_TRUE(WaitForCondition([displaySettings] {
        return DisplaySettingsL2TestAccess::AudioDeviceSadState(*displaySettings)
               != Plugin::DisplaySettings::AUDIO_DEVICE_SAD_REQUESTED;
    })) << "Short-audio-descriptor event was not delivered";

    JsonObject cecEnabled;
    cecEnabled["cecEnable"] = "true";
    emit("reportCecEnabledEvent", cecEnabled);
    JsonObject audioStatus;
    audioStatus["muteStatus"] = "0";
    audioStatus["volumeLevel"] = "50";
    emit("reportAudioStatusEvent", audioStatus);

    JsonObject arcTerminated;
    arcTerminated["status"] = "success";
    emit("arcTerminationEvent", arcTerminated);
    EXPECT_TRUE(WaitForCondition([displaySettings] {
        return DisplaySettingsL2TestAccess::ArcRoutingState(*displaySettings)
                   == Plugin::DisplaySettings::ARC_STATE_ARC_TERMINATED
               && !DisplaySettingsL2TestAccess::ArcDeviceConnected(
                   *displaySettings);
    })) << "ARC termination event was not delivered";

    configure(false, false, false);
    DisplaySettingsL2TestAccess::InitAudioPorts(*displaySettings);
    DisplaySettingsL2TestAccess::CECUnavailablePaths(*displaySettings);
    WaitForEventDispatch();
}

TEST_F(DisplaySettingsL2Test, ComRpcNotificationDelegatesDriveDeviceSettingsEvents)
{
    Plugin::DisplaySettings* displaySettings =
        Plugin::DisplaySettings::_instance;
    ASSERT_NE(displaySettings, nullptr);

    std::mutex initMutex;
    std::condition_variable initCv;
    bool audioInitializationObserved = false;
    EXPECT_CALL(
        *p_dsAudioHalMock,
        dsGetAudioPort(::testing::_, ::testing::_, ::testing::_))
        .WillRepeatedly(::testing::Invoke(
            [&](dsAudioPortType_t, int, intptr_t* handle) {
                *handle = 2;
                {
                    std::lock_guard<std::mutex> lock(initMutex);
                    audioInitializationObserved = true;
                }
                initCv.notify_all();
                return dsERR_NONE;
            }));

    DisplaySettingsL2TestAccess::TriggerComRpcNotifications(
        *displaySettings);

    {
        std::unique_lock<std::mutex> lock(initMutex);
        EXPECT_TRUE(initCv.wait_for(
            lock, std::chrono::seconds(3),
            [&] { return audioInitializationObserved; }));
    }
    EXPECT_EQ(
        Plugin::DisplaySettings::ARC_EARC_CONNECTED,
        DisplaySettingsL2TestAccess::ArcConnectionNotificationState(
            *displaySettings));
}

TEST_F(DisplaySettingsL2Test, CoversTvDisconnectedArcPortClearsRoutingState)
{
    Plugin::DisplaySettings* displaySettings =
        Plugin::DisplaySettings::_instance;
    ASSERT_NE(displaySettings, nullptr);
    if (!DisplaySettingsL2TestAccess::HasAudioPort(
            *displaySettings, "HDMI_ARC0")) {
        GTEST_SKIP() << "HDMI ARC port is not configured";
    }

    ON_CALL(*p_dsAudioHalMock,
            dsAudioOutIsConnected(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke(
            [](intptr_t, bool* connected) {
                *connected = false;
                return dsERR_NONE;
            }));

    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, true,
        static_cast<int>(
            Exchange::IDeviceSettingsAudio::AudioARCType::AUDIO_ARCTYPE_ARC),
        false, Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UPDATED);
    DisplaySettingsL2TestAccess::SetArcRoutingState(
        *displaySettings,
        Plugin::DisplaySettings::ARC_STATE_ARC_INITIATED);

    JsonObject parameters;
    JsonObject result;
    EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
        kDisplaySettingsCallsign, "getConnectedAudioPorts",
        parameters, result));
    ASSERT_TRUE(result.HasLabel("connectedAudioPorts"));
    const JsonArray connectedPorts = result["connectedAudioPorts"].Array();
    for (uint32_t index = 0; index < connectedPorts.Length(); ++index) {
        EXPECT_NE("HDMI_ARC0", connectedPorts[index].String());
    }

    EXPECT_FALSE(DisplaySettingsL2TestAccess::ArcDeviceConnected(
        *displaySettings));
    EXPECT_EQ(
        Plugin::DisplaySettings::ARC_STATE_ARC_TERMINATED,
        DisplaySettingsL2TestAccess::ArcRoutingState(*displaySettings));
    EXPECT_EQ(
        Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UNKNOWN,
        DisplaySettingsL2TestAccess::AudioDeviceSadState(*displaySettings));
    EXPECT_EQ(
        Plugin::DisplaySettings::AUDIO_DEVICE_POWER_STATE_UNKNOWN,
        DisplaySettingsL2TestAccess::AudioDevicePowerState(*displaySettings));
    EXPECT_EQ(
        Plugin::DisplaySettings::ARC_EARC_DISCONNECTED,
        DisplaySettingsL2TestAccess::ArcConnectionNotificationState(
            *displaySettings));
}

TEST_F(DisplaySettingsL2Test, CoversTvConnectedArcHandleRequiresInternalConnection)
{
    Plugin::DisplaySettings* displaySettings =
        Plugin::DisplaySettings::_instance;
    ASSERT_NE(displaySettings, nullptr);
    if (!DisplaySettingsL2TestAccess::HasAudioPort(
            *displaySettings, "HDMI_ARC0")) {
        GTEST_SKIP() << "HDMI ARC port is not configured";
    }

    ON_CALL(*p_dsAudioHalMock,
            dsAudioOutIsConnected(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke(
            [](intptr_t, bool* connected) {
                *connected = true;
                return dsERR_NONE;
            }));
    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, false,
        static_cast<int>(
            Exchange::IDeviceSettingsAudio::AudioARCType::AUDIO_ARCTYPE_ARC),
        false, Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UNKNOWN);

    JsonObject parameters;
    JsonObject result;
    EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
        kDisplaySettingsCallsign, "getConnectedAudioPorts",
        parameters, result));
    ASSERT_TRUE(result.HasLabel("connectedAudioPorts"));

    const JsonArray connectedPorts = result["connectedAudioPorts"].Array();
    for (uint32_t index = 0; index < connectedPorts.Length(); ++index) {
        EXPECT_NE("HDMI_ARC0", connectedPorts[index].String());
    }
    EXPECT_FALSE(DisplaySettingsL2TestAccess::ArcDeviceConnected(
        *displaySettings));
}

TEST_F(DisplaySettingsL2Test, CoversTvCecInitializationSelectsDetectedDeviceTimer)
{
    Plugin::DisplaySettings* displaySettings =
        Plugin::DisplaySettings::_instance;
    ASSERT_NE(displaySettings, nullptr);
    if (!DisplaySettingsL2TestAccess::HasAudioPort(
            *displaySettings, "HDMI_ARC0")) {
        GTEST_SKIP() << "HDMI ARC port is not configured";
    }

    ActivateAndWait("org.rdk.HdmiCecSink");
    JsonObject configure;
    configure["success"] = true;
    configure["enabled"] = true;
    configure["connected"] = true;
    JsonObject configureResult;
    ASSERT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
        "org.rdk.HdmiCecSink.1", "setTestResult",
        configure, configureResult));

    DisplaySettingsL2TestAccess::SetCecRuntimeState(
        *displaySettings, false, false);
    DisplaySettingsL2TestAccess::InitAudioPorts(*displaySettings);

    EXPECT_TRUE(DisplaySettingsL2TestAccess::CecSubscribed(
        *displaySettings));
    EXPECT_TRUE(DisplaySettingsL2TestAccess::CecDeviceDetected(
        *displaySettings));
    EXPECT_TRUE(DisplaySettingsL2TestAccess::AudioDevicePowerStatusTimerActive(
        *displaySettings));
    EXPECT_FALSE(DisplaySettingsL2TestAccess::AudioDeviceDetectionTimerActive(
        *displaySettings));
}

TEST_F(DisplaySettingsL2Test, CoversTvCecInitializationStartsReconnectTimerForMissingDevice)
{
    Plugin::DisplaySettings* displaySettings =
        Plugin::DisplaySettings::_instance;
    ASSERT_NE(displaySettings, nullptr);
    if (!DisplaySettingsL2TestAccess::HasAudioPort(
            *displaySettings, "HDMI_ARC0")) {
        GTEST_SKIP() << "HDMI ARC port is not configured";
    }

    ActivateAndWait("org.rdk.HdmiCecSink");
    JsonObject configure;
    configure["success"] = false;
    configure["enabled"] = false;
    configure["connected"] = false;
    JsonObject configureResult;
    ASSERT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
        "org.rdk.HdmiCecSink.1", "setTestResult",
        configure, configureResult));

    DisplaySettingsL2TestAccess::SetCecRuntimeState(
        *displaySettings, false, true);
    DisplaySettingsL2TestAccess::InitAudioPorts(*displaySettings);

    EXPECT_TRUE(DisplaySettingsL2TestAccess::CecSubscribed(
        *displaySettings));
    EXPECT_FALSE(DisplaySettingsL2TestAccess::CecDeviceDetected(
        *displaySettings));
    EXPECT_TRUE(DisplaySettingsL2TestAccess::AudioDeviceDetectionTimerActive(
        *displaySettings));
    EXPECT_FALSE(DisplaySettingsL2TestAccess::AudioDevicePowerStatusTimerActive(
        *displaySettings));
}

TEST_F(DisplaySettingsL2Test, CoversTvNullCecShellAndArcPortInitialization)
{
    Plugin::DisplaySettings* displaySettings =
        Plugin::DisplaySettings::_instance;
    ASSERT_NE(displaySettings, nullptr);
    if (!DisplaySettingsL2TestAccess::HasAudioPort(
            *displaySettings, "HDMI_ARC0")) {
        GTEST_SKIP() << "HDMI ARC port is not configured";
    }

    DeactivateAndWait("org.rdk.HdmiCecSink");
    DisplaySettingsL2TestAccess::SetCecRuntimeState(
        *displaySettings, false, false);
    EXPECT_NO_THROW(
        DisplaySettingsL2TestAccess::InitAudioPorts(*displaySettings));

    EXPECT_FALSE(DisplaySettingsL2TestAccess::CecSubscribed(
        *displaySettings));
    EXPECT_TRUE(
        DisplaySettingsL2TestAccess::AudioDeviceDetectionTimerActive(
            *displaySettings)
        || displaySettings->m_timer.isActive());

    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, true,
        static_cast<int>(
            Exchange::IDeviceSettingsAudio::AudioARCType::AUDIO_ARCTYPE_ARC),
        true, Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UPDATED);
    DisplaySettingsL2TestAccess::SetArcRoutingState(
        *displaySettings,
        Plugin::DisplaySettings::ARC_STATE_ARC_INITIATED);
    DisplaySettingsL2TestAccess::HdmiHotPlug(*displaySettings, 0, false);
    EXPECT_FALSE(DisplaySettingsL2TestAccess::ArcDeviceConnected(
        *displaySettings));
    EXPECT_EQ(
        Plugin::DisplaySettings::ARC_STATE_ARC_TERMINATED,
        DisplaySettingsL2TestAccess::ArcRoutingState(*displaySettings));
}

TEST_F(DisplaySettingsL2Test, CoversTvInvalidArcHandleDuringReload)
{
    Plugin::DisplaySettings* displaySettings =
        Plugin::DisplaySettings::_instance;
    ASSERT_NE(displaySettings, nullptr);
    if (!DisplaySettingsL2TestAccess::HasAudioPort(
            *displaySettings, "HDMI_ARC0")) {
        GTEST_SKIP() << "HDMI ARC port is not configured";
    }

    DeactivateAndWait("org.rdk.DeviceSettings");
    ON_CALL(*p_dsAudioHalMock,
            dsGetAudioPort(::testing::_, ::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke(
            [](dsAudioPortType_t portType, int, intptr_t* handle) {
                if (portType == dsAUDIOPORT_TYPE_HDMI_ARC) {
                    *handle = static_cast<intptr_t>(INVALID_DS_HANDLE);
                    return dsERR_NONE;
                }
                *handle = 2;
                return dsERR_NONE;
            }));
    ActivateAndWait("org.rdk.DeviceSettings");
    WaitForEventDispatch();

    EXPECT_NO_THROW(
        DisplaySettingsL2TestAccess::InitAudioPorts(*displaySettings));
    EXPECT_FALSE(DisplaySettingsL2TestAccess::HasAudioPort(
        *displaySettings, "HDMI_ARC0"));
}

TEST_F(DisplaySettingsL2Test, CoversSupportedAudioModesSurroundBranches)
{
    const std::vector<std::pair<int, const char*>> surroundCases = {
        {0, "AUTO (Stereo)"},
        {static_cast<int>(
             Exchange::IDeviceSettingsVideoPort::
                 DS_VIDEO_PORT_SURROUNDMODE_DD),
         "AUTO (Dolby Digital 5.1)"},
        {static_cast<int>(
             Exchange::IDeviceSettingsVideoPort::
                 DS_VIDEO_PORT_SURROUNDMODE_DDPLUS),
         "AUTO (Dolby Digital Plus)"},
    };

    for (const auto& surroundCase : surroundCases) {
        SCOPED_TRACE(surroundCase.second);
        ON_CALL(*p_dsVideoPortHalMock,
                dsGetSurroundMode(::testing::_, ::testing::_))
            .WillByDefault(::testing::Invoke(
                [surroundCase](intptr_t, int* surround) {
                    *surround = surroundCase.first;
                    return dsERR_NONE;
                }));
        ON_CALL(*p_dsVideoPortHalMock,
                dsIsDisplayConnected(::testing::_, ::testing::_))
            .WillByDefault(::testing::Invoke(
                [](intptr_t, bool* connected) {
                    *connected = true;
                    return dsERR_NONE;
                }));

        JsonObject parameters;
        parameters["audioPort"] = "HDMI0";
        JsonObject result;
        EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
            kDisplaySettingsCallsign, "getSupportedAudioModes",
            parameters, result));
        ASSERT_TRUE(result.HasLabel("success"));
        EXPECT_TRUE(result["success"].Boolean());

        const JsonArray modes = result["supportedAudioModes"].Array();
        bool found = false;
        for (uint32_t index = 0; index < modes.Length(); ++index) {
            if (modes[index].String() == surroundCase.second) {
                found = true;
                break;
            }
        }
        EXPECT_TRUE(found) << surroundCase.second;
    }
}

TEST_F(DisplaySettingsL2Test, CoversTvArcNonAutoSoundModeAndSadTransitions)
{
    Plugin::DisplaySettings* displaySettings =
        Plugin::DisplaySettings::_instance;
    ASSERT_NE(displaySettings, nullptr);
    if (!DisplaySettingsL2TestAccess::HasAudioPort(
            *displaySettings, "HDMI_ARC0")) {
        GTEST_SKIP() << "HDMI ARC port is not configured";
    }

    ON_CALL(*p_dsAudioHalMock,
            dsAudioOutIsConnected(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke(
            [](intptr_t, bool* connected) {
                *connected = true;
                return dsERR_NONE;
            }));
    ON_CALL(*p_dsAudioHalMock, dsSetStereoAuto(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_NONE));
    ON_CALL(*p_dsAudioHalMock, dsSetStereoMode(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_NONE));

    const auto invoke = [this](const char* mode, bool expectedSuccess = true) {
        JsonObject parameters;
        parameters["audioPort"] = "HDMI_ARC0";
        parameters["soundMode"] = mode;
        parameters["persist"] = false;
        JsonObject result;
        EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
            kDisplaySettingsCallsign, "setSoundMode",
            parameters, result));
        ASSERT_TRUE(result.HasLabel("success"));
        EXPECT_EQ(expectedSuccess, result["success"].Boolean()) << mode;
    };

    const int arc = static_cast<int>(
        Exchange::IDeviceSettingsAudio::AudioARCType::AUDIO_ARCTYPE_ARC);

    for (const int sadState : {
             Plugin::DisplaySettings::AUDIO_DEVICE_SAD_CLEARED,
             Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UNKNOWN}) {
        DisplaySettingsL2TestAccess::SetArcState(
            *displaySettings, true, arc, false, sadState);
        invoke("passthru");
        EXPECT_EQ(
            Plugin::DisplaySettings::AUDIO_DEVICE_SAD_REQUESTED,
            DisplaySettingsL2TestAccess::AudioDeviceSadState(
                *displaySettings));
    }

    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, true, arc, false,
        Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UPDATED);
    invoke("stereo");
    EXPECT_EQ(
        Plugin::DisplaySettings::AUDIO_DEVICE_SAD_CLEARED,
        DisplaySettingsL2TestAccess::AudioDeviceSadState(*displaySettings));

    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, true, arc, false,
        Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UPDATED);
    invoke("surround");
    EXPECT_EQ(
        Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UPDATED,
        DisplaySettingsL2TestAccess::AudioDeviceSadState(*displaySettings));

    ON_CALL(*p_dsAudioHalMock, dsSetStereoAuto(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, true, arc, false,
        Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UPDATED);
    invoke("surround", false);
}

TEST_F(DisplaySettingsL2Test, CoversTvArcAutoAndHalFailureBranches)
{
    Plugin::DisplaySettings* displaySettings =
        Plugin::DisplaySettings::_instance;
    ASSERT_NE(displaySettings, nullptr);
    if (!DisplaySettingsL2TestAccess::HasAudioPort(
            *displaySettings, "HDMI_ARC0")) {
        GTEST_SKIP() << "HDMI ARC port is not configured";
    }

    ON_CALL(*p_dsAudioHalMock,
            dsAudioOutIsConnected(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke(
            [](intptr_t, bool* connected) {
                *connected = true;
                return dsERR_NONE;
            }));

    const auto invoke = [this](bool expectedSuccess) {
        JsonObject parameters;
        parameters["audioPort"] = "HDMI_ARC0";
        parameters["soundMode"] = "auto";
        parameters["persist"] = false;
        JsonObject result;
        EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
            kDisplaySettingsCallsign, "setSoundMode",
            parameters, result));
        ASSERT_TRUE(result.HasLabel("success"));
        EXPECT_EQ(expectedSuccess, result["success"].Boolean());
    };

    const int arc = static_cast<int>(
        Exchange::IDeviceSettingsAudio::AudioARCType::AUDIO_ARCTYPE_ARC);
    const int earc = static_cast<int>(
        Exchange::IDeviceSettingsAudio::AudioARCType::AUDIO_ARCTYPE_EARC);

    ON_CALL(*p_dsAudioHalMock, dsSetStereoAuto(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_NONE));
    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, true, arc, false,
        Plugin::DisplaySettings::AUDIO_DEVICE_SAD_CLEARED);
    invoke(true);
    EXPECT_EQ(
        Plugin::DisplaySettings::AUDIO_DEVICE_SAD_REQUESTED,
        DisplaySettingsL2TestAccess::AudioDeviceSadState(*displaySettings));

    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, false, earc, false,
        Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UNKNOWN);
    invoke(true);

    ON_CALL(*p_dsAudioHalMock, dsSetStereoAuto(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, false, earc, false,
        Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UNKNOWN);
    invoke(false);

    ON_CALL(*p_dsAudioHalMock, dsSetStereoAuto(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_NONE));
    ON_CALL(*p_dsAudioHalMock, dsSetStereoMode(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, true, arc, false,
        Plugin::DisplaySettings::AUDIO_DEVICE_SAD_CLEARED);
    JsonObject stereoParameters;
    stereoParameters["audioPort"] = "HDMI_ARC0";
    stereoParameters["soundMode"] = "stereo";
    stereoParameters["persist"] = false;
    JsonObject stereoResult;
    EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
        kDisplaySettingsCallsign, "setSoundMode",
        stereoParameters, stereoResult));
    ASSERT_TRUE(stereoResult.HasLabel("success"));
    EXPECT_FALSE(stereoResult["success"].Boolean());
}

TEST_F(DisplaySettingsL2Test, CoversTvSetEnableArcNegativeHalMatrix)
{
    Plugin::DisplaySettings* displaySettings =
        Plugin::DisplaySettings::_instance;
    ASSERT_NE(displaySettings, nullptr);
    if (!DisplaySettingsL2TestAccess::HasAudioPort(
            *displaySettings, "HDMI_ARC0")) {
        GTEST_SKIP() << "HDMI ARC port is not configured";
    }
    ASSERT_EQ(Core::ERROR_NONE, DisplaySettingsL2TestAccess::SetPowerState(
        *displaySettings, Exchange::IPowerManager::POWER_STATE_ON));
    WaitForEventDispatch();

    const int arc = static_cast<int>(
        Exchange::IDeviceSettingsAudio::AudioARCType::AUDIO_ARCTYPE_ARC);
    const int earc = static_cast<int>(
        Exchange::IDeviceSettingsAudio::AudioARCType::AUDIO_ARCTYPE_EARC);
    const auto invoke = [this](bool enable) -> bool {
        JsonObject parameters;
        parameters["audioPort"] = "HDMI_ARC0";
        parameters["enable"] = enable;
        JsonObject result;
        EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
            kDisplaySettingsCallsign, "setEnableAudioPort",
            parameters, result));
        EXPECT_TRUE(result.HasLabel("success"));
        if (!result.HasLabel("success")) {
            return false;
        }
        return result["success"].Boolean();
    };

    ON_CALL(*p_dsAudioHalMock,
            dsAudioEnableARC(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, true, earc, false,
        Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UNKNOWN);
    EXPECT_TRUE(invoke(true));

    ON_CALL(*p_dsAudioHalMock,
            dsAudioEnableARC(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_NONE));
    ON_CALL(*p_dsAudioHalMock,
            dsGetStereoMode(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke(
            [](intptr_t, dsAudioStereoMode_t* mode) {
                *mode = dsAUDIO_STEREO_STEREO;
                return dsERR_NONE;
            }));
    ON_CALL(*p_dsAudioHalMock,
            dsGetStereoAuto(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, true, arc, false,
        Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UNKNOWN);
    EXPECT_TRUE(invoke(true));

    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, true, arc, true,
        Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UPDATED);
    ON_CALL(*p_dsAudioHalMock,
            dsAudioEnableARC(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    EXPECT_TRUE(invoke(false));

    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, false, earc, true,
        Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UPDATED);
    EXPECT_TRUE(invoke(false));
}

TEST_F(DisplaySettingsL2Test, CoversTvSadUpdateNegativeElsePaths)
{
    Plugin::DisplaySettings* displaySettings =
        Plugin::DisplaySettings::_instance;
    ASSERT_NE(displaySettings, nullptr);
    if (!DisplaySettingsL2TestAccess::HasAudioPort(
            *displaySettings, "HDMI_ARC0")) {
        GTEST_SKIP() << "HDMI ARC port is not configured";
    }

    const int arc = static_cast<int>(
        Exchange::IDeviceSettingsAudio::AudioARCType::AUDIO_ARCTYPE_ARC);

    ON_CALL(*p_dsAudioHalMock,
            dsAudioSetSAD(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    ON_CALL(*p_dsAudioHalMock,
            dsGetStereoAuto(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke(
            [](intptr_t, int* automatic) {
                *automatic = 0;
                return dsERR_NONE;
            }));
    ON_CALL(*p_dsAudioHalMock,
            dsGetStereoMode(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, true, arc, false,
        Plugin::DisplaySettings::AUDIO_DEVICE_SAD_RECEIVED);
    DisplaySettingsL2TestAccess::CheckSadUpdate(*displaySettings);

    ON_CALL(*p_dsAudioHalMock,
            dsGetStereoMode(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke(
            [](intptr_t, dsAudioStereoMode_t* mode) {
                *mode = dsAUDIO_STEREO_STEREO;
                return dsERR_NONE;
            }));
    ON_CALL(*p_dsAudioHalMock,
            dsSetStereoMode(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, true, arc, false,
        Plugin::DisplaySettings::AUDIO_DEVICE_SAD_RECEIVED);
    DisplaySettingsL2TestAccess::CheckSadUpdate(*displaySettings);

    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, true, arc, false,
        Plugin::DisplaySettings::AUDIO_DEVICE_SAD_REQUESTED, true);
    ON_CALL(*p_dsAudioHalMock,
            dsAudioEnableARC(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    DisplaySettingsL2TestAccess::CheckSadUpdate(*displaySettings);

    DisplaySettingsL2TestAccess::SetCachedAudioHandle(
        *displaySettings, "HDMI_ARC0", INVALID_DS_HANDLE);
    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, true, arc, false,
        Plugin::DisplaySettings::AUDIO_DEVICE_SAD_REQUESTED, true);
    DisplaySettingsL2TestAccess::CheckSadUpdate(*displaySettings);

    DeactivateAndWait("org.rdk.DeviceSettings");
    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, true, arc, false,
        Plugin::DisplaySettings::AUDIO_DEVICE_SAD_RECEIVED);
    DisplaySettingsL2TestAccess::SetCachedAudioHandle(
        *displaySettings, "HDMI_ARC0", 2);
    DisplaySettingsL2TestAccess::CheckSadUpdate(*displaySettings);
}

TEST_F(DisplaySettingsL2Test, CoversTvShortAudioDescriptorNegativePaths)
{
    Plugin::DisplaySettings* displaySettings =
        Plugin::DisplaySettings::_instance;
    ASSERT_NE(displaySettings, nullptr);
    if (!DisplaySettingsL2TestAccess::HasAudioPort(
            *displaySettings, "HDMI_ARC0")) {
        GTEST_SKIP() << "HDMI ARC port is not configured";
    }

    const int arc = static_cast<int>(
        Exchange::IDeviceSettingsAudio::AudioARCType::AUDIO_ARCTYPE_ARC);

    JsonObject missing;
    DisplaySettingsL2TestAccess::ProcessShortAudioDescriptor(
        *displaySettings, missing);

    JsonArray emptyDescriptors;
    JsonObject empty;
    empty["shortAudioDescriptor"] = emptyDescriptors;
    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, true, arc, false,
        Plugin::DisplaySettings::AUDIO_DEVICE_SAD_REQUESTED);
    DisplaySettingsL2TestAccess::ProcessShortAudioDescriptor(
        *displaySettings, empty);

    JsonArray descriptors;
    descriptors.Add(0x107);
    JsonObject payload;
    payload["shortAudioDescriptor"] = descriptors;

    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, true, arc, false,
        Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UNKNOWN);
    DisplaySettingsL2TestAccess::ProcessShortAudioDescriptor(
        *displaySettings, payload);

    DisplaySettingsL2TestAccess::SetArcRoutingState(
        *displaySettings,
        Plugin::DisplaySettings::ARC_STATE_ARC_TERMINATED);
    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, true, arc, false,
        Plugin::DisplaySettings::AUDIO_DEVICE_SAD_REQUESTED);
    DisplaySettingsL2TestAccess::ProcessShortAudioDescriptor(
        *displaySettings, payload);

    DisplaySettingsL2TestAccess::SetArcRoutingState(
        *displaySettings,
        Plugin::DisplaySettings::ARC_STATE_ARC_INITIATED);
    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, true, arc, false,
        Plugin::DisplaySettings::AUDIO_DEVICE_SAD_REQUESTED);
    DisplaySettingsL2TestAccess::ProcessShortAudioDescriptor(
        *displaySettings, payload);

    ON_CALL(*p_dsAudioHalMock,
            dsAudioSetSAD(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    ON_CALL(*p_dsAudioHalMock,
            dsGetStereoAuto(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    ON_CALL(*p_dsAudioHalMock,
            dsGetStereoMode(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, true, arc, true,
        Plugin::DisplaySettings::AUDIO_DEVICE_SAD_REQUESTED);
    DisplaySettingsL2TestAccess::ProcessShortAudioDescriptor(
        *displaySettings, payload);

    ON_CALL(*p_dsAudioHalMock,
            dsGetStereoAuto(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke(
            [](intptr_t, int* automatic) {
                *automatic = 1;
                return dsERR_NONE;
            }));
    ON_CALL(*p_dsAudioHalMock,
            dsSetStereoAuto(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    ON_CALL(*p_dsAudioHalMock,
            dsAudioEnableARC(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, true, arc, false,
        Plugin::DisplaySettings::AUDIO_DEVICE_SAD_REQUESTED);
    DisplaySettingsL2TestAccess::StartSadDetectionTimer(*displaySettings);
    DisplaySettingsL2TestAccess::ProcessShortAudioDescriptor(
        *displaySettings, payload);
}

TEST_F(DisplaySettingsL2Test, CoversAudioDeviceRemovalClearsArcState)
{
    Plugin::DisplaySettings* displaySettings =
        Plugin::DisplaySettings::_instance;
    ASSERT_NE(displaySettings, nullptr);
    if (!DisplaySettingsL2TestAccess::HasAudioPort(
            *displaySettings, "HDMI_ARC0")) {
        GTEST_SKIP() << "HDMI ARC port is not configured";
    }

    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, true,
        static_cast<int>(
            Exchange::IDeviceSettingsAudio::AudioARCType::AUDIO_ARCTYPE_ARC),
        true, Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UPDATED, true);
    DisplaySettingsL2TestAccess::SetArcRoutingState(
        *displaySettings,
        Plugin::DisplaySettings::ARC_STATE_ARC_INITIATED);
    DisplaySettingsL2TestAccess::SetCecDeviceDetected(
        *displaySettings, true);

    JsonObject removed;
    removed["audioDeviceConnected"] = "false";
    DisplaySettingsL2TestAccess::ProcessAudioDeviceConnected(
        *displaySettings, removed);

    EXPECT_FALSE(DisplaySettingsL2TestAccess::CecDeviceDetected(
        *displaySettings));
    EXPECT_FALSE(DisplaySettingsL2TestAccess::ArcDeviceConnected(
        *displaySettings));
    EXPECT_EQ(
        Plugin::DisplaySettings::ARC_STATE_ARC_TERMINATED,
        DisplaySettingsL2TestAccess::ArcRoutingState(*displaySettings));
    EXPECT_EQ(
        Plugin::DisplaySettings::AUDIO_DEVICE_POWER_STATE_UNKNOWN,
        DisplaySettingsL2TestAccess::AudioDevicePowerState(*displaySettings));
    EXPECT_EQ(
        Plugin::DisplaySettings::ARC_EARC_DISCONNECTED,
        DisplaySettingsL2TestAccess::ArcConnectionNotificationState(
            *displaySettings));

    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, true,
        static_cast<int>(
            Exchange::IDeviceSettingsAudio::AudioARCType::AUDIO_ARCTYPE_ARC),
        true, Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UPDATED, true);
    DisplaySettingsL2TestAccess::SetArcRoutingState(
        *displaySettings,
        Plugin::DisplaySettings::ARC_STATE_ARC_INITIATED);
    JsonObject missing;
    DisplaySettingsL2TestAccess::ProcessAudioDeviceConnected(
        *displaySettings, missing);
    EXPECT_FALSE(DisplaySettingsL2TestAccess::ArcDeviceConnected(
        *displaySettings));
}

TEST_F(DisplaySettingsL2Test, CoversTvAudioDevicePowerStatusNegativeMatrix)
{
    Plugin::DisplaySettings* displaySettings =
        Plugin::DisplaySettings::_instance;
    ASSERT_NE(displaySettings, nullptr);
    if (!DisplaySettingsL2TestAccess::HasAudioPort(
            *displaySettings, "HDMI_ARC0")) {
        GTEST_SKIP() << "HDMI ARC port is not configured";
    }

    JsonObject missing;
    DisplaySettingsL2TestAccess::ProcessPowerStatus(
        *displaySettings, missing);
    JsonObject invalid;
    invalid["powerStatus"] = "invalid";
    DisplaySettingsL2TestAccess::ProcessPowerStatus(
        *displaySettings, invalid);

    const int earc = static_cast<int>(
        Exchange::IDeviceSettingsAudio::AudioARCType::AUDIO_ARCTYPE_EARC);
    ON_CALL(*p_dsAudioHalMock,
            dsGetSupportedARCTypes(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke(
            [earc](intptr_t, int* types) {
                *types = earc;
                return dsERR_NONE;
            }));
    DisplaySettingsL2TestAccess::StartArcCleanupTimers(*displaySettings);
    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, false, 0, false,
        Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UNKNOWN);
    JsonObject on;
    on["powerStatus"] = "0";
    DisplaySettingsL2TestAccess::ProcessPowerStatus(
        *displaySettings, on);
    EXPECT_TRUE(DisplaySettingsL2TestAccess::ArcDeviceConnected(
        *displaySettings));
    EXPECT_EQ(
        Plugin::DisplaySettings::ARC_EARC_CONNECTED,
        DisplaySettingsL2TestAccess::ArcConnectionNotificationState(
            *displaySettings));
    EXPECT_FALSE(
        DisplaySettingsL2TestAccess::AudioDevicePowerStatusTimerActive(
            *displaySettings));

    ON_CALL(*p_dsAudioHalMock,
            dsGetSupportedARCTypes(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, false, 0, false,
        Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UNKNOWN);
    DisplaySettingsL2TestAccess::ProcessPowerStatus(
        *displaySettings, on);

    JsonObject standby;
    standby["powerStatus"] = "1";
    DisplaySettingsL2TestAccess::ProcessPowerStatus(
        *displaySettings, standby);
    EXPECT_EQ(
        Plugin::DisplaySettings::AUDIO_DEVICE_POWER_STATE_STANDBY,
        DisplaySettingsL2TestAccess::AudioDevicePowerState(
            *displaySettings));

    JsonObject transition;
    transition["powerStatus"] = "2";
    DisplaySettingsL2TestAccess::ProcessPowerStatus(
        *displaySettings, transition);
    EXPECT_EQ(
        Plugin::DisplaySettings::AUDIO_DEVICE_POWER_STATE_REQUEST,
        DisplaySettingsL2TestAccess::AudioDevicePowerState(
            *displaySettings));
}

TEST_F(DisplaySettingsL2Test, CoversCecDisabledCleanupElsePaths)
{
    Plugin::DisplaySettings* displaySettings =
        Plugin::DisplaySettings::_instance;
    ASSERT_NE(displaySettings, nullptr);
    if (!DisplaySettingsL2TestAccess::HasAudioPort(
            *displaySettings, "HDMI_ARC0")) {
        GTEST_SKIP() << "HDMI ARC port is not configured";
    }

    const int arc = static_cast<int>(
        Exchange::IDeviceSettingsAudio::AudioARCType::AUDIO_ARCTYPE_ARC);

    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, true, arc, false,
        Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UPDATED);
    DisplaySettingsL2TestAccess::SetCecEnabled(
        *displaySettings, false);

    EXPECT_FALSE(DisplaySettingsL2TestAccess::ArcDeviceConnected(
        *displaySettings));
    EXPECT_EQ(
        Plugin::DisplaySettings::AUDIO_DEVICE_POWER_STATE_UNKNOWN,
        DisplaySettingsL2TestAccess::AudioDevicePowerState(
            *displaySettings));
    EXPECT_EQ(
        Plugin::DisplaySettings::ARC_EARC_DISCONNECTED,
        DisplaySettingsL2TestAccess::ArcConnectionNotificationState(
            *displaySettings));

    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, false, arc, false,
        Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UNKNOWN);
    DisplaySettingsL2TestAccess::SetCecEnabled(
        *displaySettings, false);
}

TEST_F(DisplaySettingsL2Test, SetEnableAudioPortFailsWithoutDeviceSettingsProvider)
{
    DeactivateAndWait("org.rdk.DeviceSettings");
    JsonObject parameters;
    parameters["audioPort"] = "HDMI0";
    parameters["enable"] = false;
    JsonObject result;
    EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
        kDisplaySettingsCallsign, "setEnableAudioPort",
        parameters, result));
    ASSERT_TRUE(result.HasLabel("success"));
    EXPECT_FALSE(result["success"].Boolean());
}

TEST_F(DisplaySettingsL2Test, RunsDeterministicPowerAndTimerStateMatrix)
{
    Plugin::DisplaySettings* displaySettings =
        Plugin::DisplaySettings::_instance;
    ASSERT_NE(displaySettings, nullptr);

    const std::vector<Exchange::IPowerManager::PowerState> states = {
        Exchange::IPowerManager::POWER_STATE_STANDBY,
        Exchange::IPowerManager::POWER_STATE_ON,
        Exchange::IPowerManager::POWER_STATE_UNKNOWN
    };
    for (const auto current : states) {
        for (const auto next : states) {
            DisplaySettingsL2TestAccess::PowerModeChanged(
                *displaySettings, current, next);
        }
    }

    const int arc =
        static_cast<int>(
            Exchange::IDeviceSettingsAudio::AudioARCType::AUDIO_ARCTYPE_ARC);
    for (const bool subscribed : {false, true}) {
        for (const bool detected : {false, true}) {
            DisplaySettingsL2TestAccess::SetCecRuntimeState(
                *displaySettings, subscribed, detected);
            for (const bool connected : {false, true}) {
                for (const bool routed : {false, true}) {
                    for (const int sadState : {
                             Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UNKNOWN,
                             Plugin::DisplaySettings::AUDIO_DEVICE_SAD_REQUESTED,
                             Plugin::DisplaySettings::AUDIO_DEVICE_SAD_RECEIVED,
                             Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UPDATED,
                             Plugin::DisplaySettings::AUDIO_DEVICE_SAD_CLEARED}) {
                        DisplaySettingsL2TestAccess::SetArcState(
                            *displaySettings, connected, arc, routed,
                            sadState);
                        DisplaySettingsL2TestAccess::CheckSadUpdate(
                            *displaySettings);
                        DisplaySettingsL2TestAccess::CheckArcDeviceConnected(
                            *displaySettings);
                        DisplaySettingsL2TestAccess::CheckCec(
                            *displaySettings);
                    }
                }
            }
        }
    }

    JsonObject power;
    for (const char* status : {
             "0", "1", "2", "-1", "3", "invalid", ""}) {
        power["powerStatus"] = status;
        DisplaySettingsL2TestAccess::ProcessPowerStatus(
            *displaySettings, power);
    }
    DisplaySettingsL2TestAccess::CECUnavailablePaths(*displaySettings);
    DisplaySettingsL2TestAccess::QueueAndRequestPaths(*displaySettings);
    WaitForEventDispatch();
}

TEST_F(DisplaySettingsL2Test, ExercisesAudioFormatUpdateEvent)
{
    ASSERT_NE(m_audioFormatUpdateCB, nullptr);
    m_audioFormatUpdateCB(dsAUDIO_FORMAT_PCM);
    m_audioFormatUpdateCB(static_cast<dsAudioFormat_t>(1));
    WaitForEventDispatch();
}

TEST_F(DisplaySettingsL2Test, CoversScreenshotDisplayAudioAndHotPlugBranches)
{
    const auto invoke = [this](const char* method, JsonObject& parameters) {
        JsonObject result;
        EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
            kDisplaySettingsCallsign, method, parameters, result));
        EXPECT_TRUE(result.HasLabel("success"));
    };

    Plugin::DisplaySettings* displaySettings =
        Plugin::DisplaySettings::_instance;
    ASSERT_NE(displaySettings, nullptr);

    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, true, 0, true,
        Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UPDATED);
    DisplaySettingsL2TestAccess::HdmiHotPlug(
        *displaySettings, -1, false);
    DisplaySettingsL2TestAccess::HdmiHotPlug(
        *displaySettings, 0, false);
    DisplaySettingsL2TestAccess::SetArcState(
        *displaySettings, false, 0, false,
        Plugin::DisplaySettings::AUDIO_DEVICE_SAD_CLEARED);
    DisplaySettingsL2TestAccess::HdmiHotPlug(
        *displaySettings, -1, false);

    for (const int portType : {
             static_cast<int>(
                 Exchange::IDeviceSettingsAudio::AudioPortType::AUDIO_PORT_TYPE_HDMI),
             static_cast<int>(
                 Exchange::IDeviceSettingsAudio::AudioPortType::AUDIO_PORT_TYPE_HDMIARC),
             static_cast<int>(
                 Exchange::IDeviceSettingsAudio::AudioPortType::AUDIO_PORT_TYPE_SPDIF),
             static_cast<int>(
                 Exchange::IDeviceSettingsAudio::AudioPortType::AUDIO_PORT_TYPE_HEADPHONE)}) {
        DisplaySettingsL2TestAccess::AudioOutHotPlug(
            *displaySettings, portType, true);
        DisplaySettingsL2TestAccess::AudioOutHotPlug(
            *displaySettings, portType, false);
    }

    ON_CALL(*p_dsAudioHalMock, dsAudioOutIsConnected(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke([](intptr_t, bool* connected) {
            *connected = true;
            return dsERR_NONE;
        }));
    JsonObject connected;
    invoke("getConnectedAudioPorts", connected);
    ON_CALL(*p_dsAudioHalMock, dsAudioOutIsConnected(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke([](intptr_t, bool* connected) {
            *connected = false;
            return dsERR_NONE;
        }));
    invoke("getConnectedAudioPorts", connected);

    const std::vector<dsVideoZoom_t> zooms = {
        static_cast<dsVideoZoom_t>(0),
        static_cast<dsVideoZoom_t>(1),
        static_cast<dsVideoZoom_t>(2),
        static_cast<dsVideoZoom_t>(3),
        static_cast<dsVideoZoom_t>(4),
        static_cast<dsVideoZoom_t>(5),
        static_cast<dsVideoZoom_t>(8),
        static_cast<dsVideoZoom_t>(9),
        static_cast<dsVideoZoom_t>(10),
        static_cast<dsVideoZoom_t>(11),
        static_cast<dsVideoZoom_t>(-1)
    };
    for (const dsVideoZoom_t zoom : zooms) {
        ON_CALL(*p_dsVideoDeviceHalMock, dsGetDFC(::testing::_, ::testing::_))
            .WillByDefault(::testing::Invoke(
                [zoom](intptr_t, dsVideoZoom_t* value) {
                    *value = zoom;
                    return dsERR_NONE;
                }));
        JsonObject parameters;
        invoke("getZoomSetting", parameters);
    }
    ON_CALL(*p_dsVideoDeviceHalMock, dsGetDFC(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    JsonObject zoomFailure;
    invoke("getZoomSetting", zoomFailure);

    ON_CALL(*p_dsVideoDeviceHalMock, dsSetDFC(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_NONE));
    for (const char* zoom : {
             "NONE", "FULL", "LB_16_9", "LB_14_9", "CCO",
             "PAN_SCAN", "PLATFORM", "16_9_ZOOM",
             "PILLARBOX_4_3", "WIDE_4_3", "invalid"}) {
        JsonObject parameters;
        parameters["zoomSetting"] = zoom;
        invoke("setZoomSetting", parameters);
    }
    ON_CALL(*p_dsVideoDeviceHalMock, dsSetDFC(::testing::_, ::testing::_))
        .WillByDefault(::testing::Return(dsERR_GENERAL));
    JsonObject setZoomFailure;
    setZoomFailure["zoomSetting"] = "FULL";
    invoke("setZoomSetting", setZoomFailure);

    ON_CALL(*p_dsVideoDeviceHalMock, dsGetHDRCapabilities(::testing::_, ::testing::_))
        .WillByDefault(::testing::Invoke([](intptr_t, int* capabilities) {
            *capabilities = 0x7FFFFFFF;
            return dsERR_NONE;
        }));
    JsonObject hdr;
    invoke("getSettopHDRSupport", hdr);
    invoke("getTVHDRCapabilities", hdr);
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

    for (const char* port : {"HDMI0", "HDMI0", "HDMI_ARC0"}) {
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
        EXPECT_EQ(std::string(call.first) == "setAudioDelay",
                  result["success"].Boolean()) << call.first;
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
    JsonObject setDelay;
    setDelay["audioPort"] = "";
    setDelay["audioDelay"] = "10";
    EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
        kDisplaySettingsCallsign, "setAudioDelay",
        setDelay, result));
    JsonObject invalidDelay;
    invalidDelay["audioPort"] = "HDMI0";
    invalidDelay["audioDelay"] = "invalid";
    EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
        kDisplaySettingsCallsign, "setAudioDelay",
        invalidDelay, result));
    invalidDelay["audioDelay"] = "-1";
    EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
        kDisplaySettingsCallsign, "setAudioDelay",
        invalidDelay, result));

    DeactivateAndWait("org.rdk.DeviceSettings");

    JsonObject parameters;
    parameters["audioPort"] = "HDMI0";
    parameters["videoDisplay"] = "HDMI0";
    parameters["videoPort"] = "HDMI0";
    parameters["volumeLevel"] = "50";
    parameters["muted"] = "false";
    parameters["gain"] = "0";
    parameters["audioDelay"] = "10";
    parameters["bassBoost"] = "5";
    parameters["boost"] = "10";
    parameters["level"] = "5";
    parameters["DRCMode"] = "1";
    parameters["MISteeringEnable"] = "true";
    parameters["enhancerlevel"] = "5";
    parameters["intelligentEqualizerMode"] = "1";
    parameters["graphicEqualizerMode"] = "1";
    parameters["mixing"] = "false";
    parameters["mixerBalance"] = "0";
    parameters["lang"] = "eng";
    parameters["ms12AudioProfile"] = "movie";
    parameters["compresionLevel"] = "5";
    parameters["dolbyVolumeMode"] = "false";
    parameters["enable"] = true;
    parameters["encoding"] = "PCM";
    parameters["zoomSetting"] = "FULL";
    parameters["colorDepth"] = "8 Bit";
    parameters["hdr_mode"] = "HDR10";
    parameters["codec"] = "HEVC";
    for (const char* method : {
             "getVolumeLevel", "getMuted", "getGain", "getAudioDelay",
             "getAudioFormat", "getDRCMode", "getMISteering",
             "getBassEnhancer", "getSurroundVirtualizer",
             "getFaderControl", "getAssociatedAudioMixing",
             "getPrimaryLanguage", "getSecondaryLanguage",
             "getVolumeLeveller", "getMS12AudioCompression",
             "getDolbyVolumeMode", "getDialogEnhancement",
             "getIntelligentEqualizerMode", "getGraphicEqualizerMode",
             "getMS12AudioProfile", "getSupportedMS12AudioProfiles",
             "getEnableAudioPort", "getSinkAtmosCapability",
             "getZoomSetting", "getCurrentResolution",
             "getSupportedResolutions", "getPreferredColorDepth",
             "getTVHDRCapabilities", "getCurrentOutputSettings",
             "getDisplayAspectRatio", "getVideoCodecInfo",
             "setVolumeLevel", "setMuted", "setGain", "setAudioDelay",
             "setBassEnhancer", "setSurroundVirtualizer",
             "setVolumeLeveller", "setDRCMode", "setMISteering",
             "setDialogEnhancement", "setIntelligentEqualizerMode",
             "setGraphicEqualizerMode", "setAssociatedAudioMixing",
             "setFaderControl", "setPrimaryLanguage",
             "setSecondaryLanguage", "setMS12AudioProfile",
             "setMS12AudioCompression", "setDolbyVolumeMode",
             "setEnableAudioPort", "setAudioEncoding",
             "setZoomSetting", "setPreferredColorDepth",
             "setForceHDRMode", "setAudioAtmosOutputMode"}) {
        JsonObject unavailableResult;
        EXPECT_EQ(Core::ERROR_NONE, InvokeServiceMethod(
            kDisplaySettingsCallsign, method, parameters,
            unavailableResult));
    }

    ActivateAndWait("org.rdk.DeviceSettings");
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

    Plugin::DisplaySettings* displaySettings =
        Plugin::DisplaySettings::_instance;
    ASSERT_NE(displaySettings, nullptr);
    DisplaySettingsL2TestAccess::TriggerComRpcNotifications(
        *displaySettings);
    WaitForEventDispatch();
}

#endif
