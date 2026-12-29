/**
 * If not stated otherwise in this file or this component's LICENSE
 * file the following copyright and licenses apply:
 *
 * Copyright 2026 RDK Management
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

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <chrono>
#include <condition_variable>
#include <dlfcn.h>
#include <list>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#define private public
#define protected public
#include "DisplaySettings.h"
#undef protected
#undef private

// Thunder mocks
#include "FactoriesImplementation.h"
#include "ServiceMock.h"
#include "ThunderPortability.h"
#include "WorkerPoolImplementation.h"

// DeviceSettings COM-RPC mocks and PowerManager mock from entservices-testframework
#include "DeviceSettingsMock.h"
#include "PowerManagerMock.h"

using ::testing::_;
using ::testing::DoAll;
using ::testing::ElementsAre;
using ::testing::IsEmpty;
using ::testing::NiceMock;
using ::testing::Return;
using ::testing::SetArgReferee;
using ::testing::UnorderedElementsAre;
using namespace WPEFramework;

namespace {

using Audio        = Exchange::IDeviceSettingsAudio;
using AudioPort    = Audio::AudioPortType;
using StereoMode   = Audio::StereoMode;
using VideoDevice  = Exchange::IDeviceSettingsVideoDevice;
using VideoPortApi = Exchange::IDeviceSettingsVideoPort;
using DisplayApi   = Exchange::IDeviceSettingsDisplay;
using VideoPortNotification = VideoPortApi::INotification;
using AudioNotification = Audio::INotification;
using DisplayHotPlugNotification = DisplayApi::IDisplayHDMIHotPlugNotification;
using DisplayNotification = DisplayApi::INotification;
using VideoDeviceNotification = VideoDevice::INotification;
using SurroundMode = VideoPortApi::VideoPortSurroundMode;
using HdmiInApi    = Exchange::IDeviceSettingsHDMIIn;
using HdmiInNotification = HdmiInApi::INotification;
using PortStatusIterator = HdmiInApi::IHDMIInPortConnectionStatusIterator;
using CodecProfile = VideoDevice::VideoCodecProfileSupport;
using CodecIterator = VideoDevice::IDeviceSettingsVideoCodecProfileSupportIterator;
using CodecIteratorImpl = RPC::IteratorType<CodecIterator>;
using Ms12Profile = Audio::MS12AudioProfile;
using Ms12ProfileIterator =
    Audio::IDeviceSettingsAudioMS12AudioProfileIterator;
using Ms12ProfileIteratorImpl = RPC::IteratorType<Ms12ProfileIterator>;
using CodecProfile = VideoDevice::VideoCodecProfileSupport;
using CodecIterator = VideoDevice::IDeviceSettingsVideoCodecProfileSupportIterator;
using CodecIteratorImpl = RPC::IteratorType<CodecIterator>;

const std::string kDsCallsign    = "org.rdk.DeviceSettings";
const std::string kPowerCallsign = "org.rdk.PowerManager";


// Handles returned by the mocked GetAudioPort()/GetVideoPort().
constexpr int32_t kHdmiHandle          = 10;
constexpr int32_t kArcHandle           = 11;
constexpr int32_t kSpeakerHandle       = 12;
constexpr int32_t kSpdifHandle         = 13;
constexpr int32_t kHeadphoneHandle     = 14;
constexpr int32_t kVideoHdmiHandle     = 20;
constexpr int32_t kVideoInternalHandle = 21;
constexpr int32_t kDisplayHdmiHandle   = 40;

const SurroundMode kSurroundDdAndDdPlus = static_cast<SurroundMode>(
    VideoPortApi::DS_VIDEO_PORT_SURROUNDMODE_DD | VideoPortApi::DS_VIDEO_PORT_SURROUNDMODE_DDPLUS);

// DD bit set together with an unrelated vendor bit (0x4), DD+ bit clear.
const SurroundMode kSurroundDdWithVendorBit = static_cast<SurroundMode>(
    VideoPortApi::DS_VIDEO_PORT_SURROUNDMODE_DD | 0x4 );

constexpr uint32_t Bit(StereoMode mode)
{
    return 1u << static_cast<uint32_t>(mode);
}

Exchange::IDeviceSettings::AudioTypeConfigInfo MakeAudioType(AudioPort type, const char* name, uint32_t stereoMask)
{
    Exchange::IDeviceSettings::AudioTypeConfigInfo info;
    info.typeId = static_cast<int32_t>(type);
    info.name = name;
    info.supportedCompressionMask = 0;
    info.supportedEncodingMask = 0;
    info.supportedStereoModeMask = stereoMask;
    return info;
}

Exchange::IDeviceSettings::AudioPortConfigInfo MakeAudioPort(AudioPort type)
{
    Exchange::IDeviceSettings::AudioPortConfigInfo info;
    info.audioPortType = static_cast<int32_t>(type);
    info.audioPortIndex = 0;
    info.connectedVideoPortType = 0;
    info.connectedVideoPortIndex = 0;
    return info;
}

Exchange::IDeviceSettings::VideoPortPortConfig MakeVideoPort(VideoPortApi::VideoPort type)
{
    Exchange::IDeviceSettings::VideoPortPortConfig info;
    info.videoPortType = static_cast<int32_t>(type);
    info.videoPortIndex = 0;
    info.connectedAudioPortType = static_cast<int32_t>(Audio::AUDIO_PORT_TYPE_HDMI);
    info.connectedAudioPortIndex = 0;
    info.defaultResolution = "720p";
    return info;
}

Exchange::IDeviceSettings::VideoPortTypeConfig MakeVideoPortType(VideoPortApi::VideoPort type)
{
    Exchange::IDeviceSettings::VideoPortTypeConfig info {};
    info.typeId = static_cast<int32_t>(type);
    info.name = "HDMI";
    return info;
}

Exchange::IDeviceSettings::VideoPortResolutionConfig MakeVideoPortResolution(
    const char* name, VideoPortApi::VideoResolution pixelResolution)
{
    Exchange::IDeviceSettings::VideoPortResolutionConfig info {};
    info.name = name;
    info.pixelResolution = static_cast<int32_t>(pixelResolution);
    info.aspectRatio = static_cast<int32_t>(VideoPortApi::DS_VIDEO_ASPECT_RATIO_16X9);
    info.stereoScopicMode = static_cast<int32_t>(VideoPortApi::DS_VIDEO_SSMODE_UNKNOWN);
    info.frameRate = static_cast<int32_t>(VideoPortApi::DS_VIDEO_FRAMERATE_60);
    info.interlaced = false;
    return info;
}

} // namespace

class DisplaySettingsL1TestAccess {
public:
    static void InitAudioPorts(WPEFramework::Plugin::DisplaySettings& plugin)
    {
        plugin.InitAudioPorts();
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

    static void StartSadTimer(WPEFramework::Plugin::DisplaySettings& plugin)
    {
        std::lock_guard<std::mutex> lock(plugin.m_callMutex);
        if (!plugin.m_SADDetectionTimer.isActive()) {
            plugin.m_SADDetectionTimer.start(3000);
        }
    }

    static void StartReconnectTimer(
        WPEFramework::Plugin::DisplaySettings& plugin)
    {
        if (!plugin.m_timer.isActive()) {
            plugin.m_timer.start(3000);
        }
    }

    static void ProcessArcInitiation(WPEFramework::Plugin::DisplaySettings& plugin, const JsonObject& parameters)
    {
        plugin.processARCInitiationEvent(parameters);
    }

    static void ArcTermination(WPEFramework::Plugin::DisplaySettings& plugin, const JsonObject& parameters)
    {
        plugin.onARCTerminationEventHandler(parameters);
    }

    static void ShortAudioDescriptor(WPEFramework::Plugin::DisplaySettings& plugin, const JsonObject& parameters)
    {
        plugin.processShortAudioDescriptorEvent(parameters);
    }

    static void SystemAudioMode(WPEFramework::Plugin::DisplaySettings& plugin, const JsonObject& parameters)
    {
        plugin.onSystemAudioModeEventHandler(parameters);
    }

    static void ArcAudioStatus(WPEFramework::Plugin::DisplaySettings& plugin, const JsonObject& parameters)
    {
        plugin.onArcAudioStatusEventHandler(parameters);
    }

    static void AudioDeviceConnected(WPEFramework::Plugin::DisplaySettings& plugin, const JsonObject& parameters)
    {
        plugin.onAudioDeviceConnectedStatusEventHandler(parameters);
    }

    static void AudioDevicePower(WPEFramework::Plugin::DisplaySettings& plugin, const JsonObject& parameters)
    {
        plugin.processAudioDevicePowerStatusEvent(parameters);
    }

    static void CecEnabled(WPEFramework::Plugin::DisplaySettings& plugin, const JsonObject& parameters)
    {
        plugin.onCecEnabledEventHandler(parameters);
    }

    static void CheckSad(WPEFramework::Plugin::DisplaySettings& plugin)
    {
        plugin.checkSADUpdate();
    }

    static void CheckArc(WPEFramework::Plugin::DisplaySettings& plugin)
    {
        plugin.checkArcDeviceConnected();
    }

    static void CheckCec(WPEFramework::Plugin::DisplaySettings& plugin)
    {
        plugin.checkCecEnabledAndNotifyAudioPowerOn();
    }

    static void CheckAudioDetection(WPEFramework::Plugin::DisplaySettings& plugin)
    {
        plugin.checkAudioDeviceDetectionTimer();
    }

    static void CheckAudioPower(WPEFramework::Plugin::DisplaySettings& plugin)
    {
        plugin.checkAudioDevicePowerStatusTimer();
    }

    static void WarmupExpired(WPEFramework::Plugin::DisplaySettings& plugin)
    {
        plugin.onWarmupTimerExpired();
    }

    static void Timer(WPEFramework::Plugin::DisplaySettings& plugin)
    {
        plugin.onTimer();
    }

    static void HdmiHotPlug(
        WPEFramework::Plugin::DisplaySettings& plugin,
        int port, bool connected)
    {
        plugin.OnDSHDMIInEventHotPlug(port, connected);
    }

    static void AudioOutHotPlug(
        WPEFramework::Plugin::DisplaySettings& plugin,
        int portType, bool connected)
    {
        plugin.OnDSAudioOutHotPlug(portType, 0, connected);
    }

    static void StartStateTimers(
        WPEFramework::Plugin::DisplaySettings& plugin)
    {
        std::lock_guard<std::mutex> lock(plugin.m_callMutex);
        if (!plugin.m_timer.isActive()) {
            plugin.m_timer.start(3000);
        }
        if (!plugin.m_AudioDeviceDetectTimer.isActive()) {
            plugin.m_AudioDeviceDetectTimer.start(3000);
        }
        if (!plugin.m_SADDetectionTimer.isActive()) {
            plugin.m_SADDetectionTimer.start(3000);
        }
        if (!plugin.m_ArcDetectionTimer.isActive()) {
            plugin.m_ArcDetectionTimer.start(3000);
        }
        if (!plugin.m_AudioDevicePowerOnStatusTimer.isActive()) {
            plugin.m_AudioDevicePowerOnStatusTimer.start(3000);
        }
        if (!plugin.m_WarmupTimer.isActive()) {
            plugin.m_WarmupTimer.start(3000);
        }
    }

    static void DisableArc(WPEFramework::Plugin::DisplaySettings& plugin)
    {
        plugin.processARCEarcDisabledEvent();
    }

    static bool SetUpArcRouting(WPEFramework::Plugin::DisplaySettings& plugin, bool enabled)
    {
        return plugin.setUpHdmiCecSinkArcRouting(enabled);
    }

    static bool RequestSad(WPEFramework::Plugin::DisplaySettings& plugin)
    {
        return plugin.requestShortAudioDescriptor();
    }

    static bool RequestPowerStatus(WPEFramework::Plugin::DisplaySettings& plugin)
    {
        return plugin.requestAudioDevicePowerStatus();
    }

    static bool RequestAudioStatus(WPEFramework::Plugin::DisplaySettings& plugin)
    {
        return plugin.requestDeviceAudioStatus();
    }

    static bool SendPowerOn(WPEFramework::Plugin::DisplaySettings& plugin)
    {
        return plugin.sendHdmiCecSinkAudioDevicePowerOn();
    }

    static bool SendKey(WPEFramework::Plugin::DisplaySettings& plugin, int key)
    {
        return plugin.sendUserControlPressCommand(key);
    }

    static bool CecEnableStatus(
        WPEFramework::Plugin::DisplaySettings& plugin)
    {
        return plugin.getHdmiCecSinkCecEnableStatus();
    }

    static bool CecAudioDeviceStatus(
        WPEFramework::Plugin::DisplaySettings& plugin)
    {
        return plugin.getHdmiCecSinkAudioDeviceConnectedStatus();
    }

    static uint32_t SubscribeCecEvent(
        WPEFramework::Plugin::DisplaySettings& plugin,
        const char* eventName)
    {
        return plugin.subscribeForHdmiCecSinkEvent(eventName);
    }

    static void ClearCecSubscriptions(
        WPEFramework::Plugin::DisplaySettings& plugin)
    {
        plugin.m_clientRegisteredEventNames.clear();
    }

    static void AddCecSubscription(
        WPEFramework::Plugin::DisplaySettings& plugin,
        const char* eventName)
    {
        plugin.m_clientRegisteredEventNames.emplace_back(eventName);
    }

    static void StopCecAndUnsubscribe(
        WPEFramework::Plugin::DisplaySettings& plugin)
    {
        plugin.stopCecTimeAndUnsubscribeEvent();
    }

    static void QueueMessage(WPEFramework::Plugin::DisplaySettings& plugin,
                            WPEFramework::Plugin::DisplaySettings::msg_t message)
    {
        plugin.sendMsgToQueue(message, nullptr);
    }

    static void RegisterDsEvents(WPEFramework::Plugin::DisplaySettings& plugin)
    {
        plugin.registerDsEventHandlers();
    }

    static void ResolutionNotification(WPEFramework::Plugin::DisplaySettings& plugin)
    {
        plugin.OnDSResolutionPreChange();
        plugin.OnDSResolutionPostChange(1920, 1080);
        plugin.OnDSDisplayHDMIHotPlug(
            static_cast<uint32_t>(DisplayApi::DS_DISPLAY_EVENT_CONNECTED));
        plugin.OnDSDisplayRxSense(
            static_cast<uint32_t>(DisplayApi::DS_DISPLAY_RXSENSE_ON));
        plugin.OnDSDisplayRxSense(
            static_cast<uint32_t>(DisplayApi::DS_DISPLAY_RXSENSE_OFF));
        plugin.connectedVideoDisplaysUpdated(0);
        plugin.connectedVideoDisplaysUpdated(1);
    }

    static void ResolutionChanged(
        WPEFramework::Plugin::DisplaySettings& plugin,
        int width, int height)
    {
        plugin.resolutionChanged(width, height);
    }

    static void StoreVideoResolutions(
        WPEFramework::Plugin::DisplaySettings& plugin,
        VideoPortApi::VideoPort type,
        std::vector<WPEFramework::Plugin::VideoPortResolution> resolutions)
    {
        plugin.storeVideoPortResolutionsForType(type, std::move(resolutions));
    }

    static void SetRequestSadRetrigger(
        WPEFramework::Plugin::DisplaySettings& plugin,
        bool value)
    {
        plugin.m_requestSadRetrigger = value;
    }

    template <typename Notification>
    static void QueryNotification(Notification& notification, uint32_t id)
    {
        void* queried = notification.QueryInterface(id);
        ASSERT_NE(queried, nullptr);
        static_cast<Core::IUnknown*>(queried)->Release();
    }

    static void PowerNotificationCallbacks(
        WPEFramework::Plugin::DisplaySettings& plugin)
    {
        Exchange::IPowerManager::IModeChangedNotification* notification =
            plugin._pwrMgrNotification.baseInterface<
                Exchange::IPowerManager::IModeChangedNotification>();
        ASSERT_NE(notification, nullptr);
        (void)notification->QueryInterface(0);
        notification->OnPowerModeChanged(
            Exchange::IPowerManager::POWER_STATE_STANDBY,
            Exchange::IPowerManager::POWER_STATE_STANDBY);
    }

    static void DispatchJobLifecycle(
        WPEFramework::Plugin::DisplaySettings& plugin)
    {
        Core::ProxyType<Core::IDispatch> job =
            WPEFramework::Plugin::DisplaySettings::DispatchJob::Create(
                &plugin,
                WPEFramework::Plugin::DisplaySettings::EV_VIDEO_FORMAT_UPDATE,
                std::make_tuple(static_cast<uint32_t>(0)));
        ASSERT_TRUE(job.IsValid());
        job->Dispatch();
        job.Release();
    }

    static void InitializeHdmiCecClient(WPEFramework::Plugin::DisplaySettings& plugin)
    {
        const string previousClientCount = std::to_string(
            plugin.m_clientRegisteredEventNames.size());
        plugin.getHdmiCecSinkPlugin();
        EXPECT_EQ(previousClientCount,
                  std::to_string(plugin.m_clientRegisteredEventNames.size()));
        EXPECT_EQ(Core::ERROR_UNAVAILABLE,
                  plugin.subscribeForHdmiCecSinkEvent("unsupportedEvent"));
    }

    static void ArcInitiationEvent(WPEFramework::Plugin::DisplaySettings& plugin,
                                   const JsonObject& parameters)
    {
        plugin.onARCInitiationEventHandler(parameters);
    }

    static void ShortAudioDescriptorEvent(WPEFramework::Plugin::DisplaySettings& plugin,
                                          const JsonObject& parameters)
    {
        plugin.onShortAudioDescriptorEventHandler(parameters);
    }

    static void AudioDevicePowerEvent(WPEFramework::Plugin::DisplaySettings& plugin,
                                      const JsonObject& parameters)
    {
        plugin.onAudioDevicePowerStatusEventHandler(parameters);
    }

    static Core::JSONRPC::Handler* HandlerV2(
        WPEFramework::Plugin::DisplaySettings& plugin)
    {
        return plugin.GetHandler(2);
    }

    static void CloseDeviceSettings(
        WPEFramework::Plugin::DisplaySettings& plugin)
    {
        plugin.Close();
    }

    static void RestoreCachedAudioHandle(
        WPEFramework::Plugin::DisplaySettings& plugin,
        const char* port, int32_t handle)
    {
        std::lock_guard<std::mutex> lock(plugin._configMutex);
        plugin._audioPortHandles[port] = handle;
        plugin._configLoaded.store(true, std::memory_order_release);
    }

    static void RestoreCachedVideoHandle(
        WPEFramework::Plugin::DisplaySettings& plugin,
        const char* port, int32_t handle)
    {
        std::lock_guard<std::mutex> lock(plugin._configMutex);
        plugin._videoPortHandles[port] = handle;
        plugin._configLoaded.store(true, std::memory_order_release);
    }

    static void SetArcState(WPEFramework::Plugin::DisplaySettings& plugin, int value)
    {
        std::lock_guard<std::mutex> lock(plugin.m_AudioDeviceStatesUpdateMutex);
        plugin.m_currentArcRoutingState = value;
    }

    static void SetDeviceConnected(WPEFramework::Plugin::DisplaySettings& plugin, bool value)
    {
        std::lock_guard<std::mutex> lock(plugin.m_AudioDeviceStatesUpdateMutex);
        plugin.m_hdmiInAudioDeviceConnected = value;
    }

    static void SetArcEnabled(WPEFramework::Plugin::DisplaySettings& plugin, bool value)
    {
        std::lock_guard<std::mutex> lock(plugin.m_AudioDeviceStatesUpdateMutex);
        plugin.m_arcEarcAudioEnabled = value;
    }

    static void SetDeviceType(WPEFramework::Plugin::DisplaySettings& plugin, int value)
    {
        std::lock_guard<std::mutex> lock(plugin.m_AudioDeviceStatesUpdateMutex);
        plugin.m_hdmiInAudioDeviceType = value;
    }

    static void SetPowerState(WPEFramework::Plugin::DisplaySettings& plugin,
                              int value)
    {
        plugin.m_hdmiInAudioDevicePowerState = value;
    }

    static void SetCecEnabled(WPEFramework::Plugin::DisplaySettings& plugin,
                              bool value)
    {
        JsonObject parameters;
        parameters["cecEnable"] = value ? "true" : "false";
        plugin.onCecEnabledEventHandler(parameters);
    }

    static void SetDeviceDetected(WPEFramework::Plugin::DisplaySettings& plugin, bool value)
    {
        plugin.m_hdmiCecAudioDeviceDetected = value;
    }

    static void SetSubscribed(WPEFramework::Plugin::DisplaySettings& plugin, bool value)
    {
        plugin.m_subscribed = value;
    }

    static void SetSadState(WPEFramework::Plugin::DisplaySettings& plugin, int value)
    {
        plugin.setAudioDeviceSADState(value);
    }

    static int SadState(WPEFramework::Plugin::DisplaySettings& plugin)
    {
        return plugin.getAudioDeviceSADState();
    }

    static int ArcState(WPEFramework::Plugin::DisplaySettings& plugin)
    {
        return plugin.getCurrentArcRoutingState();
    }

    static int AudioDevicePowerState(WPEFramework::Plugin::DisplaySettings& plugin)
    {
        return plugin.m_hdmiInAudioDevicePowerState;
    }
};

// ---------------------------------------------------------------------------
// Test fixture
//
// DisplaySettings reaches DeviceSettings over COM-RPC through DSHelper. The
// fixture emulates an already active org.rdk.DeviceSettings plugin:
//   - ServiceMock::Register(IPlugin::INotification*) immediately reports the
//     DeviceSettings callsign as activated, so DSHelper calls
//     OnDeviceSettingsActivated() from within Initialize().
//   - ServiceMock::QueryInterface(IDeviceSettings::ID) returns DeviceSettingsMock
//     whose sub-interface mocks (Audio, VideoPort, HDMIIn) each test configures.
//   - PowerManager reports STANDBY so the asynchronous audio port
//     initialisation triggered on activation is a no-op.
// The static DeviceSettings configuration is read when the plugin is
// initialised, so tests adjust the config members before calling InitPlugin().
// ---------------------------------------------------------------------------
class DisplaySettingsAudioTest : public ::testing::Test {
protected:
    Core::ProxyType<Plugin::DisplaySettings> plugin;
    Core::JSONRPC::Handler& handler;
    DECL_CORE_JSONRPC_CONX connection;

    NiceMock<ServiceMock> service;
    NiceMock<FactoriesImplementation> factories;
    Core::ProxyType<WorkerPoolImplementation> workerPool;

    DeviceSettingsMock* dsMock = nullptr;
    DeviceSettingsAudioMock* audioMock = nullptr;
    DeviceSettingsVideoPortMock* videoPortMock = nullptr;
    DeviceSettingsVideoDeviceMock* videoDeviceMock = nullptr;
    DeviceSettingsDisplayMock* displayMock = nullptr;
    DeviceSettingsHDMIInMock* hdmiInMock = nullptr;
    PowerManagerMock* powerMock = nullptr;
    VideoPortNotification* videoPortNotification = nullptr;
    AudioNotification* audioNotification = nullptr;
    DisplayHotPlugNotification* displayHotPlugNotification = nullptr;
    DisplayNotification* displayNotification = nullptr;
    VideoDeviceNotification* videoDeviceNotification = nullptr;
    HdmiInNotification* hdmiInNotification = nullptr;

    // Static DeviceSettings configuration served by GetDeviceSettingConfigs()
    std::vector<Exchange::IDeviceSettings::AudioTypeConfigInfo> audioTypes;
    std::vector<Exchange::IDeviceSettings::AudioPortConfigInfo> audioPorts;
    std::vector<Exchange::IDeviceSettings::VideoPortTypeConfig> videoPortTypes;
    std::vector<Exchange::IDeviceSettings::VideoPortPortConfig> videoPorts;
    std::vector<Exchange::IDeviceSettings::VideoDeviceConfigInfo> videoConfigs;
    std::vector<Exchange::IDeviceSettings::VideoPortResolutionConfig> videoPortResolutions;

    std::mutex powerMutex;
    std::condition_variable powerCv;
    unsigned int powerStateQueries = 0;
    std::mutex resolutionMutex;
    std::condition_variable resolutionCv;
    bool resolutionProcessed = false;
    std::mutex arcMutex;
    std::condition_variable arcCv;
    bool arcPortResolved = false;
    bool initialized = false;
    std::string savedGmockVerbose;

    DisplaySettingsAudioTest()
        : plugin(Core::ProxyType<Plugin::DisplaySettings>::Create())
        , handler(*(plugin))
        , INIT_CONX(1, 0)
    {
    }

    void SetUp() override
    {
        // Every unconfigured sub-interface call emits a warning; keep the CI log readable.
        savedGmockVerbose = ::testing::FLAGS_gmock_verbose;
        ::testing::FLAGS_gmock_verbose = "error";

        PluginHost::IFactories::Assign(&factories);

        workerPool = Core::ProxyType<WorkerPoolImplementation>::Create(2, Core::Thread::DefaultStackSize(), 16);
        Core::IWorkerPool::Assign(&(*workerPool));
        workerPool->Run();

        dsMock = &DeviceSettingsMock::Mock();
        audioMock = &DeviceSettingsAudioMock::Mock();
        videoPortMock = &DeviceSettingsVideoPortMock::Mock();
        videoDeviceMock = &DeviceSettingsVideoDeviceMock::Mock();
        displayMock = &DeviceSettingsDisplayMock::Mock();
        hdmiInMock = &DeviceSettingsHDMIInMock::Mock();
        powerMock = &PowerManagerMock::Mock();

        // STB profile: HDMI0 (+ARC), SPEAKER0, SPDIF0, HEADPHONE0 and a single HDMI video port.
        audioTypes = {
            MakeAudioType(Audio::AUDIO_PORT_TYPE_HDMI, "HDMI", Bit(Audio::AUDIO_STEREO_STEREO) | Bit(Audio::AUDIO_STEREO_SURROUND) | Bit(Audio::AUDIO_STEREO_PASSTHROUGH)),
            MakeAudioType(Audio::AUDIO_PORT_TYPE_HDMIARC, "HDMI_ARC", Bit(Audio::AUDIO_STEREO_STEREO) | Bit(Audio::AUDIO_STEREO_SURROUND) | Bit(Audio::AUDIO_STEREO_PASSTHROUGH)),
            MakeAudioType(Audio::AUDIO_PORT_TYPE_SPDIF, "SPDIF", Bit(Audio::AUDIO_STEREO_STEREO) | Bit(Audio::AUDIO_STEREO_SURROUND) | Bit(Audio::AUDIO_STEREO_PASSTHROUGH)),
            MakeAudioType(Audio::AUDIO_PORT_TYPE_SPEAKER, "SPEAKER", Bit(Audio::AUDIO_STEREO_STEREO)),
            MakeAudioType(Audio::AUDIO_PORT_TYPE_HEADPHONE, "HEADPHONE", Bit(Audio::AUDIO_STEREO_MONO) | Bit(Audio::AUDIO_STEREO_STEREO)),
        };
        audioPorts = {
            MakeAudioPort(Audio::AUDIO_PORT_TYPE_HDMI),
            MakeAudioPort(Audio::AUDIO_PORT_TYPE_HDMIARC),
            MakeAudioPort(Audio::AUDIO_PORT_TYPE_SPEAKER),
            MakeAudioPort(Audio::AUDIO_PORT_TYPE_SPDIF),
            MakeAudioPort(Audio::AUDIO_PORT_TYPE_HEADPHONE),
        };
        videoPortTypes = { MakeVideoPortType(VideoPortApi::DS_VIDEO_PORT_TYPE_HDMI) };
        videoPorts = { MakeVideoPort(VideoPortApi::DS_VIDEO_PORT_TYPE_HDMI) };
        videoConfigs = {
            { 0, 0, static_cast<int32_t>(
                VideoDevice::DS_VIDEO_DEVICE_ZOOM_NONE) }
        };
        videoPortResolutions = {
            MakeVideoPortResolution("480p60", VideoPortApi::DS_VIDEO_PIXELRES_720X480),
            MakeVideoPortResolution("720p60", VideoPortApi::DS_VIDEO_PIXELRES_1280X720),
            MakeVideoPortResolution("1080p60", VideoPortApi::DS_VIDEO_PIXELRES_1920X1080),
        };

        // DSHelper registers an IPlugin::INotification on the shell; report DeviceSettings
        // as already active from inside Register(), as Thunder does.
        ON_CALL(service, Register(::testing::A<PluginHost::IPlugin::INotification*>()))
            .WillByDefault([this](PluginHost::IPlugin::INotification* sink) {
                sink->Activated(kDsCallsign, &service);
            });
        ON_CALL(service, QueryInterface(::testing::Eq(static_cast<uint32_t>(Exchange::IDeviceSettings::ID))))
            .WillByDefault([](const uint32_t) -> void* {
                Exchange::IDeviceSettings* root = DeviceSettingsMock::Get();
                root->AddRef();
                return static_cast<void*>(root);
            });
        ON_CALL(service, QueryInterfaceByCallsign(::testing::Eq(static_cast<uint32_t>(Exchange::IPowerManager::ID)),
                                                  ::testing::Eq(kPowerCallsign)))
            .WillByDefault([](const uint32_t, const std::string&) -> void* {
                Exchange::IPowerManager* power = PowerManagerMock::Get();
                power->AddRef();
                return static_cast<void*>(power);
            });

        // The 2nd query is issued by the worker-pool job queued at activation, so
        // waiting for it guarantees activation processing has completed.
        ON_CALL(*powerMock, GetPowerState(_, _))
            .WillByDefault([this](Exchange::IPowerManager::PowerState& current, Exchange::IPowerManager::PowerState& previous) -> Core::hresult {
                current = Exchange::IPowerManager::POWER_STATE_STANDBY;
                previous = Exchange::IPowerManager::POWER_STATE_ON;
                {
                    std::lock_guard<std::mutex> lock(powerMutex);
                    ++powerStateQueries;
                }
                powerCv.notify_all();
                return Core::ERROR_NONE;
            });

        ON_CALL(*dsMock, GetDeviceSettingConfigs(_))
            .WillByDefault([this](Exchange::IDeviceSettings::DeviceSettingConfigs& configs) -> Core::hresult {
                configs.audioTypes = audioTypes;
                configs.audioPorts = audioPorts;
                configs.videoPortTypes = videoPortTypes;
                configs.videoPorts = videoPorts;
                configs.videoConfigs = videoConfigs;
                configs.videoPortResolutions = videoPortResolutions;
                return Core::ERROR_NONE;
            });
        ON_CALL(*audioMock, GetAudioPort(_, _, _))
            .WillByDefault([](const AudioPort type, const int32_t, int32_t& handle) -> Core::hresult {
                switch (type) {
                case Audio::AUDIO_PORT_TYPE_HDMI:      handle = kHdmiHandle;      break;
                case Audio::AUDIO_PORT_TYPE_HDMIARC:   handle = kArcHandle;       break;
                case Audio::AUDIO_PORT_TYPE_SPEAKER:   handle = kSpeakerHandle;   break;
                case Audio::AUDIO_PORT_TYPE_SPDIF:     handle = kSpdifHandle;     break;
                case Audio::AUDIO_PORT_TYPE_HEADPHONE: handle = kHeadphoneHandle; break;
                default: return Core::ERROR_GENERAL;
                }
                return Core::ERROR_NONE;
            });
        ON_CALL(*videoPortMock, GetVideoPort(_, _, _))
            .WillByDefault([](const VideoPortApi::VideoPort type, const int32_t, int32_t& handle) -> Core::hresult {
                switch (type) {
                case VideoPortApi::DS_VIDEO_PORT_TYPE_HDMI:     handle = kVideoHdmiHandle;     break;
                case VideoPortApi::DS_VIDEO_PORT_TYPE_INTERNAL: handle = kVideoInternalHandle; break;
                default: return Core::ERROR_GENERAL;
                }
                return Core::ERROR_NONE;
            });
        ON_CALL(*videoDeviceMock, GetVideoDeviceHandle(_, _))
            .WillByDefault(DoAll(SetArgReferee<1>(30), Return(Core::ERROR_NONE)));
        ON_CALL(*displayMock, GetDisplay(_, _, _))
            .WillByDefault(DoAll(SetArgReferee<2>(40), Return(Core::ERROR_NONE)));
        ON_CALL(*audioMock, GetAudioEnablePersist(_, _, _))
            .WillByDefault(DoAll(SetArgReferee<1>(true), Return(Core::ERROR_NONE)));
        ON_CALL(*audioMock, IsAudioOutputConnected(_, _))
            .WillByDefault(DoAll(SetArgReferee<1>(true), Return(Core::ERROR_NONE)));
        ON_CALL(*audioMock, IsAudioPortEnabled(_, _))
            .WillByDefault(DoAll(SetArgReferee<1>(true), Return(Core::ERROR_NONE)));
        ON_CALL(*videoPortMock, Register(_, _))
            .WillByDefault([this](const string&, VideoPortNotification* notification) {
                videoPortNotification = notification;
                return Core::ERROR_NONE;
            });
        ON_CALL(*audioMock, Register(_, _))
            .WillByDefault([this](const string&, AudioNotification* notification) {
                audioNotification = notification;
                return Core::ERROR_NONE;
            });
        ON_CALL(*displayMock,
                Register(_, ::testing::A<DisplayHotPlugNotification*>()))
            .WillByDefault([this](const string&, DisplayHotPlugNotification* notification) {
                displayHotPlugNotification = notification;
                return Core::ERROR_NONE;
            });
        ON_CALL(*displayMock,
                Register(_, ::testing::A<DisplayNotification*>()))
            .WillByDefault([this](const string&, DisplayNotification* notification) {
                displayNotification = notification;
                return Core::ERROR_NONE;
            });
        ON_CALL(*videoDeviceMock, Register(_, _))
            .WillByDefault([this](const string&, VideoDeviceNotification* notification) {
                videoDeviceNotification = notification;
                return Core::ERROR_NONE;
            });
        ON_CALL(*hdmiInMock, Register(_, _))
            .WillByDefault([this](const string&, HdmiInNotification* notification) {
                hdmiInNotification = notification;
                return Core::ERROR_NONE;
            });

        // Connected HDMI display with Dolby Digital surround unless a test says otherwise.
        SetHdmiConnected(true);
        SetSurroundMode(VideoPortApi::DS_VIDEO_PORT_SURROUNDMODE_DD);
    }

    void TearDown() override
    {
        workerPool->Stop();

        if (initialized) {
            plugin->Deinitialize(&service);
            initialized = false;
        }

        DeviceSettingsMock::Delete();
        PowerManagerMock::Delete();

        Core::IWorkerPool::Assign(nullptr);
        workerPool.Release();
        PluginHost::IFactories::Assign(nullptr);

        ::testing::FLAGS_gmock_verbose = savedGmockVerbose;
    }

    // ------------------------------------------------------------------
    // Configuration helpers
    // ------------------------------------------------------------------
    void SetAudioTypeMask(AudioPort type, uint32_t mask)
    {
        for (auto& entry : audioTypes) {
            if (entry.typeId == static_cast<int32_t>(type)) {
                entry.supportedStereoModeMask = mask;
            }
        }
    }

    void RemoveAudioType(AudioPort type)
    {
        for (auto it = audioTypes.begin(); it != audioTypes.end(); ++it) {
            if (it->typeId == static_cast<int32_t>(type)) {
                audioTypes.erase(it);
                return;
            }
        }
    }

    void RemoveAudioPort(AudioPort type)
    {
        audioPorts.erase(
            std::remove_if(audioPorts.begin(), audioPorts.end(),
                [type](const Exchange::IDeviceSettings::AudioPortConfigInfo& entry) {
                    return entry.audioPortType == static_cast<int32_t>(type);
                }),
            audioPorts.end());
    }

    void SetHdmiConnected(bool connected)
    {
        ON_CALL(*videoPortMock, IsVideoPortDisplayConnected(kVideoHdmiHandle, _))
            .WillByDefault(DoAll(SetArgReferee<1>(connected), Return(Core::ERROR_NONE)));
    }

    void SetInternalConnected(bool connected)
    {
        ON_CALL(*videoPortMock, IsVideoPortDisplayConnected(kVideoInternalHandle, _))
            .WillByDefault(DoAll(SetArgReferee<1>(connected), Return(Core::ERROR_NONE)));
    }

    void SetSurroundMode(SurroundMode mode)
    {
        ON_CALL(*videoPortMock, GetVideoPortDisplaySurroundMode(kVideoHdmiHandle, _))
            .WillByDefault(DoAll(SetArgReferee<1>(mode), Return(Core::ERROR_NONE)));
    }

    void SetStereoMode(int32_t handle, StereoMode mode)
    {
        ON_CALL(*audioMock, GetStereoMode(handle, _, _))
            .WillByDefault(DoAll(SetArgReferee<1>(mode), Return(Core::ERROR_NONE)));
    }

    void SetStereoAuto(int32_t handle, int32_t autoMode)
    {
        ON_CALL(*audioMock, GetStereoAuto(handle, _))
            .WillByDefault(DoAll(SetArgReferee<1>(autoMode), Return(Core::ERROR_NONE)));
    }

    // HDMI_ARC0 is connected when the HDMI-In port returned by GetAudioHDMIARCPortId() is connected.
    void SetArcConnected(bool connected)
    {
        ON_CALL(*audioMock, GetAudioHDMIARCPortId(kArcHandle, _))
            .WillByDefault(DoAll(SetArgReferee<1>(1), Return(Core::ERROR_NONE)));
        ON_CALL(*hdmiInMock, GetHDMIInStatus(_, _))
            .WillByDefault([connected](HdmiInApi::HDMIInStatus&, PortStatusIterator*& iterator) -> Core::hresult {
                std::list<HdmiInApi::HDMIPortConnectionStatus> ports { { false }, { connected } };
                iterator = Core::Service<RPC::IteratorType<PortStatusIterator>>::Create<PortStatusIterator>(ports);
                return Core::ERROR_NONE;
            });
    }

    void SetHeadphoneConnected(bool connected)
    {
        ON_CALL(*audioMock, IsAudioOutputConnected(kHeadphoneHandle, _))
            .WillByDefault(DoAll(SetArgReferee<1>(connected), Return(Core::ERROR_NONE)));
    }

    // ------------------------------------------------------------------
    // Plugin life cycle
    // ------------------------------------------------------------------
    void InitPlugin()
    {
        ASSERT_EQ(std::string(), plugin->Initialize(&service));
        initialized = true;

        std::unique_lock<std::mutex> lock(powerMutex);
        ASSERT_TRUE(powerCv.wait_for(lock, std::chrono::milliseconds(5000), [this] { return powerStateQueries >= 2; }))
            << "DeviceSettings activation was not processed";
    }

    template <typename Predicate>
    bool WaitUntil(Predicate predicate, std::chrono::milliseconds timeout)
    {
        const auto deadline = std::chrono::steady_clock::now() + timeout;
        while (!predicate() && std::chrono::steady_clock::now() < deadline) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        return predicate();
    }

    // ------------------------------------------------------------------
    // JSON-RPC helpers
    // ------------------------------------------------------------------
    std::string Call(const std::string& method, const std::string& params)
    {
        std::string response;
        EXPECT_EQ(Core::ERROR_NONE, handler.Invoke(connection, method, params, response)) << response;
        return response;
    }

    std::string CallV2(const std::string& method, const std::string& params)
    {
        std::string response;
        Core::JSONRPC::Handler* version2Handler =
            DisplaySettingsL1TestAccess::HandlerV2(*plugin);
        EXPECT_NE(version2Handler, nullptr);
        if (version2Handler == nullptr) {
            return response;
        }
        EXPECT_EQ(Core::ERROR_NONE,
            version2Handler->Invoke(connection, method, params, response)) << response;
        return response;
    }

    std::vector<std::string> SupportedModes(const std::string& params = "{}")
    {
        const std::string response = Call("getSupportedAudioModes", params);
        JsonObject json;
        EXPECT_TRUE(json.FromString(response)) << response;
        EXPECT_TRUE(json["success"].Boolean()) << response;

        std::vector<std::string> modes;
        const JsonArray list = json["supportedAudioModes"].Array();
        for (uint32_t i = 0; i < list.Length(); ++i) {
            modes.push_back(list[i].String());
        }
        return modes;
    }

    std::string SoundMode(const std::string& params = "{}")
    {
        const std::string response = Call("getSoundMode", params);
        JsonObject json;
        EXPECT_TRUE(json.FromString(response)) << response;
        EXPECT_TRUE(json["success"].Boolean()) << response;
        return json["soundMode"].String();
    }
};

// ===========================================================================
// Registration
// ===========================================================================

TEST_F(DisplaySettingsAudioTest, Methods_AreRegistered)
{
    EXPECT_EQ(Core::ERROR_NONE, handler.Exists(_T("getSupportedAudioModes")));
    EXPECT_EQ(Core::ERROR_NONE, handler.Exists(_T("getSoundMode")));
}

TEST_F(DisplaySettingsAudioTest, Activation_RegistersAllDeviceSettingsNotifications)
{
    EXPECT_CALL(*videoPortMock,
        Register("DisplaySettings", &plugin->_DSVideoPortNotification));
    EXPECT_CALL(*audioMock,
        Register("DisplaySettings", &plugin->_DSAudioNotification));
    EXPECT_CALL(*displayMock,
        Register("DisplaySettings",
            ::testing::TypedEq<Exchange::IDeviceSettingsDisplay::IDisplayHDMIHotPlugNotification*>(
                &plugin->_DSDisplayHotPlugNotification)));
    EXPECT_CALL(*displayMock,
        Register("DisplaySettings",
            ::testing::TypedEq<Exchange::IDeviceSettingsDisplay::INotification*>(
                &plugin->_DSDisplayNotification)));
    EXPECT_CALL(*videoDeviceMock,
        Register("DisplaySettings", &plugin->_DSVideoDeviceNotification));
    EXPECT_CALL(*hdmiInMock,
        Register("DisplaySettings", &plugin->_DSHDMIInNotification));

    InitPlugin();
}

TEST_F(DisplaySettingsAudioTest, DeviceSettingsActivationInitializesAudioPortsWhenOn)
{
    std::mutex initMutex;
    std::condition_variable initCv;
    size_t initCalls = 0;
    ON_CALL(*audioMock, GetAudioEnablePersist(_, _, _))
        .WillByDefault([&](const int32_t, bool&, std::string&) {
            {
                std::lock_guard<std::mutex> lock(initMutex);
                ++initCalls;
            }
            initCv.notify_all();
            return Core::ERROR_NONE;
        });
    ON_CALL(*powerMock, GetPowerState(_, _))
        .WillByDefault([this](Exchange::IPowerManager::PowerState& current,
                              Exchange::IPowerManager::PowerState& previous) {
            current = Exchange::IPowerManager::POWER_STATE_ON;
            previous = Exchange::IPowerManager::POWER_STATE_STANDBY;
            {
                std::lock_guard<std::mutex> lock(powerMutex);
                ++powerStateQueries;
            }
            powerCv.notify_all();
            return Core::ERROR_NONE;
        });
    InitPlugin();

    std::unique_lock<std::mutex> lock(initMutex);
    EXPECT_TRUE(initCv.wait_for(
        lock, std::chrono::seconds(2),
        [&] {
            return initCalls >= audioPorts.size();
        }));
}

TEST_F(DisplaySettingsAudioTest, DeviceSettingsEvents_AreForwardedByNotificationDelegates)
{
    ON_CALL(*audioMock, GetAudioHDMIARCPortId(kArcHandle, _))
        .WillByDefault([this](const int32_t, int32_t& portId) {
            portId = 1;
            {
                std::lock_guard<std::mutex> lock(arcMutex);
                arcPortResolved = true;
            }
            arcCv.notify_all();
            return Core::ERROR_NONE;
        });

    InitPlugin();
    ASSERT_NE(videoPortNotification, nullptr);
    ASSERT_NE(audioNotification, nullptr);
    ASSERT_NE(displayHotPlugNotification, nullptr);
    ASSERT_NE(displayNotification, nullptr);
    ASSERT_NE(videoDeviceNotification, nullptr);
    ASSERT_NE(hdmiInNotification, nullptr);

    EXPECT_CALL(*videoPortMock, IsVideoPortDisplayConnected(kVideoHdmiHandle, _))
        .WillRepeatedly([this](const int32_t, bool& connected) {
            connected = true;
            {
                std::lock_guard<std::mutex> lock(resolutionMutex);
                resolutionProcessed = true;
            }
            resolutionCv.notify_all();
            return Core::ERROR_NONE;
        });
    ON_CALL(*videoPortMock, GetVideoPortResolution(kVideoHdmiHandle, _, _))
        .WillByDefault(DoAll(
            [](const int32_t, VideoPortApi::VideoPortResolution& resolution, const bool) {
                resolution.name = "1080p";
                resolution.pixelResolution = VideoPortApi::VideoResolution::DS_VIDEO_PIXELRES_1920X1080;
            },
            Return(Core::ERROR_NONE)));

    VideoPortApi::ResolutionChange resolutionChange;
    resolutionChange.width = 1920;
    resolutionChange.height = 1080;
    videoPortNotification->OnResolutionPreChange(resolutionChange);
    videoPortNotification->OnResolutionPostChange(resolutionChange);

    {
        std::unique_lock<std::mutex> lock(resolutionMutex);
        EXPECT_TRUE(resolutionCv.wait_for(
            lock, std::chrono::milliseconds(1000), [&] { return resolutionProcessed; }))
            << "The asynchronous resolution event was not dispatched";
    }

    videoPortNotification->OnVideoFormatUpdate(
        static_cast<VideoPortApi::HDRStandard>(0));
    audioNotification->OnAudioOutHotPlug(
        Audio::AUDIO_PORT_TYPE_HDMIARC, 0, true);
    audioNotification->OnAudioOutHotPlug(
        Audio::AUDIO_PORT_TYPE_HDMIARC, 0, false);
    audioNotification->OnAudioFormatUpdate(
        static_cast<Audio::AudioFormat>(0));
    audioNotification->OnDolbyAtmosCapabilitiesChanged(
        static_cast<Audio::DolbyAtmosCapability>(0), true);
    audioNotification->OnDolbyAtmosCapabilitiesChanged(
        static_cast<Audio::DolbyAtmosCapability>(0), false);
    audioNotification->OnAudioPortStateChanged(
        Audio::AudioPortState::AUDIO_PORT_STATE_INITIALIZED);
    audioNotification->OnAudioPortStateChanged(
        static_cast<Audio::AudioPortState>(1));
    audioNotification->OnAssociatedAudioMixingChanged(true);
    audioNotification->OnAudioFaderControlChanged(25);
    audioNotification->OnAudioPrimaryLanguageChanged("eng");
    audioNotification->OnAudioSecondaryLanguageChanged("spa");
    displayHotPlugNotification->OnDisplayHDMIHotPlug(
        static_cast<DisplayApi::DisplayEvent>(0));
    displayHotPlugNotification->OnDisplayHDMIHotPlug(
        static_cast<DisplayApi::DisplayEvent>(1));
    displayNotification->OnDisplayRxSense(
        static_cast<DisplayApi::DisplayEvent>(0));
    displayNotification->OnDisplayRxSense(
        static_cast<DisplayApi::DisplayEvent>(1));
    videoDeviceNotification->OnZoomSettingsChanged(
        static_cast<VideoDevice::VideoZoom>(0));
    videoDeviceNotification->OnZoomSettingsChanged(
        static_cast<VideoDevice::VideoZoom>(1));

    {
        std::unique_lock<std::mutex> lock(arcMutex);
        EXPECT_TRUE(arcCv.wait_for(
            lock, std::chrono::milliseconds(1000), [&] { return arcPortResolved; }))
            << "The audio-port initialization event was not dispatched";
    }

    hdmiInNotification->OnHDMIInEventHotPlug(
        static_cast<HdmiInApi::HDMIInPort>(1), true);
    hdmiInNotification->OnHDMIInEventHotPlug(
        static_cast<HdmiInApi::HDMIInPort>(1), false);
}

TEST_F(DisplaySettingsAudioTest, CecAndArcHelpersCoverUnavailableAndTimerPaths)
{
    InitPlugin();

    DisplaySettingsL1TestAccess::RegisterDsEvents(*plugin);
    EXPECT_FALSE(DisplaySettingsL1TestAccess::SetUpArcRouting(*plugin, true));
    EXPECT_FALSE(DisplaySettingsL1TestAccess::SetUpArcRouting(*plugin, false));
    EXPECT_FALSE(DisplaySettingsL1TestAccess::RequestSad(*plugin));
    EXPECT_FALSE(DisplaySettingsL1TestAccess::RequestPowerStatus(*plugin));
    EXPECT_FALSE(DisplaySettingsL1TestAccess::RequestAudioStatus(*plugin));
    EXPECT_FALSE(DisplaySettingsL1TestAccess::SendPowerOn(*plugin));
    EXPECT_FALSE(DisplaySettingsL1TestAccess::SendKey(*plugin, 67));

    DisplaySettingsL1TestAccess::Timer(*plugin);
    DisplaySettingsL1TestAccess::WarmupExpired(*plugin);
    DisplaySettingsL1TestAccess::CheckCec(*plugin);
    DisplaySettingsL1TestAccess::CheckAudioDetection(*plugin);
    DisplaySettingsL1TestAccess::CheckAudioPower(*plugin);
    DisplaySettingsL1TestAccess::DisableArc(*plugin);

    DisplaySettingsL1TestAccess::SetSubscribed(*plugin, true);
    DisplaySettingsL1TestAccess::SetDeviceDetected(*plugin, true);
    DisplaySettingsL1TestAccess::CheckAudioDetection(*plugin);
    DisplaySettingsL1TestAccess::CheckAudioPower(*plugin);
    DisplaySettingsL1TestAccess::CheckCec(*plugin);
    DisplaySettingsL1TestAccess::Timer(*plugin);
}

TEST_F(DisplaySettingsAudioTest, CecHelperCoversActivatedHdmiCecSinkPath)
{
    InitPlugin();

    ON_CALL(service, State())
        .WillByDefault(Return(PluginHost::IShell::state::ACTIVATED));
    ON_CALL(service, QueryInterfaceByCallsign(
        ::testing::Eq(static_cast<uint32_t>(PluginHost::IShell::ID)),
        ::testing::Eq(std::string("org.rdk.HdmiCecSink"))))
        .WillByDefault(Return(static_cast<void*>(&service)));

    DisplaySettingsL1TestAccess::InitializeHdmiCecClient(*plugin);
    DisplaySettingsL1TestAccess::SetUpArcRouting(*plugin, true);
    DisplaySettingsL1TestAccess::SetUpArcRouting(*plugin, false);
    DisplaySettingsL1TestAccess::RequestSad(*plugin);
    DisplaySettingsL1TestAccess::RequestPowerStatus(*plugin);
    DisplaySettingsL1TestAccess::RequestAudioStatus(*plugin);
    EXPECT_FALSE(DisplaySettingsL1TestAccess::SendPowerOn(*plugin));
    DisplaySettingsL1TestAccess::SendKey(*plugin, 67);
}

TEST_F(DisplaySettingsAudioTest, CecActiveClientCoversStatusSubscriptionAndInitBranches)
{
    ON_CALL(service, State())
        .WillByDefault(Return(PluginHost::IShell::state::ACTIVATED));
    ON_CALL(service, QueryInterfaceByCallsign(
        ::testing::Eq(static_cast<uint32_t>(PluginHost::IShell::ID)),
        ::testing::Eq(std::string("org.rdk.HdmiCecSink"))))
        .WillByDefault(Return(static_cast<void*>(&service)));

    audioPorts = {
        MakeAudioPort(Audio::AUDIO_PORT_TYPE_HDMIARC),
    };
    ON_CALL(*audioMock, GetAudioEnablePersist(_, _, _))
        .WillByDefault(DoAll(SetArgReferee<1>(true),
                             Return(Core::ERROR_NONE)));
    ON_CALL(*audioMock, GetAudioHDMIARCPortId(_, _))
        .WillByDefault(DoAll(SetArgReferee<1>(1),
                             Return(Core::ERROR_NONE)));
    ON_CALL(*audioMock, GetAudioEnablePersist(kArcHandle, _, _))
        .WillByDefault(DoAll(SetArgReferee<1>(false),
                             Return(Core::ERROR_GENERAL)));
    InitPlugin();

    EXPECT_FALSE(DisplaySettingsL1TestAccess::CecEnableStatus(*plugin));
    EXPECT_FALSE(DisplaySettingsL1TestAccess::CecAudioDeviceStatus(*plugin));
    EXPECT_FALSE(DisplaySettingsL1TestAccess::SetUpArcRouting(*plugin, true));
    EXPECT_FALSE(DisplaySettingsL1TestAccess::SetUpArcRouting(*plugin, false));
    EXPECT_FALSE(DisplaySettingsL1TestAccess::RequestSad(*plugin));
    EXPECT_FALSE(DisplaySettingsL1TestAccess::RequestPowerStatus(*plugin));
    EXPECT_FALSE(DisplaySettingsL1TestAccess::RequestAudioStatus(*plugin));
    EXPECT_FALSE(DisplaySettingsL1TestAccess::SendPowerOn(*plugin));
    EXPECT_FALSE(DisplaySettingsL1TestAccess::SendKey(*plugin, 67));

    for (const char* event : {
             "arcInitiationEvent",
             "arcTerminationEvent",
             "shortAudiodescriptorEvent",
             "setSystemAudioModeEvent",
             "reportAudioDeviceConnectedStatus",
             "reportCecEnabledEvent",
             "reportAudioDevicePowerStatus",
             "reportAudioStatusEvent"}) {
        (void)DisplaySettingsL1TestAccess::SubscribeCecEvent(*plugin, event);
        DisplaySettingsL1TestAccess::ClearCecSubscriptions(*plugin);
    }
    EXPECT_EQ(Core::ERROR_UNAVAILABLE,
              DisplaySettingsL1TestAccess::SubscribeCecEvent(
                  *plugin, "unsupportedEvent"));

    DisplaySettingsL1TestAccess::SetSubscribed(*plugin, true);
    DisplaySettingsL1TestAccess::SetDeviceDetected(*plugin, true);
    DisplaySettingsL1TestAccess::StartStateTimers(*plugin);
    DisplaySettingsL1TestAccess::InitAudioPorts(*plugin);
    DisplaySettingsL1TestAccess::Timer(*plugin);
    DisplaySettingsL1TestAccess::WarmupExpired(*plugin);
    DisplaySettingsL1TestAccess::CheckCec(*plugin);

    DisplaySettingsL1TestAccess::SetSubscribed(*plugin, false);
    DisplaySettingsL1TestAccess::SetDeviceDetected(*plugin, false);
    DisplaySettingsL1TestAccess::Timer(*plugin);
    DisplaySettingsL1TestAccess::CheckAudioDetection(*plugin);
    DisplaySettingsL1TestAccess::CheckAudioPower(*plugin);
    DisplaySettingsL1TestAccess::ClearCecSubscriptions(*plugin);
}

TEST_F(DisplaySettingsAudioTest, ArcInitiationCoversMissingFailureAndSuccessPaths)
{
    InitPlugin();

    JsonObject parameters;
    DisplaySettingsL1TestAccess::ProcessArcInitiation(*plugin, parameters);

    JsonObject systemAudioMode;
    systemAudioMode["audioMode"] = "On";
    DisplaySettingsL1TestAccess::SystemAudioMode(*plugin, systemAudioMode);
    DisplaySettingsL1TestAccess::SetSadState(
        *plugin, Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UNKNOWN);
    parameters["status"] = "failure";
    DisplaySettingsL1TestAccess::ProcessArcInitiation(*plugin, parameters);

    ON_CALL(*audioMock, GetStereoMode(kArcHandle, _, false))
        .WillByDefault(DoAll(
            SetArgReferee<1>(Audio::AUDIO_STEREO_PASSTHROUGH),
            Return(Core::ERROR_NONE)));
    ON_CALL(*audioMock, GetStereoAuto(kArcHandle, _))
        .WillByDefault(DoAll(SetArgReferee<1>(1), Return(Core::ERROR_NONE)));

    DisplaySettingsL1TestAccess::SetArcState(
        *plugin, Plugin::DisplaySettings::ARC_STATE_ARC_TERMINATED);
    DisplaySettingsL1TestAccess::SetDeviceConnected(*plugin, false);
    DisplaySettingsL1TestAccess::SetArcEnabled(*plugin, false);
    parameters["status"] = "success";
    DisplaySettingsL1TestAccess::ProcessArcInitiation(*plugin, parameters);

    EXPECT_EQ(Plugin::DisplaySettings::AUDIO_DEVICE_SAD_REQUESTED,
              DisplaySettingsL1TestAccess::SadState(*plugin));
    EXPECT_EQ(Plugin::DisplaySettings::ARC_STATE_ARC_INITIATED,
              DisplaySettingsL1TestAccess::ArcState(*plugin));
}

TEST_F(DisplaySettingsAudioTest, ArcTerminationCoversConnectedAndMissingStatusPaths)
{
    InitPlugin();

    DisplaySettingsL1TestAccess::SetArcState(
        *plugin, Plugin::DisplaySettings::ARC_STATE_ARC_INITIATED);
    DisplaySettingsL1TestAccess::SetDeviceConnected(*plugin, true);

    JsonObject parameters;
    DisplaySettingsL1TestAccess::ArcTermination(*plugin, parameters);

    DisplaySettingsL1TestAccess::SetArcState(
        *plugin, Plugin::DisplaySettings::ARC_STATE_ARC_INITIATED);
    DisplaySettingsL1TestAccess::SetDeviceConnected(*plugin, true);
    parameters["status"] = "success";
    DisplaySettingsL1TestAccess::ArcTermination(*plugin, parameters);

    DisplaySettingsL1TestAccess::SetArcState(
        *plugin, Plugin::DisplaySettings::ARC_STATE_ARC_INITIATED);
    parameters["status"] = "failure";
    DisplaySettingsL1TestAccess::ArcTermination(*plugin, parameters);
}

TEST_F(DisplaySettingsAudioTest, ShortAudioDescriptorCoversInvalidAndReceivedPaths)
{
    InitPlugin();

    JsonObject parameters;
    DisplaySettingsL1TestAccess::ShortAudioDescriptor(*plugin, parameters);

    DisplaySettingsL1TestAccess::SetSadState(
        *plugin, Plugin::DisplaySettings::AUDIO_DEVICE_SAD_REQUESTED);
    JsonArray descriptors;
    descriptors.Add(0x107);
    descriptors.Add(0x106);
    parameters["shortAudioDescriptor"] = descriptors;
    DisplaySettingsL1TestAccess::SetArcState(
        *plugin, Plugin::DisplaySettings::ARC_STATE_ARC_INITIATED);
    DisplaySettingsL1TestAccess::ShortAudioDescriptor(*plugin, parameters);
}

TEST_F(DisplaySettingsAudioTest, CECEventHandlersCoverValidAndInvalidPayloads)
{
    InitPlugin();

    JsonObject systemMode;
    DisplaySettingsL1TestAccess::SystemAudioMode(*plugin, systemMode);
    systemMode["audioMode"] = "On";
    DisplaySettingsL1TestAccess::SystemAudioMode(*plugin, systemMode);
    systemMode["audioMode"] = "Off";
    DisplaySettingsL1TestAccess::SetDeviceConnected(*plugin, true);
    DisplaySettingsL1TestAccess::SystemAudioMode(*plugin, systemMode);
    systemMode["audioMode"] = "invalid";
    DisplaySettingsL1TestAccess::SystemAudioMode(*plugin, systemMode);

    JsonObject arcAudioStatus;
    DisplaySettingsL1TestAccess::ArcAudioStatus(*plugin, arcAudioStatus);
    arcAudioStatus["muteStatus"] = "invalid";
    arcAudioStatus["volumeLevel"] = "50";
    DisplaySettingsL1TestAccess::ArcAudioStatus(*plugin, arcAudioStatus);
    arcAudioStatus["muteStatus"] = "1";
    arcAudioStatus["volumeLevel"] = "50";
    DisplaySettingsL1TestAccess::ArcAudioStatus(*plugin, arcAudioStatus);
    arcAudioStatus["muteStatus"] = "0";
    arcAudioStatus["volumeLevel"] = "101";
    DisplaySettingsL1TestAccess::ArcAudioStatus(*plugin, arcAudioStatus);

    JsonObject cec;
    cec["cecEnable"] = "true";
    DisplaySettingsL1TestAccess::CecEnabled(*plugin, cec);
    DisplaySettingsL1TestAccess::SetDeviceConnected(*plugin, true);
    cec["cecEnable"] = "false";
    DisplaySettingsL1TestAccess::CecEnabled(*plugin, cec);
}

TEST_F(DisplaySettingsAudioTest, AudioDeviceEventsCoverConnectionAndPowerStates)
{
    InitPlugin();

    JsonObject connected;
    connected["audioDeviceConnected"] = "true";
    DisplaySettingsL1TestAccess::AudioDeviceConnected(*plugin, connected);

    DisplaySettingsL1TestAccess::SetDeviceConnected(*plugin, true);
    DisplaySettingsL1TestAccess::SetArcState(
        *plugin, Plugin::DisplaySettings::ARC_STATE_ARC_INITIATED);
    connected["audioDeviceConnected"] = "false";
    DisplaySettingsL1TestAccess::AudioDeviceConnected(*plugin, connected);

    ON_CALL(*audioMock, GetSupportedARCTypes(kArcHandle, _))
        .WillByDefault(DoAll(
            SetArgReferee<1>(static_cast<int32_t>(
                Audio::AudioARCType::AUDIO_ARCTYPE_EARC)),
            Return(Core::ERROR_NONE)));

    JsonObject power;
    power["powerStatus"] = "invalid";
    DisplaySettingsL1TestAccess::AudioDevicePower(*plugin, power);
    for (const char* status : {"0", "1", "2"}) {
        power["powerStatus"] = status;
        DisplaySettingsL1TestAccess::SetDeviceConnected(*plugin, false);
        DisplaySettingsL1TestAccess::AudioDevicePower(*plugin, power);
    }
}

TEST_F(DisplaySettingsAudioTest, ArcTimersAndSadStateMachineCoverRetryBranches)
{
    InitPlugin();

    DisplaySettingsL1TestAccess::SetDeviceConnected(*plugin, true);
    DisplaySettingsL1TestAccess::SetArcEnabled(*plugin, false);
    DisplaySettingsL1TestAccess::SetSadState(
        *plugin, Plugin::DisplaySettings::AUDIO_DEVICE_SAD_RECEIVED);
    ON_CALL(*audioMock, GetStereoAuto(kArcHandle, _))
        .WillByDefault(DoAll(SetArgReferee<1>(0), Return(Core::ERROR_NONE)));
    ON_CALL(*audioMock, GetStereoMode(kArcHandle, _, false))
        .WillByDefault(DoAll(
            SetArgReferee<1>(Audio::AUDIO_STEREO_STEREO),
            Return(Core::ERROR_NONE)));
    DisplaySettingsL1TestAccess::CheckSad(*plugin);

    DisplaySettingsL1TestAccess::SetArcEnabled(*plugin, false);
    DisplaySettingsL1TestAccess::SetSadState(
        *plugin, Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UNKNOWN);
    DisplaySettingsL1TestAccess::CheckSad(*plugin);
    DisplaySettingsL1TestAccess::CheckSad(*plugin);

    ON_CALL(*audioMock, GetSupportedARCTypes(kArcHandle, _))
        .WillByDefault(DoAll(
            SetArgReferee<1>(static_cast<int32_t>(
                Audio::AudioARCType::AUDIO_ARCTYPE_EARC)),
            Return(Core::ERROR_NONE)));
    DisplaySettingsL1TestAccess::SetDeviceConnected(*plugin, false);
    DisplaySettingsL1TestAccess::CheckArc(*plugin);

    ON_CALL(*audioMock, GetSupportedARCTypes(kArcHandle, _))
        .WillByDefault(DoAll(
            SetArgReferee<1>(static_cast<int32_t>(
                Audio::AudioARCType::AUDIO_ARCTYPE_ARC)),
            Return(Core::ERROR_NONE)));
    DisplaySettingsL1TestAccess::SetDeviceConnected(*plugin, false);
    for (int retry = 0; retry < 3; ++retry) {
        DisplaySettingsL1TestAccess::CheckArc(*plugin);
    }
}

TEST_F(DisplaySettingsAudioTest, PowerStateAndQueueCoverWorkerPaths)
{
    InitPlugin();

    DisplaySettingsL1TestAccess::QueueMessage(
        *plugin, Plugin::DisplaySettings::SEND_AUDIO_DEVICE_POWERON_MSG);
    DisplaySettingsL1TestAccess::QueueMessage(
        *plugin, Plugin::DisplaySettings::REQUEST_SHORT_AUDIO_DESCRIPTOR);
    DisplaySettingsL1TestAccess::QueueMessage(
        *plugin, Plugin::DisplaySettings::REQUEST_AUDIO_DEVICE_POWER_STATUS);
    DisplaySettingsL1TestAccess::QueueMessage(
        *plugin, Plugin::DisplaySettings::SEND_MUTE_KEY_EVENT);
    DisplaySettingsL1TestAccess::QueueMessage(
        *plugin, Plugin::DisplaySettings::SEND_DEVICE_AUDIO_STATUS);
    DisplaySettingsL1TestAccess::QueueMessage(
        *plugin, Plugin::DisplaySettings::SEND_REQUEST_ARC_INITIATION);
    DisplaySettingsL1TestAccess::QueueMessage(
        *plugin, Plugin::DisplaySettings::SEND_REQUEST_ARC_TERMINATION);
    plugin->onPowerModeChanged(
        Exchange::IPowerManager::POWER_STATE_STANDBY,
        Exchange::IPowerManager::POWER_STATE_ON);
    plugin->onPowerModeChanged(
        Exchange::IPowerManager::POWER_STATE_ON,
        Exchange::IPowerManager::POWER_STATE_STANDBY);
    EXPECT_EQ(Core::ERROR_NONE, plugin->Request("GAME"));
    EXPECT_EQ(Core::ERROR_NONE, plugin->Request("VIDEO"));
}

TEST_F(DisplaySettingsAudioTest, AudioEncodingCoversAllStringMappings)
{
    InitPlugin();

    const std::vector<std::pair<Audio::AudioEncoding, std::string>> encodings = {
        {Audio::AudioEncoding::AUDIO_ENCODING_NONE, "NONE"},
        {Audio::AudioEncoding::AUDIO_ENCODING_DISPLAY, "DISPLAY"},
        {Audio::AudioEncoding::AUDIO_ENCODING_PCM, "PCM"},
        {Audio::AudioEncoding::AUDIO_ENCODING_AC3, "AC3"},
        {Audio::AudioEncoding::AUDIO_ENCODING_EAC3, "EAC3"},
        {static_cast<Audio::AudioEncoding>(99), "UNKNOWN"},
    };

    for (const auto& entry : encodings) {
        const Audio::AudioEncoding encoding = entry.first;
        EXPECT_CALL(*audioMock, GetAudioEncoding(kHdmiHandle, _))
            .WillOnce(DoAll(SetArgReferee<1>(encoding), Return(Core::ERROR_NONE)));
        const std::string response = Call(
            "getAudioEncoding", "{\"audioPort\":\"HDMI0\"}");
        JsonObject json;
        EXPECT_TRUE(json.FromString(response));
        EXPECT_TRUE(json["success"].Boolean());
        EXPECT_EQ(entry.second, json["encoding"].String());
        EXPECT_EQ(static_cast<int>(encoding), json["encodingId"].Number());
    }
}

TEST_F(DisplaySettingsAudioTest, AudioControlScenarioCoversGetterAndSetterFamilies)
{
    InitPlugin();

    ON_CALL(*audioMock, GetAudioGain(_, _))
        .WillByDefault(DoAll(SetArgReferee<1>(3.5F), Return(Core::ERROR_NONE)));
    ON_CALL(*audioMock, GetAudioLevel(_, _))
        .WillByDefault(DoAll(SetArgReferee<1>(50.0F), Return(Core::ERROR_NONE)));
    ON_CALL(*audioMock, IsAudioMuted(_, _))
        .WillByDefault(DoAll(SetArgReferee<1>(false), Return(Core::ERROR_NONE)));
    ON_CALL(*audioMock, GetAudioDRCMode(_, _))
        .WillByDefault(DoAll(SetArgReferee<1>(1), Return(Core::ERROR_NONE)));
    ON_CALL(*audioMock, GetAudioMISteering(_, _))
        .WillByDefault(DoAll(SetArgReferee<1>(true), Return(Core::ERROR_NONE)));
    ON_CALL(*audioMock, GetAudioBassEnhancer(_, _))
        .WillByDefault(DoAll(SetArgReferee<1>(4), Return(Core::ERROR_NONE)));
    ON_CALL(*audioMock, GetAudioFaderControl(_, _))
        .WillByDefault(DoAll(SetArgReferee<1>(-5), Return(Core::ERROR_NONE)));
    ON_CALL(*audioMock, GetAudioDelay(_, _))
        .WillByDefault(DoAll(SetArgReferee<1>(120), Return(Core::ERROR_NONE)));
    ON_CALL(*audioMock, GetAudioFormat(_, _))
        .WillByDefault(DoAll(
            SetArgReferee<1>(Audio::AudioFormat::AUDIO_FORMAT_PCM),
            Return(Core::ERROR_NONE)));
    ON_CALL(*audioMock, GetAssociatedAudioMixing(_, _))
        .WillByDefault(DoAll(SetArgReferee<1>(true), Return(Core::ERROR_NONE)));
    ON_CALL(*audioMock, GetAudioPrimaryLanguage(_, _))
        .WillByDefault(DoAll(SetArgReferee<1>("eng"), Return(Core::ERROR_NONE)));
    ON_CALL(*audioMock, GetAudioSecondaryLanguage(_, _))
        .WillByDefault(DoAll(SetArgReferee<1>("spa"), Return(Core::ERROR_NONE)));
    ON_CALL(*audioMock, IsAudioSurroundDecoderEnabled(_, _))
        .WillByDefault(DoAll(SetArgReferee<1>(true), Return(Core::ERROR_NONE)));
    ON_CALL(*audioMock, GetAudioVolumeLeveller(_, _))
        .WillByDefault([](const int32_t, Audio::VolumeLeveller& value) {
            value.mode = 1;
            value.level = 6;
            return Core::ERROR_NONE;
        });
    ON_CALL(*audioMock, GetAudioSurroundVirtualizer(_, _))
        .WillByDefault([](const int32_t, Audio::SurroundVirtualizer& value) {
            value.mode = 1;
            value.boost = 12;
            return Core::ERROR_NONE;
        });
    ON_CALL(*audioMock, GetAudioCompression(_, _))
        .WillByDefault(DoAll(SetArgReferee<1>(5), Return(Core::ERROR_NONE)));
    ON_CALL(*audioMock, GetAudioDolbyVolumeMode(_, _))
        .WillByDefault(DoAll(SetArgReferee<1>(true), Return(Core::ERROR_NONE)));
    ON_CALL(*audioMock, GetAudioDialogEnhancement(_, _))
        .WillByDefault(DoAll(SetArgReferee<1>(8), Return(Core::ERROR_NONE)));
    ON_CALL(*audioMock, GetAudioIntelligentEqualizerMode(_, _))
        .WillByDefault(DoAll(SetArgReferee<1>(2), Return(Core::ERROR_NONE)));
    ON_CALL(*audioMock, GetAudioGraphicEqualizerMode(_, _))
        .WillByDefault(DoAll(SetArgReferee<1>(3), Return(Core::ERROR_NONE)));
    ON_CALL(*audioMock, GetAudioSinkDeviceAtmosCapability(_, _))
        .WillByDefault(DoAll(
            SetArgReferee<1>(
                Audio::DolbyAtmosCapability::AUDIO_DOLBY_ATMOS_NOT_SUPPORTED),
            Return(Core::ERROR_NONE)));

    const std::vector<std::string> getters = {
        "getVolumeLevel", "getMuted", "getGain", "getDRCMode",
        "getMISteering", "getBassEnhancer", "getFaderControl",
        "getAudioDelay", "getAudioFormat", "getAssociatedAudioMixing",
        "getPrimaryLanguage", "getSecondaryLanguage",
        "isSurroundDecoderEnabled", "getVolumeLeveller",
        "getSurroundVirtualizer", "getMS12AudioCompression",
        "getDolbyVolumeMode", "getDialogEnhancement",
        "getIntelligentEqualizerMode", "getGraphicEqualizerMode",
        "getEnableAudioPort", "getSinkAtmosCapability",
    };
    for (const std::string& method : getters) {
        SCOPED_TRACE(method);
        Call(method, "{\"audioPort\":\"HDMI0\"}");
    }

    const std::vector<std::pair<std::string, std::string>> setters = {
        {"setVolumeLevel", "{\"audioPort\":\"HDMI0\",\"volumeLevel\":\"50\"}"},
        {"setMuted", "{\"audioPort\":\"HDMI0\",\"muted\":\"true\"}"},
        {"setGain", "{\"audioPort\":\"HDMI0\",\"gain\":\"2\"}"},
        {"setDRCMode", "{\"audioPort\":\"HDMI0\",\"DRCMode\":\"1\"}"},
        {"setMISteering", "{\"audioPort\":\"HDMI0\",\"MISteeringEnable\":\"true\"}"},
        {"setBassEnhancer", "{\"audioPort\":\"HDMI0\",\"bassBoost\":\"5\"}"},
        {"setFaderControl", "{\"audioPort\":\"HDMI0\",\"mixerBalance\":\"0\"}"},
        {"setAudioDelay", "{\"audioPort\":\"HDMI0\",\"audioDelay\":\"100\"}"},
        {"enableSurroundDecoder", "{\"audioPort\":\"HDMI0\",\"surroundDecoderEnable\":\"true\"}"},
        {"setVolumeLeveller", "{\"audioPort\":\"HDMI0\",\"level\":\"6\"}"},
        {"setSurroundVirtualizer", "{\"audioPort\":\"HDMI0\",\"boost\":\"12\"}"},
        {"setMS12AudioCompression", "{\"audioPort\":\"HDMI0\",\"compresionLevel\":\"5\"}"},
        {"setDolbyVolumeMode", "{\"audioPort\":\"HDMI0\",\"dolbyVolumeMode\":true}"},
        {"setDialogEnhancement", "{\"audioPort\":\"HDMI0\",\"enhancerlevel\":\"8\"}"},
        {"setIntelligentEqualizerMode", "{\"audioPort\":\"HDMI0\",\"intelligentEqualizerMode\":\"2\"}"},
        {"setGraphicEqualizerMode", "{\"audioPort\":\"HDMI0\",\"graphicEqualizerMode\":\"3\"}"},
        {"setAssociatedAudioMixing", "{\"audioPort\":\"HDMI0\",\"mixing\":\"true\"}"},
        {"setPrimaryLanguage", "{\"audioPort\":\"HDMI0\",\"lang\":\"eng\"}"},
        {"setSecondaryLanguage", "{\"audioPort\":\"HDMI0\",\"lang\":\"spa\"}"},
        {"setMS12AudioProfile", "{\"audioPort\":\"HDMI0\",\"ms12AudioProfile\":\"movie\"}"},
        {"setSoundMode", "{\"audioPort\":\"HDMI0\",\"soundMode\":\"STEREO\"}"},
        {"setAudioAtmosOutputMode", "{\"audioPort\":\"HDMI0\",\"enable\":\"true\"}"},
        {"setAudioDucking", "{\"mode\":\"mute\",\"mute\":true,\"audioPort\":\"HDMI0\"}"},
        {"setAudioEncoding", "{\"audioPort\":\"HDMI0\",\"encoding\":\"PCM\"}"},
        {"setEnableAudioPort", "{\"audioPort\":\"HDMI0\",\"enable\":true}"},
    };

    ON_CALL(*audioMock, SetAudioMS12Profile(_, _))
        .WillByDefault(Return(Core::ERROR_NONE));
    for (const auto& call : setters) {
        SCOPED_TRACE(call.first);
        Call(call.first, call.second);
    }

    CallV2("getVolumeLeveller", "{\"audioPort\":\"HDMI0\"}");
    CallV2("setVolumeLeveller",
           "{\"audioPort\":\"HDMI0\",\"mode\":\"1\",\"level\":\"6\"}");
    CallV2("getSurroundVirtualizer", "{\"audioPort\":\"HDMI0\"}");
    CallV2("setSurroundVirtualizer",
           "{\"audioPort\":\"HDMI0\",\"mode\":\"1\",\"boost\":\"12\"}");
}

TEST_F(DisplaySettingsAudioTest, VideoControlScenarioCoversQueriesAndSetters)
{
    InitPlugin();

    ON_CALL(*videoPortMock, IsVideoPortActive(_, _))
        .WillByDefault(DoAll(SetArgReferee<1>(true), Return(Core::ERROR_NONE)));
    ON_CALL(*videoPortMock, GetTVHDRCapabilities(_, _))
        .WillByDefault(DoAll(SetArgReferee<1>(0x3F), Return(Core::ERROR_NONE)));
    ON_CALL(*videoPortMock, GetTVSupportedResolutions(_, _))
        .WillByDefault(DoAll(SetArgReferee<1>(0xFFFF), Return(Core::ERROR_NONE)));
    ON_CALL(*videoPortMock, IsVideoPortEnabled(_, _))
        .WillByDefault(DoAll(SetArgReferee<1>(true), Return(Core::ERROR_NONE)));
    ON_CALL(*videoPortMock, GetColorDepthCapabilities(_, _))
        .WillByDefault(DoAll(SetArgReferee<1>(0x7), Return(Core::ERROR_NONE)));
    ON_CALL(*videoPortMock, GetPreferredColorDepth(_, _, _))
        .WillByDefault(DoAll(
            SetArgReferee<1>(VideoPortApi::DisplayColorDepth::DS_DISPLAY_COLORDEPTH_10BIT),
            Return(Core::ERROR_NONE)));
    ON_CALL(*videoDeviceMock, GetVideoDeviceDFC(_, _))
        .WillByDefault(DoAll(
            SetArgReferee<1>(VideoDevice::VideoZoom::DS_VIDEO_DEVICE_ZOOM_NONE),
            Return(Core::ERROR_NONE)));
    ON_CALL(*displayMock, GetDisplayAspectRatio(_, _))
        .WillByDefault(DoAll(
            SetArgReferee<1>(DisplayApi::DisplayVideoAspectRatio::DS_DISPLAY_ASPECT_RATIO_16X9),
            Return(Core::ERROR_NONE)));
    ON_CALL(*videoDeviceMock, GetSupportedVideoCodingFormats(_, _))
        .WillByDefault(DoAll(SetArgReferee<1>(0x7F), Return(Core::ERROR_NONE)));

    const std::vector<std::string> queries = {
        "getConnectedVideoDisplays", "getConnectedAudioPorts",
        "getSupportedVideoDisplays", "getSupportedAudioPorts",
        "getSupportedResolutions", "getSupportedTvResolutions",
        "getSupportedSettopResolutions", "getActiveInput",
        "getTvHDRSupport", "getSettopHDRSupport", "getCurrentResolution",
        "getDefaultResolution", "getZoomSetting", "getVideoFormat",
        "getTVHDRCapabilities", "getDisplayAspectRatio",
        "getPreferredColorDepth", "getColorDepthCapabilities",
        "isConnectedDeviceRepeater", "getEnableVideoPort",
        "getCurrentOutputSettings", "readEDID", "readHostEDID",
        "getSupportedVideoCodingFormats",
        "getVideoCodecInfo",
    };
    for (const std::string& method : queries) {
        SCOPED_TRACE(method);
        const std::string params = method == "getVideoCodecInfo"
            ? "{\"codec\":\"H264\"}"
            : "{\"videoDisplay\":\"HDMI0\",\"videoPort\":\"HDMI0\"}";
        Call(method, params);
    }

    const std::vector<std::pair<std::string, std::string>> updates = {
        {"setEnableVideoPort", "{\"videoDisplay\":\"HDMI0\",\"enable\":true}"},
        {"setZoomSetting", "{\"videoDisplay\":\"HDMI0\",\"zoomSetting\":\"None\"}"},
        {"setForceHDRMode", "{\"videoPort\":\"HDMI0\",\"hdr_mode\":\"HDR10\"}"},
        {"setCurrentResolution", "{\"videoDisplay\":\"HDMI0\",\"resolution\":\"1080p\",\"persist\":false,\"ignoreEdid\":true}"},
        {"setPreferredColorDepth", "{\"videoDisplay\":\"HDMI0\",\"colorDepth\":\"10 Bit\"}"},
        {"setScartParameter", "{}"},
    };
    for (const auto& call : updates) {
        SCOPED_TRACE(call.first);
        Call(call.first, call.second);
    }

    DisplaySettingsL1TestAccess::ResolutionNotification(*plugin);
    DisplaySettingsL1TestAccess::InitializeHdmiCecClient(*plugin);
}

TEST_F(DisplaySettingsAudioTest, AudioCapabilitiesProfileAndResetScenario)
{
    InitPlugin();

    ON_CALL(*audioMock, GetAudioCapabilities(_, _))
        .WillByDefault(DoAll(SetArgReferee<1>(0x7F), Return(Core::ERROR_NONE)));
    ON_CALL(*audioMock, GetAudioMS12Capabilities(_, _))
        .WillByDefault(DoAll(SetArgReferee<1>(0x7), Return(Core::ERROR_NONE)));
    ON_CALL(*audioMock, GetAudioMS12Profile(_, _))
        .WillByDefault(DoAll(SetArgReferee<1>("movie"), Return(Core::ERROR_NONE)));

    const std::vector<std::string> methods = {
        "getSettopAudioCapabilities",
        "getSettopMS12Capabilities",
        "getSupportedMS12Config",
        "getMS12AudioProfile",
        "getSupportedMS12AudioProfiles",
        "resetBassEnhancer",
        "resetDialogEnhancement",
        "resetVolumeLeveller",
        "resetSurroundVirtualizer",
    };
    for (const std::string& method : methods) {
        SCOPED_TRACE(method);
        Call(method, "{\"audioPort\":\"HDMI0\"}");
    }

    Call("setMS12ProfileSettingsOverride",
         "{\"audioPort\":\"HDMI0\",\"operation\":\"set\","
         "\"profileName\":\"movie\",\"ms12SettingsName\":\"dialog\","
         "\"ms12SettingsValue\":\"on\"}");
}

TEST_F(DisplaySettingsAudioTest, AsyncCecWrappersDrainBeforeFixtureTeardown)
{
    InitPlugin();

    JsonObject systemAudioMode;
    systemAudioMode["audioMode"] = "On";
    DisplaySettingsL1TestAccess::SystemAudioMode(*plugin, systemAudioMode);
    DisplaySettingsL1TestAccess::SetArcState(
        *plugin, Plugin::DisplaySettings::ARC_STATE_ARC_TERMINATED);
    DisplaySettingsL1TestAccess::SetSadState(
        *plugin, Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UNKNOWN);
    ON_CALL(*audioMock, GetStereoMode(kArcHandle, _, false))
        .WillByDefault(DoAll(
            SetArgReferee<1>(Audio::AUDIO_STEREO_PASSTHROUGH),
            Return(Core::ERROR_NONE)));
    JsonObject arc;
    arc["status"] = "success";
    DisplaySettingsL1TestAccess::ArcInitiationEvent(*plugin, arc);
    ASSERT_TRUE(WaitUntil([this] {
        return DisplaySettingsL1TestAccess::ArcState(*plugin)
            == Plugin::DisplaySettings::ARC_STATE_ARC_INITIATED;
    }, std::chrono::milliseconds(1000)));

    DisplaySettingsL1TestAccess::SetSadState(
        *plugin, Plugin::DisplaySettings::AUDIO_DEVICE_SAD_REQUESTED);
    JsonArray descriptors;
    descriptors.Add(0x107);
    JsonObject sad;
    sad["shortAudioDescriptor"] = descriptors;
    DisplaySettingsL1TestAccess::ShortAudioDescriptorEvent(*plugin, sad);
    ASSERT_TRUE(WaitUntil([this] {
        return DisplaySettingsL1TestAccess::SadState(*plugin)
            == Plugin::DisplaySettings::AUDIO_DEVICE_SAD_RECEIVED
            || DisplaySettingsL1TestAccess::SadState(*plugin)
            == Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UPDATED;
    }, std::chrono::milliseconds(1000)));

    std::mutex powerProcessedMutex;
    std::condition_variable powerProcessedCv;
    bool powerProcessed = false;
    ON_CALL(*audioMock, GetSupportedARCTypes(_, _))
        .WillByDefault([&](const int32_t, int32_t& types) {
            types = 0;
            {
                std::lock_guard<std::mutex> lock(powerProcessedMutex);
                powerProcessed = true;
            }
            powerProcessedCv.notify_all();
            return Core::ERROR_NONE;
        });

    JsonObject power;
    power["powerStatus"] = "0";
    DisplaySettingsL1TestAccess::AudioDevicePowerEvent(*plugin, power);
    {
        std::unique_lock<std::mutex> lock(powerProcessedMutex);
        ASSERT_TRUE(powerProcessedCv.wait_for(
            lock, std::chrono::milliseconds(1000),
            [&] { return powerProcessed; }));
    }
    EXPECT_EQ(Plugin::DisplaySettings::AUDIO_DEVICE_POWER_STATE_ON,
              DisplaySettingsL1TestAccess::AudioDevicePowerState(*plugin));
}

TEST_F(DisplaySettingsAudioTest, FinalUncoveredInternalPathsAreReachable)
{
    InitPlugin();

    Call("getVideoCodecInfo", "{\"codec\":\"invalid-codec\"}");
    Call("getVideoCodecInfo", "{\"codec\":\"H264\"}");
    Call("getVideoCodecInfo", "{\"codec\":\"HEVC\"}");
    Call("getVideoCodecInfo", "{\"codec\":\"MPEG4-Part10\"}");
    Call("getVideoCodecInfo", "{\"codec\":\"MPEG2\"}");

    ASSERT_NE(displayNotification, nullptr);
    displayNotification->OnDisplayRxSense(
        DisplayApi::DS_DISPLAY_RXSENSE_ON);
    displayNotification->OnDisplayRxSense(
        DisplayApi::DS_DISPLAY_RXSENSE_OFF);
    ASSERT_NE(displayHotPlugNotification, nullptr);
    displayHotPlugNotification->OnDisplayHDMIHotPlug(
        DisplayApi::DS_DISPLAY_EVENT_CONNECTED);
    displayHotPlugNotification->OnDisplayHDMIHotPlug(
        DisplayApi::DS_DISPLAY_EVENT_DISCONNECTED);

    DisplaySettingsL1TestAccess::InitializeHdmiCecClient(*plugin);
    DisplaySettingsL1TestAccess::RegisterDsEvents(*plugin);
}

TEST_F(DisplaySettingsAudioTest, HeaderDelegatesCoverInterfaceAndNoopCallbacks)
{
    InitPlugin();
    ASSERT_NE(audioNotification, nullptr);
    ASSERT_NE(hdmiInNotification, nullptr);
    ASSERT_NE(displayNotification, nullptr);
    ASSERT_NE(displayHotPlugNotification, nullptr);
    ASSERT_NE(videoPortNotification, nullptr);
    ASSERT_NE(videoDeviceNotification, nullptr);

    auto* optimizer =
        static_cast<Exchange::IDeviceOptimizeStateActivator*>(
            plugin->QueryInterface(Exchange::IDeviceOptimizeStateActivator::ID));
    ASSERT_NE(optimizer, nullptr);
    optimizer->Release();

    DisplaySettingsL1TestAccess::QueryNotification(
        *audioNotification, Audio::INotification::ID);
    DisplaySettingsL1TestAccess::QueryNotification(
        *hdmiInNotification, HdmiInApi::INotification::ID);
    DisplaySettingsL1TestAccess::QueryNotification(
        *displayNotification, DisplayApi::INotification::ID);
    DisplaySettingsL1TestAccess::QueryNotification(
        *displayHotPlugNotification,
        DisplayApi::IDisplayHDMIHotPlugNotification::ID);
    DisplaySettingsL1TestAccess::QueryNotification(
        *videoPortNotification, VideoPortApi::INotification::ID);
    DisplaySettingsL1TestAccess::QueryNotification(
        *videoDeviceNotification, VideoDevice::INotification::ID);

    videoPortNotification->OnHDCPStatusChange(
        static_cast<VideoPortApi::HDCPStatus>(0));
    videoDeviceNotification->OnDisplayFrameratePreChange("");
    videoDeviceNotification->OnDisplayFrameratePreChange("1920x1080x60");
    videoDeviceNotification->OnDisplayFrameratePostChange("");
    videoDeviceNotification->OnDisplayFrameratePostChange("1920x1080x60");

    DisplaySettingsL1TestAccess::PowerNotificationCallbacks(*plugin);

    EXPECT_TRUE(plugin->Information().empty());
}

TEST_F(DisplaySettingsAudioTest, ModuleExportsAreAvailableFromDisplaySettingsLibrary)
{
#ifndef DISPLAYSETTINGS_LIBRARY
#error DISPLAYSETTINGS_LIBRARY is required for module metadata coverage
#endif
    void* module = dlopen(DISPLAYSETTINGS_LIBRARY, RTLD_LAZY | RTLD_LOCAL);
    ASSERT_NE(module, nullptr) << dlerror();

    using BuildRefFunction = const char* (*)();
    using ServiceMetadataFunction =
        const WPEFramework::Core::IServiceMetadata* (*)();

    auto* buildRef = reinterpret_cast<BuildRefFunction>(
        dlsym(module, "ModuleBuildRef"));
    auto* serviceMetadata = reinterpret_cast<ServiceMetadataFunction>(
        dlsym(module, "ModuleServiceMetadata"));
    ASSERT_NE(buildRef, nullptr) << dlerror();
    ASSERT_NE(serviceMetadata, nullptr) << dlerror();

    EXPECT_NE(buildRef(), nullptr);
    (void)serviceMetadata();
    EXPECT_EQ(0, dlclose(module));
}

TEST_F(DisplaySettingsAudioTest, InvalidPortAndBoundaryScenarioCoversEarlyReturns)
{
    InitPlugin();

    const std::vector<std::pair<std::string, std::string>> invalidCalls = {
        {"setVolumeLevel", "{\"audioPort\":\"HDMI0\",\"volumeLevel\":\"101\"}"},
        {"setGain", "{\"audioPort\":\"HDMI0\",\"gain\":\"99999\"}"},
        {"setDRCMode", "{\"audioPort\":\"HDMI0\",\"DRCMode\":\"9\"}"},
        {"setVolumeLeveller", "{\"audioPort\":\"HDMI0\",\"level\":\"11\"}"},
        {"setSurroundVirtualizer", "{\"audioPort\":\"HDMI0\",\"boost\":\"97\"}"},
        {"setMS12AudioCompression", "{\"audioPort\":\"HDMI0\",\"compresionLevel\":\"11\"}"},
        {"setDialogEnhancement", "{\"audioPort\":\"HDMI0\",\"enhancerlevel\":\"17\"}"},
        {"setAudioDelay", "{\"audioPort\":\"HDMI0\",\"audioDelay\":\"-1\"}"},
        {"setIntelligentEqualizerMode", "{\"audioPort\":\"HDMI0\",\"intelligentEqualizerMode\":\"bad\"}"},
        {"setGraphicEqualizerMode", "{\"audioPort\":\"HDMI0\",\"graphicEqualizerMode\":\"bad\"}"},
        {"setAssociatedAudioMixing", "{\"audioPort\":\"HDMI0\",\"mixing\":\"bad\"}"},
        {"enableSurroundDecoder", "{\"audioPort\":\"HDMI0\",\"surroundDecoderEnable\":\"bad\"}"},
        {"setMISteering", "{\"audioPort\":\"HDMI0\",\"MISteeringEnable\":\"bad\"}"},
        {"setAudioAtmosOutputMode", "{\"audioPort\":\"HDMI0\",\"enable\":\"bad\"}"},
        {"setMuted", "{\"audioPort\":\"HDMI0\",\"muted\":\"bad\"}"},
        {"setEnableAudioPort", "{\"audioPort\":\"HDMI0\",\"enable\":\"bad\"}"},
        {"setEnableVideoPort", "{\"videoDisplay\":\"HDMI0\",\"enable\":\"bad\"}"},
        {"setPreferredColorDepth", "{\"videoDisplay\":\"HDMI0\",\"colorDepth\":\"16\"}"},
        {"setForceHDRMode", "{\"videoPort\":\"Missing\",\"hdr_mode\":\"HDR10\"}"},
        {"setCurrentResolution", "{\"videoDisplay\":\"Missing\",\"resolution\":\"1080p\"}"},
        {"setZoomSetting", "{\"zoomSetting\":\"invalid\"}"},
        {"setAudioDucking", "{\"mode\":\"invalid\",\"audioPort\":\"HDMI0\"}"},
    };
    for (const auto& call : invalidCalls) {
        SCOPED_TRACE(call.first);
        JsonObject response;
        ASSERT_TRUE(response.FromString(Call(call.first, call.second)));
        ASSERT_TRUE(response.HasLabel("success"));
        EXPECT_FALSE(response["success"].Boolean());
    }

    const std::vector<std::pair<std::string, std::string>> invalidV2Calls = {
        {"setVolumeLeveller",
         "{\"audioPort\":\"HDMI0\",\"mode\":\"9\",\"level\":\"6\"}"},
        {"setVolumeLeveller",
         "{\"audioPort\":\"HDMI0\",\"mode\":\"1\",\"level\":\"99\"}"},
        {"setSurroundVirtualizer",
         "{\"audioPort\":\"HDMI0\",\"mode\":\"9\",\"boost\":\"12\"}"},
        {"setSurroundVirtualizer",
         "{\"audioPort\":\"HDMI0\",\"mode\":\"1\",\"boost\":\"999\"}"},
    };
    for (const auto& call : invalidV2Calls) {
        JsonObject response;
        ASSERT_TRUE(response.FromString(CallV2(call.first, call.second)));
        ASSERT_TRUE(response.HasLabel("success"));
        EXPECT_FALSE(response["success"].Boolean());
    }

    const std::vector<std::string> missingPortMethods = {
        "getVolumeLevel", "getMuted", "getGain", "getDRCMode",
        "getMISteering", "getBassEnhancer", "getFaderControl",
        "getAudioDelay", "getAudioFormat", "getAssociatedAudioMixing",
        "getPrimaryLanguage", "getSecondaryLanguage",
        "isSurroundDecoderEnabled", "getVolumeLeveller",
        "getSurroundVirtualizer", "getMS12AudioCompression",
        "getDolbyVolumeMode", "getDialogEnhancement",
        "getIntelligentEqualizerMode", "getGraphicEqualizerMode",
        "getEnableAudioPort", "getSinkAtmosCapability",
        "getSettopAudioCapabilities", "getSettopMS12Capabilities",
        "getMS12AudioProfile", "getSupportedMS12AudioProfiles",
    };
    for (const std::string& method : missingPortMethods) {
        SCOPED_TRACE(method);
        Call(method, "{\"audioPort\":\"Missing\"}");
    }
}

TEST_F(DisplaySettingsAudioTest, ComRpcFailureScenarioCoversErrorAndFallbackPaths)
{
    ON_CALL(*videoPortMock, IsVideoPortDisplayConnected(_, _))
        .WillByDefault(DoAll(SetArgReferee<1>(false), Return(Core::ERROR_NONE)));
    InitPlugin();

    ON_CALL(*audioMock, GetAudioLevel(_, _)).WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, GetAudioGain(_, _)).WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, IsAudioMuted(_, _)).WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, GetAudioDelay(_, _)).WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, GetAudioFormat(_, _)).WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, GetAudioDRCMode(_, _)).WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, GetAudioMISteering(_, _)).WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, GetAudioBassEnhancer(_, _)).WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, GetAudioFaderControl(_, _)).WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, GetAssociatedAudioMixing(_, _)).WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, GetAudioPrimaryLanguage(_, _)).WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, GetAudioSecondaryLanguage(_, _)).WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, GetAudioVolumeLeveller(_, _)).WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, GetAudioSurroundVirtualizer(_, _)).WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, GetAudioCompression(_, _)).WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, GetAudioDolbyVolumeMode(_, _)).WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, GetAudioDialogEnhancement(_, _)).WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, GetAudioIntelligentEqualizerMode(_, _)).WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, GetAudioGraphicEqualizerMode(_, _)).WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*videoPortMock, GetTVSupportedResolutions(_, _)).WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*videoPortMock, GetTVHDRCapabilities(_, _)).WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*videoPortMock, IsVideoPortActive(_, _)).WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*videoPortMock, GetCurrentOutputSettings(_, _)).WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*displayMock, GetDisplayAspectRatio(_, _)).WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*videoDeviceMock, GetHDRCapabilities(_, _)).WillByDefault(Return(Core::ERROR_GENERAL));

    const std::vector<std::pair<std::string, bool>> failureQueries = {
        {"getVolumeLevel", false}, {"getMuted", false}, {"getGain", false},
        {"getDRCMode", false}, {"getMISteering", false},
        {"getBassEnhancer", false}, {"getFaderControl", false},
        {"getAudioDelay", true}, {"getAudioFormat", false},
        {"getAssociatedAudioMixing", false}, {"getPrimaryLanguage", false},
        {"getSecondaryLanguage", false}, {"getVolumeLeveller", false},
        {"getSurroundVirtualizer", false}, {"getMS12AudioCompression", false},
        {"getDolbyVolumeMode", false}, {"getDialogEnhancement", false},
        {"getIntelligentEqualizerMode", false},
        {"getGraphicEqualizerMode", false},
        {"getSupportedTvResolutions", true}, {"getActiveInput", true},
        {"getTvHDRSupport", true}, {"getSettopHDRSupport", true},
        {"getCurrentOutputSettings", false},
        {"getDisplayAspectRatio", false},
    };
    for (const auto& testCase : failureQueries) {
        SCOPED_TRACE(testCase.first);
        JsonObject response;
        ASSERT_TRUE(response.FromString(Call(
            testCase.first,
            "{\"audioPort\":\"HDMI0\",\"videoDisplay\":\"HDMI0\"}")));
        ASSERT_TRUE(response.HasLabel("success"));
        EXPECT_EQ(testCase.second, response["success"].Boolean());
    }
}

TEST_F(DisplaySettingsAudioTest, ArcRoutingStateMatrixCoversEnableAndDisablePaths)
{
    std::mutex initMutex;
    std::condition_variable initCv;
    bool initCompleted = false;
    ON_CALL(*audioMock, GetAudioEnablePersist(kArcHandle, _, _))
        .WillByDefault([&](const int32_t, bool& enabled, std::string&) {
            enabled = true;
            {
                std::lock_guard<std::mutex> lock(initMutex);
                initCompleted = true;
            }
            initCv.notify_all();
            return Core::ERROR_NONE;
        });
    ON_CALL(*powerMock, GetPowerState(_, _))
        .WillByDefault([this](Exchange::IPowerManager::PowerState& current,
                              Exchange::IPowerManager::PowerState& previous) {
            current = Exchange::IPowerManager::POWER_STATE_ON;
            previous = Exchange::IPowerManager::POWER_STATE_STANDBY;
            {
                std::lock_guard<std::mutex> lock(powerMutex);
                ++powerStateQueries;
            }
            powerCv.notify_all();
            return Core::ERROR_NONE;
        });
    ON_CALL(*audioMock, GetStereoAuto(_, _))
        .WillByDefault(DoAll(SetArgReferee<1>(1), Return(Core::ERROR_NONE)));
    ON_CALL(*audioMock, GetStereoMode(_, _, _))
        .WillByDefault(DoAll(
            SetArgReferee<1>(Audio::AUDIO_STEREO_PASSTHROUGH),
            Return(Core::ERROR_NONE)));
    InitPlugin();
    {
        std::unique_lock<std::mutex> lock(initMutex);
        ASSERT_TRUE(initCv.wait_for(lock, std::chrono::milliseconds(1000),
                                    [&] { return initCompleted; }));
    }

    const auto setPort = [this](bool enabled) {
        Call("setEnableAudioPort",
             enabled ? "{\"audioPort\":\"HDMI_ARC0\",\"enable\":true}"
                     : "{\"audioPort\":\"HDMI_ARC0\",\"enable\":false}");
    };

    DisplaySettingsL1TestAccess::SetDeviceConnected(*plugin, false);
    setPort(true);

    DisplaySettingsL1TestAccess::SetDeviceConnected(*plugin, true);
    DisplaySettingsL1TestAccess::SetDeviceType(*plugin, 0);
    setPort(true);

    DisplaySettingsL1TestAccess::SetDeviceType(*plugin, static_cast<int>(
        Audio::AudioARCType::AUDIO_ARCTYPE_EARC));
    DisplaySettingsL1TestAccess::SetArcEnabled(*plugin, false);
    setPort(true);
    DisplaySettingsL1TestAccess::SetArcEnabled(*plugin, true);
    setPort(true);
    setPort(false);

    DisplaySettingsL1TestAccess::SetDeviceType(*plugin, static_cast<int>(
        Audio::AudioARCType::AUDIO_ARCTYPE_ARC));
    DisplaySettingsL1TestAccess::SetArcEnabled(*plugin, false);
    for (const int sadState : {
             Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UPDATED,
             Plugin::DisplaySettings::AUDIO_DEVICE_SAD_RECEIVED,
             Plugin::DisplaySettings::AUDIO_DEVICE_SAD_REQUESTED,
             Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UNKNOWN}) {
        DisplaySettingsL1TestAccess::SetSadState(*plugin, sadState);
        DisplaySettingsL1TestAccess::SetArcEnabled(*plugin, false);
        setPort(true);
    }
    DisplaySettingsL1TestAccess::SetArcEnabled(*plugin, true);
    setPort(true);
    setPort(false);
    DisplaySettingsL1TestAccess::SetDeviceConnected(*plugin, false);
    setPort(false);
}

TEST_F(DisplaySettingsAudioTest, ArcRoutingPcmFailureAndUnknownTypeBranches)
{
    ON_CALL(*powerMock, GetPowerState(_, _))
        .WillByDefault([this](Exchange::IPowerManager::PowerState& current,
                              Exchange::IPowerManager::PowerState& previous) {
            current = Exchange::IPowerManager::POWER_STATE_ON;
            previous = Exchange::IPowerManager::POWER_STATE_STANDBY;
            {
                std::lock_guard<std::mutex> lock(powerMutex);
                ++powerStateQueries;
            }
            powerCv.notify_all();
            return Core::ERROR_NONE;
        });
    InitPlugin();

    const auto setArc = [this](bool enabled) {
        Call("setEnableAudioPort",
             enabled ? "{\"audioPort\":\"HDMI_ARC0\",\"enable\":true}"
                     : "{\"audioPort\":\"HDMI_ARC0\",\"enable\":false}");
    };

    DisplaySettingsL1TestAccess::SetDeviceConnected(*plugin, true);
    DisplaySettingsL1TestAccess::SetDeviceType(*plugin, static_cast<int>(
        Audio::AudioARCType::AUDIO_ARCTYPE_ARC));
    DisplaySettingsL1TestAccess::SetArcEnabled(*plugin, false);

    ON_CALL(*audioMock, GetStereoMode(_, _, _))
        .WillByDefault(DoAll(
            SetArgReferee<1>(Audio::AUDIO_STEREO_STEREO),
            Return(Core::ERROR_NONE)));
    ON_CALL(*audioMock, GetStereoAuto(_, _))
        .WillByDefault(DoAll(SetArgReferee<1>(0), Return(Core::ERROR_NONE)));
    ON_CALL(*audioMock, EnableARC(_, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    setArc(true);

    ON_CALL(*audioMock, GetStereoMode(_, _, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, GetStereoAuto(_, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    setArc(true);

    DisplaySettingsL1TestAccess::SetDeviceType(*plugin, 99);
    setArc(true);
    DisplaySettingsL1TestAccess::SetArcEnabled(*plugin, true);
    setArc(false);
}

TEST_F(DisplaySettingsAudioTest, ValidInterfaceQueriesAndDispatchJobDestruction)
{
    InitPlugin();

    auto* optimizer = static_cast<Exchange::IDeviceOptimizeStateActivator*>(
        plugin->QueryInterface(Exchange::IDeviceOptimizeStateActivator::ID));
    ASSERT_NE(optimizer, nullptr);
    optimizer->Release();

    auto checkInterface = [](auto* notification, uint32_t id) {
        void* queried = notification->QueryInterface(id);
        ASSERT_NE(queried, nullptr);
        static_cast<Core::IUnknown*>(queried)->Release();
    };

    checkInterface(audioNotification, Audio::INotification::ID);
    checkInterface(hdmiInNotification, HdmiInApi::INotification::ID);
    checkInterface(displayNotification, DisplayApi::INotification::ID);
    checkInterface(displayHotPlugNotification,
                   DisplayApi::IDisplayHDMIHotPlugNotification::ID);
    checkInterface(videoPortNotification, VideoPortApi::INotification::ID);
    checkInterface(videoDeviceNotification, VideoDevice::INotification::ID);

    DisplaySettingsL1TestAccess::DispatchJobLifecycle(*plugin);
}

TEST_F(DisplaySettingsAudioTest, EnumMappingMatrixCoversAudioAndZoomValues)
{
    InitPlugin();

    const std::vector<Audio::AudioFormat> audioFormats = {
        static_cast<Audio::AudioFormat>(0),
        static_cast<Audio::AudioFormat>(1),
        static_cast<Audio::AudioFormat>(2),
        static_cast<Audio::AudioFormat>(3),
        static_cast<Audio::AudioFormat>(4),
        static_cast<Audio::AudioFormat>(99),
    };
    for (const Audio::AudioFormat format : audioFormats) {
        ON_CALL(*audioMock, GetAudioFormat(kHdmiHandle, _))
            .WillByDefault(DoAll(SetArgReferee<1>(format), Return(Core::ERROR_NONE)));
        Call("getAudioFormat", "{\"audioPort\":\"HDMI0\"}");
    }

    const std::vector<VideoDevice::VideoZoom> zoomValues = {
        VideoDevice::VideoZoom::DS_VIDEO_DEVICE_ZOOM_NONE,
        VideoDevice::VideoZoom::DS_VIDEO_DEVICE_ZOOM_FULL,
        VideoDevice::VideoZoom::DS_VIDEO_DEVICE_ZOOM_LB_16_9,
        VideoDevice::VideoZoom::DS_VIDEO_DEVICE_ZOOM_LB_14_9,
        VideoDevice::VideoZoom::DS_VIDEO_DEVICE_ZOOM_CCO,
        VideoDevice::VideoZoom::DS_VIDEO_DEVICE_ZOOM_PAN_SCAN,
        VideoDevice::VideoZoom::DS_VIDEO_DEVICE_ZOOM_PLATFORM,
        VideoDevice::VideoZoom::DS_VIDEO_DEVICE_ZOOM_16_9_ZOOM,
        VideoDevice::VideoZoom::DS_VIDEO_DEVICE_ZOOM_PILLARBOX_4_3,
        VideoDevice::VideoZoom::DS_VIDEO_DEVICE_ZOOM_WIDE_4_3,
        VideoDevice::VideoZoom::DS_VIDEO_DEVICE_ZOOM_UNKNOWN,
    };
    for (const VideoDevice::VideoZoom zoom : zoomValues) {
        ON_CALL(*videoDeviceMock, GetVideoDeviceDFC(_, _))
            .WillByDefault(DoAll(SetArgReferee<1>(zoom), Return(Core::ERROR_NONE)));
        Call("getZoomSetting", "{\"videoDisplay\":\"HDMI0\"}");
    }
}

TEST_F(DisplaySettingsAudioTest, CoversAudioDisplayAndHdrEnumMappings)
{
    InitPlugin();

    using HS = VideoPortApi::HDRStandard;
    const std::vector<std::pair<uint32_t, const char*>> hdrFormats = {
        {static_cast<uint32_t>(HS::DS_HDRSTANDARD_SDR), "SDR"},
        {static_cast<uint32_t>(HS::DS_HDRSTANDARD_HDR10), "HDR10"},
        {static_cast<uint32_t>(HS::DS_HDRSTANDARD_HDR10PLUS), "HDR10PLUS"},
        {static_cast<uint32_t>(HS::DS_HDRSTANDARD_HLG), "HLG"},
        {static_cast<uint32_t>(HS::DS_HDRSTANDARD_DOLBYVISION), "DV"},
        {static_cast<uint32_t>(HS::DS_HDRSTANDARD_TECHNICOLORPRIME),
         "TechnicolorPrime"},
        {0xFFFFFFFFu, "NONE"}
    };
    for (const auto& format : hdrFormats) {
        EXPECT_STREQ(
            format.second,
            DisplaySettingsL1TestAccess::VideoFormatToString(
                *plugin, format.first));
        EXPECT_EQ(
            format.first == 0xFFFFFFFFu
                ? static_cast<uint32_t>(HS::DS_HDRSTANDARD_NONE)
                : format.first,
            DisplaySettingsL1TestAccess::VideoFormatFromString(
                *plugin, format.second));
    }
    EXPECT_EQ(
        static_cast<uint32_t>(HS::DS_HDRSTANDARD_NONE),
        DisplaySettingsL1TestAccess::VideoFormatFromString(
            *plugin, "unsupported"));

    const std::vector<std::pair<
        DisplayApi::DisplayVideoAspectRatio, const char*>> aspectRatios = {
        {DisplayApi::DisplayVideoAspectRatio::DS_DISPLAY_ASPECT_RATIO_4X3,
         "4x3"},
        {DisplayApi::DisplayVideoAspectRatio::DS_DISPLAY_ASPECT_RATIO_16X9,
         "16x9"},
        {static_cast<DisplayApi::DisplayVideoAspectRatio>(99), "Unknown"}
    };
    for (const auto& aspect : aspectRatios) {
        ON_CALL(*displayMock, GetDisplayAspectRatio(_, _))
            .WillByDefault(DoAll(
                SetArgReferee<1>(aspect.first), Return(Core::ERROR_NONE)));
        JsonObject result;
        ASSERT_TRUE(result.FromString(
            Call("getDisplayAspectRatio",
                 "{\"videoDisplay\":\"HDMI0\"}")));
        ASSERT_TRUE(result.HasLabel("success"));
        EXPECT_TRUE(result["success"].Boolean());
        EXPECT_EQ(aspect.second, result["aspectRatio"].String());
    }

    ON_CALL(*audioMock, GetAudioSinkDeviceAtmosCapability(_, _))
        .WillByDefault(DoAll(
            SetArgReferee<1>(
                Audio::DolbyAtmosCapability::AUDIO_DOLBY_ATMOS_METADATA),
            Return(Core::ERROR_NONE)));
    JsonObject atmos;
    ASSERT_TRUE(atmos.FromString(
        Call("getSinkAtmosCapability", "{\"audioPort\":\"HDMI0\"}")));
    EXPECT_TRUE(atmos["success"].Boolean());

    ASSERT_NE(audioNotification, nullptr);
    for (const Audio::DolbyAtmosCapability capability : {
             Audio::DolbyAtmosCapability::AUDIO_DOLBY_ATMOS_NOT_SUPPORTED,
             Audio::DolbyAtmosCapability::AUDIO_DOLBY_ATMOS_METADATA,
             static_cast<Audio::DolbyAtmosCapability>(99)}) {
        audioNotification->OnDolbyAtmosCapabilitiesChanged(capability, true);
        audioNotification->OnDolbyAtmosCapabilitiesChanged(capability, false);
    }

    SetHdmiConnected(false);
    ON_CALL(*displayMock, GetDisplayAspectRatio(_, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    JsonObject disconnected;
    ASSERT_TRUE(disconnected.FromString(
        Call("getDisplayAspectRatio",
             "{\"videoDisplay\":\"HDMI0\"}")));
    EXPECT_FALSE(disconnected["success"].Boolean());
}

TEST_F(DisplaySettingsAudioTest, SadStateAndTimerMatrixCoversRetries)
{
    InitPlugin();

    DisplaySettingsL1TestAccess::SetDeviceConnected(*plugin, true);
    DisplaySettingsL1TestAccess::SetArcEnabled(*plugin, false);
    ON_CALL(*audioMock, GetStereoAuto(_, _))
        .WillByDefault(DoAll(SetArgReferee<1>(0), Return(Core::ERROR_NONE)));
    ON_CALL(*audioMock, GetStereoMode(_, _, _))
        .WillByDefault(DoAll(
            SetArgReferee<1>(Audio::AUDIO_STEREO_STEREO),
            Return(Core::ERROR_NONE)));

    for (const int sadState : {
             Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UNKNOWN,
             Plugin::DisplaySettings::AUDIO_DEVICE_SAD_REQUESTED,
             Plugin::DisplaySettings::AUDIO_DEVICE_SAD_RECEIVED,
             Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UPDATED,
             Plugin::DisplaySettings::AUDIO_DEVICE_SAD_CLEARED}) {
        DisplaySettingsL1TestAccess::SetSadState(*plugin, sadState);
        DisplaySettingsL1TestAccess::CheckSad(*plugin);
    }

    DisplaySettingsL1TestAccess::SetDeviceConnected(*plugin, false);
    DisplaySettingsL1TestAccess::CheckSad(*plugin);
    DisplaySettingsL1TestAccess::SetArcEnabled(*plugin, true);
    DisplaySettingsL1TestAccess::CheckSad(*plugin);
}

TEST_F(DisplaySettingsAudioTest, ArcPowerAndDetectionTimerMatrix)
{
    InitPlugin();

    DisplaySettingsL1TestAccess::SetSubscribed(*plugin, true);
    DisplaySettingsL1TestAccess::SetDeviceDetected(*plugin, true);
    for (const int powerState : {
             Plugin::DisplaySettings::AUDIO_DEVICE_POWER_STATE_UNKNOWN,
             Plugin::DisplaySettings::AUDIO_DEVICE_POWER_STATE_REQUEST,
             Plugin::DisplaySettings::AUDIO_DEVICE_POWER_STATE_STANDBY,
             Plugin::DisplaySettings::AUDIO_DEVICE_POWER_STATE_ON}) {
        DisplaySettingsL1TestAccess::SetPowerState(*plugin, powerState);
        DisplaySettingsL1TestAccess::CheckAudioPower(*plugin);
    }

    for (int retry = 0; retry < 6; ++retry) {
        DisplaySettingsL1TestAccess::CheckAudioPower(*plugin);
    }

    DisplaySettingsL1TestAccess::SetDeviceDetected(*plugin, false);
    DisplaySettingsL1TestAccess::CheckAudioDetection(*plugin);
    DisplaySettingsL1TestAccess::SetDeviceDetected(*plugin, true);
    DisplaySettingsL1TestAccess::CheckAudioDetection(*plugin);

    DisplaySettingsL1TestAccess::SetSubscribed(*plugin, false);
    DisplaySettingsL1TestAccess::SetCecEnabled(*plugin, false);
    DisplaySettingsL1TestAccess::CheckCec(*plugin);
    DisplaySettingsL1TestAccess::WarmupExpired(*plugin);
    DisplaySettingsL1TestAccess::Timer(*plugin);
}

TEST_F(DisplaySettingsAudioTest, RunsDeterministicTimerAndPowerTransitionMatrix)
{
    std::mutex initMutex;
    std::condition_variable initCv;
    size_t initCalls = 0;
    ON_CALL(*audioMock, GetAudioEnablePersist(_, _, _))
        .WillByDefault([&](const int32_t, bool&, std::string&) {
            {
                std::lock_guard<std::mutex> lock(initMutex);
                ++initCalls;
            }
            initCv.notify_all();
            return Core::ERROR_NONE;
        });
    InitPlugin();

    const std::vector<Exchange::IPowerManager::PowerState> states = {
        Exchange::IPowerManager::POWER_STATE_STANDBY,
        Exchange::IPowerManager::POWER_STATE_UNKNOWN
    };
    for (const auto current : states) {
        for (const auto next : states) {
            plugin->onPowerModeChanged(current, next);
        }
    }
    plugin->onPowerModeChanged(
        Exchange::IPowerManager::POWER_STATE_STANDBY,
        Exchange::IPowerManager::POWER_STATE_ON);
    {
        std::unique_lock<std::mutex> lock(initMutex);
        ASSERT_TRUE(initCv.wait_for(
            lock, std::chrono::seconds(2),
            [&] { return initCalls >= audioPorts.size(); }));
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(20));

    for (const bool subscribed : {false, true}) {
        for (const bool detected : {false, true}) {
            DisplaySettingsL1TestAccess::SetSubscribed(*plugin, subscribed);
            DisplaySettingsL1TestAccess::SetDeviceDetected(*plugin, detected);
            for (const bool connected : {false, true}) {
                DisplaySettingsL1TestAccess::SetDeviceConnected(
                    *plugin, connected);
                for (const bool arcEnabled : {false, true}) {
                    DisplaySettingsL1TestAccess::SetArcEnabled(
                        *plugin, arcEnabled);
                    DisplaySettingsL1TestAccess::CheckAudioDetection(*plugin);
                    DisplaySettingsL1TestAccess::CheckAudioPower(*plugin);
                    DisplaySettingsL1TestAccess::CheckCec(*plugin);
                    DisplaySettingsL1TestAccess::Timer(*plugin);
                }
            }
        }
    }

    for (const int sadState : {
             Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UNKNOWN,
             Plugin::DisplaySettings::AUDIO_DEVICE_SAD_REQUESTED,
             Plugin::DisplaySettings::AUDIO_DEVICE_SAD_RECEIVED,
             Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UPDATED,
             Plugin::DisplaySettings::AUDIO_DEVICE_SAD_CLEARED}) {
        DisplaySettingsL1TestAccess::SetSadState(*plugin, sadState);
        DisplaySettingsL1TestAccess::CheckSad(*plugin);
    }

    JsonObject power;
    for (const char* status : {
             "0", "1", "2", "-1", "3", "invalid", ""}) {
        power["powerStatus"] = status;
        DisplaySettingsL1TestAccess::AudioDevicePower(*plugin, power);
    }
    DisplaySettingsL1TestAccess::WarmupExpired(*plugin);
}

TEST_F(DisplaySettingsAudioTest, CoversArcSadHotPlugAndPowerTimerMatrix)
{
    ON_CALL(*powerMock, GetPowerState(_, _))
        .WillByDefault([this](Exchange::IPowerManager::PowerState& current,
                              Exchange::IPowerManager::PowerState& previous) {
            current = Exchange::IPowerManager::POWER_STATE_ON;
            previous = Exchange::IPowerManager::POWER_STATE_STANDBY;
            {
                std::lock_guard<std::mutex> lock(powerMutex);
                ++powerStateQueries;
            }
            powerCv.notify_all();
            return Core::ERROR_NONE;
        });
    InitPlugin();

    for (const int portType : {
             static_cast<int>(
                 Audio::AudioPortType::AUDIO_PORT_TYPE_HDMI),
             static_cast<int>(
                 Audio::AudioPortType::AUDIO_PORT_TYPE_HDMIARC),
             static_cast<int>(
                 Audio::AudioPortType::AUDIO_PORT_TYPE_SPDIF),
             static_cast<int>(
                 Audio::AudioPortType::AUDIO_PORT_TYPE_HEADPHONE),
             99}) {
        DisplaySettingsL1TestAccess::AudioOutHotPlug(
            *plugin, portType, true);
        DisplaySettingsL1TestAccess::AudioOutHotPlug(
            *plugin, portType, false);
    }

    DisplaySettingsL1TestAccess::SetDeviceConnected(*plugin, true);
    DisplaySettingsL1TestAccess::SetArcState(
        *plugin, Plugin::DisplaySettings::ARC_STATE_ARC_INITIATED);
    DisplaySettingsL1TestAccess::SetSadState(
        *plugin, Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UPDATED);
    for (const int port : {-1, 0, 1, 8}) {
        DisplaySettingsL1TestAccess::HdmiHotPlug(*plugin, port, false);
        DisplaySettingsL1TestAccess::HdmiHotPlug(*plugin, port, true);
    }

    JsonObject connected;
    for (const char* value : {"true", "false", "invalid", ""}) {
        connected["audioDeviceConnected"] = value;
        DisplaySettingsL1TestAccess::AudioDeviceConnected(
            *plugin, connected);
    }

    JsonObject initiation;
    initiation["status"] = "success";
    DisplaySettingsL1TestAccess::SetArcState(
        *plugin, Plugin::DisplaySettings::ARC_STATE_ARC_TERMINATED);
    DisplaySettingsL1TestAccess::ProcessArcInitiation(*plugin, initiation);
    initiation["status"] = "failure";
    DisplaySettingsL1TestAccess::ProcessArcInitiation(*plugin, initiation);
    DisplaySettingsL1TestAccess::ArcTermination(*plugin, JsonObject());
    initiation["status"] = "success";
    DisplaySettingsL1TestAccess::ArcTermination(*plugin, initiation);

    JsonArray descriptors;
    descriptors.Add(0x107);
    descriptors.Add(0x106);
    JsonObject sad;
    sad["shortAudioDescriptor"] = descriptors;
    ON_CALL(*audioMock, SetSAD(_, _, _))
        .WillByDefault(Return(Core::ERROR_NONE));
    ON_CALL(*audioMock, EnableARC(_, _))
        .WillByDefault(Return(Core::ERROR_NONE));
    for (const int routingState : {
             Plugin::DisplaySettings::ARC_STATE_ARC_INITIATED,
             Plugin::DisplaySettings::ARC_STATE_ARC_TERMINATED,
             Plugin::DisplaySettings::ARC_STATE_REQUEST_ARC_INITIATION}) {
        for (const bool routed : {false, true}) {
            DisplaySettingsL1TestAccess::SetArcState(
                *plugin, routingState);
            DisplaySettingsL1TestAccess::SetArcEnabled(*plugin, routed);
            DisplaySettingsL1TestAccess::SetSadState(
                *plugin,
                Plugin::DisplaySettings::AUDIO_DEVICE_SAD_REQUESTED);
            ON_CALL(*audioMock, GetStereoAuto(kArcHandle, _))
                .WillByDefault(DoAll(
                    SetArgReferee<1>(routed ? 1 : 0),
                    Return(Core::ERROR_NONE)));
            ON_CALL(*audioMock, GetStereoMode(kArcHandle, _, _))
                .WillByDefault(DoAll(
                    SetArgReferee<1>(
                        Audio::AUDIO_STEREO_PASSTHROUGH),
                    Return(Core::ERROR_NONE)));
            DisplaySettingsL1TestAccess::StartSadTimer(*plugin);
            DisplaySettingsL1TestAccess::ShortAudioDescriptor(*plugin, sad);
        }
    }

    ON_CALL(*audioMock, SetSAD(_, _, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, GetStereoAuto(_, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, GetStereoMode(_, _, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, SetStereoAuto(_, _, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, SetStereoMode(_, _, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, EnableARC(_, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    DisplaySettingsL1TestAccess::SetArcState(
        *plugin, Plugin::DisplaySettings::ARC_STATE_ARC_INITIATED);
    DisplaySettingsL1TestAccess::SetArcEnabled(*plugin, false);
    DisplaySettingsL1TestAccess::SetSadState(
        *plugin, Plugin::DisplaySettings::AUDIO_DEVICE_SAD_REQUESTED);
    DisplaySettingsL1TestAccess::StartSadTimer(*plugin);
    DisplaySettingsL1TestAccess::ShortAudioDescriptor(*plugin, sad);

    JsonObject powerStatus;
    for (const char* status : {
             "0", "1", "2", "-1", "3", "invalid", ""}) {
        powerStatus["powerStatus"] = status;
        DisplaySettingsL1TestAccess::AudioDevicePower(
            *plugin, powerStatus);
    }

    ON_CALL(*audioMock, GetSupportedARCTypes(_, _))
        .WillByDefault(DoAll(
            SetArgReferee<1>(0), Return(Core::ERROR_NONE)));
    for (int retry = 0; retry < 4; ++retry) {
        DisplaySettingsL1TestAccess::SetArcState(
            *plugin, Plugin::DisplaySettings::ARC_STATE_ARC_TERMINATED);
        DisplaySettingsL1TestAccess::SetDeviceConnected(*plugin, false);
        DisplaySettingsL1TestAccess::CheckArc(*plugin);
    }
    ON_CALL(*audioMock, GetSupportedARCTypes(_, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    DisplaySettingsL1TestAccess::CheckArc(*plugin);

    DisplaySettingsL1TestAccess::StartStateTimers(*plugin);
    DisplaySettingsL1TestAccess::SetSubscribed(*plugin, true);
    DisplaySettingsL1TestAccess::SetDeviceDetected(*plugin, true);
    for (const int powerState : {
             Plugin::DisplaySettings::AUDIO_DEVICE_POWER_STATE_UNKNOWN,
             Plugin::DisplaySettings::AUDIO_DEVICE_POWER_STATE_REQUEST,
             Plugin::DisplaySettings::AUDIO_DEVICE_POWER_STATE_STANDBY,
             Plugin::DisplaySettings::AUDIO_DEVICE_POWER_STATE_ON}) {
        DisplaySettingsL1TestAccess::SetPowerState(*plugin, powerState);
        DisplaySettingsL1TestAccess::CheckAudioDetection(*plugin);
        DisplaySettingsL1TestAccess::CheckAudioPower(*plugin);
        DisplaySettingsL1TestAccess::Timer(*plugin);
        DisplaySettingsL1TestAccess::WarmupExpired(*plugin);
    }

    DisplaySettingsL1TestAccess::StartStateTimers(*plugin);
    plugin->onPowerModeChanged(
        Exchange::IPowerManager::POWER_STATE_ON,
        Exchange::IPowerManager::POWER_STATE_STANDBY);
    DisplaySettingsL1TestAccess::StartStateTimers(*plugin);
    DisplaySettingsL1TestAccess::SetSubscribed(*plugin, false);
    DisplaySettingsL1TestAccess::SetDeviceDetected(*plugin, false);
    DisplaySettingsL1TestAccess::CheckAudioDetection(*plugin);
    DisplaySettingsL1TestAccess::CheckAudioPower(*plugin);
    DisplaySettingsL1TestAccess::Timer(*plugin);
}

TEST_F(DisplaySettingsAudioTest, ShortAudioDescriptorCoversTimerAndRoutingAlternates)
{
    InitPlugin();
    ON_CALL(*audioMock, EnableARC(_, _))
        .WillByDefault(Return(Core::ERROR_NONE));
    ON_CALL(*audioMock, SetSAD(_, _, _))
        .WillByDefault(Return(Core::ERROR_NONE));

    JsonArray descriptors;
    descriptors.Add(0x107);
    descriptors.Add(0x30A);
    JsonObject sad;
    sad["shortAudioDescriptor"] = descriptors;

    DisplaySettingsL1TestAccess::SetArcState(
        *plugin, Plugin::DisplaySettings::ARC_STATE_ARC_INITIATED);
    DisplaySettingsL1TestAccess::SetArcEnabled(*plugin, false);
    DisplaySettingsL1TestAccess::SetSadState(
        *plugin, Plugin::DisplaySettings::AUDIO_DEVICE_SAD_REQUESTED);
    DisplaySettingsL1TestAccess::StartSadTimer(*plugin);

    ON_CALL(*audioMock, GetStereoAuto(_, _))
        .WillByDefault(DoAll(SetArgReferee<1>(1),
                             Return(Core::ERROR_NONE)));
    DisplaySettingsL1TestAccess::ShortAudioDescriptor(*plugin, sad);

    DisplaySettingsL1TestAccess::SetSadState(
        *plugin, Plugin::DisplaySettings::AUDIO_DEVICE_SAD_REQUESTED);
    DisplaySettingsL1TestAccess::SetArcEnabled(*plugin, true);
    ON_CALL(*audioMock, GetStereoAuto(_, _))
        .WillByDefault(DoAll(SetArgReferee<1>(0),
                             Return(Core::ERROR_NONE)));
    ON_CALL(*audioMock, GetStereoMode(_, _, _))
        .WillByDefault(DoAll(
            SetArgReferee<1>(Audio::AUDIO_STEREO_PASSTHROUGH),
            Return(Core::ERROR_NONE)));
    DisplaySettingsL1TestAccess::ShortAudioDescriptor(*plugin, sad);

    DisplaySettingsL1TestAccess::SetSadState(
        *plugin, Plugin::DisplaySettings::AUDIO_DEVICE_SAD_REQUESTED);
    ON_CALL(*audioMock, GetStereoAuto(_, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, GetStereoMode(_, _, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, SetStereoMode(_, _, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, SetSAD(_, _, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, EnableARC(_, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    DisplaySettingsL1TestAccess::ShortAudioDescriptor(*plugin, sad);
}

TEST_F(DisplaySettingsAudioTest, HdrResolutionAndDefaultPortMatrix)
{
    InitPlugin();

    const std::vector<int32_t> masks = {
        0, 1, 2, 4, 8, 16, 32, 0x7FFFFFFF,
    };
    for (const int32_t mask : masks) {
        ON_CALL(*videoPortMock, GetTVHDRCapabilities(_, _))
            .WillByDefault(DoAll(SetArgReferee<1>(mask), Return(Core::ERROR_NONE)));
        ON_CALL(*videoPortMock, GetTVSupportedResolutions(_, _))
            .WillByDefault(DoAll(SetArgReferee<1>(mask), Return(Core::ERROR_NONE)));
        ON_CALL(*videoDeviceMock, GetHDRCapabilities(_, _))
            .WillByDefault(DoAll(SetArgReferee<1>(mask), Return(Core::ERROR_NONE)));
        Call("getTvHDRSupport", "{\"videoDisplay\":\"HDMI0\"}");
        Call("getTVHDRCapabilities", "{\"videoDisplay\":\"HDMI0\"}");
        Call("getSupportedTvResolutions", "{\"videoDisplay\":\"HDMI0\"}");
    }

    Call("getConnectedVideoDisplays", "{}");
    Call("getSupportedResolutions", "{}");
    Call("getCurrentResolution", "{}");
    Call("getDefaultResolution", "{}");
    Call("getActiveInput", "{}");
}

TEST_F(DisplaySettingsAudioTest, AudioAndVideoHalFailureMatrix)
{
    InitPlugin();

    const std::vector<std::pair<const char*, const char*>> setters = {
        {"setVolumeLevel", "{\"audioPort\":\"HDMI0\",\"volumeLevel\":\"50\"}"},
        {"setMuted", "{\"audioPort\":\"HDMI0\",\"muted\":\"true\"}"},
        {"setGain", "{\"audioPort\":\"HDMI0\",\"gain\":\"2\"}"},
        {"setAudioDelay", "{\"audioPort\":\"HDMI0\",\"audioDelay\":\"10\"}"},
        {"setBassEnhancer", "{\"audioPort\":\"HDMI0\",\"bassBoost\":\"5\"}"},
        {"setSurroundVirtualizer", "{\"audioPort\":\"HDMI0\",\"boost\":\"10\"}"},
        {"setVolumeLeveller", "{\"audioPort\":\"HDMI0\",\"level\":\"5\"}"},
        {"setDRCMode", "{\"audioPort\":\"HDMI0\",\"DRCMode\":\"1\"}"},
        {"setMISteering", "{\"audioPort\":\"HDMI0\",\"MISteeringEnable\":\"true\"}"},
        {"setDialogEnhancement", "{\"audioPort\":\"HDMI0\",\"enhancerlevel\":\"8\"}"},
        {"setIntelligentEqualizerMode", "{\"audioPort\":\"HDMI0\",\"intelligentEqualizerMode\":\"2\"}"},
        {"setGraphicEqualizerMode", "{\"audioPort\":\"HDMI0\",\"graphicEqualizerMode\":\"3\"}"},
        {"setAssociatedAudioMixing", "{\"audioPort\":\"HDMI0\",\"mixing\":\"true\"}"},
        {"setFaderControl", "{\"audioPort\":\"HDMI0\",\"mixerBalance\":\"0\"}"},
        {"setPrimaryLanguage", "{\"audioPort\":\"HDMI0\",\"lang\":\"eng\"}"},
        {"setSecondaryLanguage", "{\"audioPort\":\"HDMI0\",\"lang\":\"spa\"}"},
    };

    ON_CALL(*audioMock, SetAudioLevel(_, _)).WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, SetAudioMute(_, _)).WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, SetAudioGain(_, _)).WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, SetAudioDelay(_, _)).WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, SetAudioBassEnhancer(_, _)).WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, SetAudioSurroundVirtualizer(_, _)).WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, SetAudioVolumeLeveller(_, _)).WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, SetAudioDRCMode(_, _)).WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, SetAudioMISteering(_, _)).WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, SetAudioDialogEnhancement(_, _)).WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, SetAudioIntelligentEqualizerMode(_, _)).WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, SetAudioGraphicEqualizerMode(_, _)).WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, SetAssociatedAudioMixing(_, _)).WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, SetAudioFaderControl(_, _)).WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, SetAudioPrimaryLanguage(_, _)).WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, SetAudioSecondaryLanguage(_, _)).WillByDefault(Return(Core::ERROR_GENERAL));
    auto expectFailure = [this](const char* method, const char* params) {
        JsonObject response;
        ASSERT_TRUE(response.FromString(Call(method, params)));
        ASSERT_TRUE(response.HasLabel("success"));
        EXPECT_FALSE(response["success"].Boolean()) << method;
    };
    for (const auto& call : setters) {
        SCOPED_TRACE(call.first);
        expectFailure(call.first, call.second);
    }

    ON_CALL(*videoPortMock, SetVideoPortResolution(_, _, _, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*videoPortMock, EnableVideoPort(_, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*videoPortMock, SetPreferredColorDepth(_, _, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*videoPortMock, SetForceHDRMode(_, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*videoDeviceMock, SetVideoDeviceDFC(_, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    expectFailure("setCurrentResolution",
         "{\"videoDisplay\":\"HDMI0\",\"resolution\":\"1080p\",\"persist\":false,\"ignoreEdid\":true}");
    expectFailure("setEnableVideoPort",
         "{\"videoDisplay\":\"HDMI0\",\"enable\":true}");
    expectFailure("setPreferredColorDepth",
         "{\"videoDisplay\":\"HDMI0\",\"colorDepth\":\"10 Bit\"}");
    expectFailure("setForceHDRMode",
         "{\"videoPort\":\"HDMI0\",\"hdr_mode\":\"HDR10\"}");
    expectFailure("setZoomSetting",
         "{\"videoDisplay\":\"HDMI0\",\"zoomSetting\":\"Full\"}");
}

TEST_F(DisplaySettingsAudioTest, DisconnectedAndMissingHandleBranches)
{
    SetHdmiConnected(false);
    SetArcConnected(false);
    SetHeadphoneConnected(false);
    InitPlugin();

    const std::vector<std::string> calls = {
        "getSupportedResolutions", "getActiveInput",
        "getTvHDRSupport", "getCurrentOutputSettings",
        "getConnectedAudioPorts", "getVolumeLevel",
        "getMuted", "getBassEnhancer", "getSinkAtmosCapability",
    };
    for (const std::string& method : calls) {
        SCOPED_TRACE(method);
        Call(method,
             "{\"videoDisplay\":\"HDMI0\",\"audioPort\":\"HEADPHONE0\"}");
    }

    Call("getVolumeLevel", "{\"audioPort\":\"UNKNOWN\"}");
    Call("setVolumeLevel",
         "{\"audioPort\":\"UNKNOWN\",\"volumeLevel\":\"10\"}");
    Call("getCurrentResolution", "{\"videoDisplay\":\"UNKNOWN\"}");
    Call("setCurrentResolution",
         "{\"videoDisplay\":\"UNKNOWN\",\"resolution\":\"1080p\"}");
}

TEST_F(DisplaySettingsAudioTest, GetterUnavailableInterfaceAndDelayDiscoveryBranches)
{
    InitPlugin();

    ON_CALL(*videoPortMock, IsVideoPortDisplayConnected(_, _))
        .WillByDefault(DoAll(SetArgReferee<1>(true), Return(Core::ERROR_NONE)));
    Call("getAudioDelay", "{}");
    Call("getAudioDelay", "{\"audioPort\":\"\"}");
    Call("setAudioDelay", "{\"audioPort\":\"\",\"audioDelay\":\"10\"}");
    Call("setAudioDelay", "{\"audioPort\":\"HDMI0\",\"audioDelay\":\"invalid\"}");
    Call("setAudioDelay", "{\"audioPort\":\"HDMI0\",\"audioDelay\":\"-1\"}");

    DisplaySettingsL1TestAccess::CloseDeviceSettings(*plugin);
    const std::string unavailableParams =
        "{\"audioPort\":\"HDMI0\",\"videoDisplay\":\"HDMI0\",\"videoPort\":\"HDMI0\","
        "\"volumeLevel\":\"50\",\"muted\":\"false\",\"gain\":\"0\",\"audioDelay\":\"10\","
        "\"bassBoost\":\"5\",\"boost\":\"10\",\"level\":\"5\",\"DRCMode\":\"1\","
        "\"MISteeringEnable\":\"true\",\"enhancerlevel\":\"5\","
        "\"intelligentEqualizerMode\":\"1\",\"graphicEqualizerMode\":\"1\","
        "\"mixing\":\"false\",\"mixerBalance\":\"0\",\"lang\":\"eng\","
        "\"ms12AudioProfile\":\"movie\",\"compresionLevel\":\"5\","
        "\"dolbyVolumeMode\":\"false\",\"enable\":\"true\",\"encoding\":\"PCM\","
        "\"zoomSetting\":\"FULL\",\"resolution\":\"1080p\","
        "\"colorDepth\":\"8 Bit\",\"hdr_mode\":\"HDR10\",\"codec\":\"HEVC\"}";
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
        SCOPED_TRACE(method);
        Call(method, unavailableParams);
    }
}

TEST_F(DisplaySettingsAudioTest, SetDrcModeCoversUnavailableAudioInterface)
{
    InitPlugin();
    ASSERT_NE(INVALID_DS_HANDLE,
              plugin->getCachedAudioPortHandle("HDMI0"));

    DisplaySettingsL1TestAccess::CloseDeviceSettings(*plugin);
    DisplaySettingsL1TestAccess::RestoreCachedAudioHandle(
        *plugin, "HDMI0", kHdmiHandle);
    EXPECT_EQ(kHdmiHandle, plugin->getCachedAudioPortHandle("HDMI0"));

    JsonObject result;
    ASSERT_TRUE(result.FromString(Call(
        "setDRCMode",
        "{\"audioPort\":\"HDMI0\",\"DRCMode\":\"1\"}")));
    ASSERT_TRUE(result.HasLabel("success"));
    EXPECT_FALSE(result["success"].Boolean());
}

TEST_F(DisplaySettingsAudioTest, CoversMissingInterfacesAndHandlesLineByLine)
{
    ON_CALL(*audioMock, GetAudioPort(_, _, _))
        .WillByDefault([](const AudioPort, const int32_t,
                          int32_t& handle) {
            handle = INVALID_DS_HANDLE;
            return Core::ERROR_NONE;
        });
    ON_CALL(*videoPortMock, GetVideoPort(_, _, _))
        .WillByDefault([](const VideoPortApi::VideoPort, const int32_t,
                          int32_t& handle) {
            handle = INVALID_DS_HANDLE;
            return Core::ERROR_NONE;
        });
    ON_CALL(*displayMock, GetDisplay(_, _, _))
        .WillByDefault([](const DisplayApi::DisplayPortType, const int32_t,
                          int32_t& handle) {
            handle = INVALID_DS_HANDLE;
            return Core::ERROR_NONE;
        });
    ON_CALL(*videoDeviceMock, GetVideoDeviceHandle(_, _))
        .WillByDefault(DoAll(SetArgReferee<1>(INVALID_DS_HANDLE),
                             Return(Core::ERROR_NONE)));
    InitPlugin();

    DisplaySettingsL1TestAccess::InitAudioPorts(*plugin);
    for (const char* method : {
             "getSoundMode", "setSoundMode",
             "setEnableAudioPort", "getSinkAtmosCapability",
             "setAudioAtmosOutputMode", "getPreferredColorDepth",
             "setPreferredColorDepth", "getVolumeLeveller",
             "setVolumeLeveller", "getSurroundVirtualizer",
             "setSurroundVirtualizer"}) {
        const std::string params =
            "{\"audioPort\":\"HDMI0\",\"soundMode\":\"auto\","
            "\"enable\":true,\"videoDisplay\":\"HDMI0\","
            "\"colorDepth\":\"8 Bit\",\"mode\":\"1\","
            "\"level\":\"5\",\"boost\":\"10\"}";
        Call(method, params);
    }
    CallV2("getVolumeLeveller", "{\"audioPort\":\"HDMI0\"}");
    CallV2("setVolumeLeveller",
           "{\"audioPort\":\"HDMI0\",\"mode\":\"1\",\"level\":\"5\"}");
    CallV2("getSurroundVirtualizer", "{\"audioPort\":\"HDMI0\"}");
    CallV2("setSurroundVirtualizer",
           "{\"audioPort\":\"HDMI0\",\"mode\":\"1\",\"boost\":\"10\"}");

    DisplaySettingsL1TestAccess::CloseDeviceSettings(*plugin);
    DisplaySettingsL1TestAccess::InitAudioPorts(*plugin);
    Call("getSoundMode", "{\"audioPort\":\"HDMI0\"}");
    Call("setSoundMode",
         "{\"audioPort\":\"HDMI0\",\"soundMode\":\"auto\"}");
    Call("getSinkAtmosCapability", "{\"audioPort\":\"HDMI0\"}");
    Call("setAudioAtmosOutputMode", "{\"enable\":true}");
    CallV2("getVolumeLeveller", "{\"audioPort\":\"HDMI0\"}");
    CallV2("setVolumeLeveller",
           "{\"audioPort\":\"HDMI0\",\"mode\":\"1\",\"level\":\"5\"}");
    CallV2("getSurroundVirtualizer", "{\"audioPort\":\"HDMI0\"}");
    CallV2("setSurroundVirtualizer",
           "{\"audioPort\":\"HDMI0\",\"mode\":\"1\",\"boost\":\"10\"}");
}

TEST_F(DisplaySettingsAudioTest, CoversSoundModeAndEnableAudioExactFailureBranches)
{
    ON_CALL(*powerMock, GetPowerState(_, _))
        .WillByDefault([this](Exchange::IPowerManager::PowerState& current,
                              Exchange::IPowerManager::PowerState& previous) {
            current = Exchange::IPowerManager::POWER_STATE_ON;
            previous = Exchange::IPowerManager::POWER_STATE_STANDBY;
            {
                std::lock_guard<std::mutex> lock(powerMutex);
                ++powerStateQueries;
            }
            powerCv.notify_all();
            return Core::ERROR_NONE;
        });
    InitPlugin();

    SetArcConnected(true);
    DisplaySettingsL1TestAccess::SetDeviceConnected(*plugin, true);
    DisplaySettingsL1TestAccess::SetDeviceType(
        *plugin, static_cast<int>(
            Audio::AudioARCType::AUDIO_ARCTYPE_ARC));

    ON_CALL(*audioMock, SetStereoAuto(_, _, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, SetStereoMode(_, _, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    for (const char* mode : {
             "stereo", "surround", "passthru", "auto"}) {
        JsonObject parameters;
        parameters["audioPort"] = "HDMI_ARC0";
        parameters["soundMode"] = mode;
        parameters["persist"] = true;
        std::string encoded;
        parameters.ToString(encoded);
        Call("setSoundMode", encoded);
    }

    ON_CALL(*audioMock, SetStereoAuto(_, _, _))
        .WillByDefault(Return(Core::ERROR_NONE));
    ON_CALL(*audioMock, SetStereoMode(_, _, _))
        .WillByDefault(Return(Core::ERROR_NONE));
    ON_CALL(*videoPortMock, GetVideoPortDisplaySurroundMode(_, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    Call("setSoundMode",
         "{\"audioPort\":\"HDMI0\",\"soundMode\":\"auto\"}");

    ON_CALL(*audioMock, GetAudioEnablePersist(_, _, _))
        .WillByDefault(DoAll(SetArgReferee<1>(true),
                             Return(Core::ERROR_NONE)));
    ON_CALL(*audioMock, GetStereoAuto(kArcHandle, _))
        .WillByDefault(DoAll(SetArgReferee<1>(1),
                             Return(Core::ERROR_GENERAL)));
    ON_CALL(*audioMock, GetStereoMode(kArcHandle, _, _))
        .WillByDefault(DoAll(
            SetArgReferee<1>(Audio::AUDIO_STEREO_PASSTHROUGH),
            Return(Core::ERROR_GENERAL)));
    ON_CALL(*audioMock, SetSAD(_, _, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, SetStereoAuto(kArcHandle, _, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, SetStereoMode(kArcHandle, _, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, EnableARC(_, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    DisplaySettingsL1TestAccess::SetArcEnabled(*plugin, false);
    for (const int sadState : {
             Plugin::DisplaySettings::AUDIO_DEVICE_SAD_RECEIVED,
             Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UPDATED,
             Plugin::DisplaySettings::AUDIO_DEVICE_SAD_REQUESTED}) {
        DisplaySettingsL1TestAccess::SetSadState(*plugin, sadState);
        Call("setEnableAudioPort",
             "{\"audioPort\":\"HDMI_ARC0\",\"enable\":true}");
    }

    DisplaySettingsL1TestAccess::SetArcEnabled(*plugin, true);
    DisplaySettingsL1TestAccess::SetDeviceConnected(*plugin, false);
    Call("setEnableAudioPort",
         "{\"audioPort\":\"HDMI_ARC0\",\"enable\":false}");
}

TEST_F(DisplaySettingsAudioTest, CoversExactColorRepeaterDuckingAndEventFailures)
{
    InitPlugin();

    const std::vector<std::pair<
        VideoPortApi::DisplayColorDepth, const char*>> depths = {
        {VideoPortApi::DisplayColorDepth::DS_DISPLAY_COLORDEPTH_8BIT,
         "8 Bit"},
        {VideoPortApi::DisplayColorDepth::DS_DISPLAY_COLORDEPTH_10BIT,
         "10 Bit"},
        {VideoPortApi::DisplayColorDepth::DS_DISPLAY_COLORDEPTH_12BIT,
         "12 Bit"},
        {VideoPortApi::DisplayColorDepth::DS_DISPLAY_COLORDEPTH_AUTO,
         "Auto"},
        {VideoPortApi::DisplayColorDepth::DS_DISPLAY_COLORDEPTH_UNKNOWN,
         "Unknown"}
    };
    for (const auto& depth : depths) {
        ON_CALL(*videoPortMock, GetPreferredColorDepth(_, _, _))
            .WillByDefault(DoAll(
                SetArgReferee<1>(depth.first), Return(Core::ERROR_NONE)));
        Call("getPreferredColorDepth",
             "{\"videoDisplay\":\"HDMI0\",\"persist\":false}");
    }
    ON_CALL(*videoPortMock, GetPreferredColorDepth(_, _, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    Call("getPreferredColorDepth", "{\"videoDisplay\":\"HDMI0\"}");

    for (const bool repeater : {false, true}) {
        ON_CALL(*displayMock, GetDisplayEdid(_, _, _))
            .WillByDefault(
                [repeater](
                    const int32_t,
                    DisplayApi::DisplayEDID& edid,
                    DisplayApi::IDSVideoPortResolutionIterator*& iterator) {
                    edid.isRepeater = repeater;
                    iterator = nullptr;
                    return Core::ERROR_NONE;
                });
        Call("isConnectedDeviceRepeater", "{}");
    }
    ON_CALL(*displayMock, GetDisplayEdid(_, _, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    Call("isConnectedDeviceRepeater", "{}");
    ON_CALL(*displayMock, GetDisplay(_, _, _))
        .WillByDefault(DoAll(
            SetArgReferee<2>(INVALID_DS_HANDLE), Return(Core::ERROR_NONE)));
    Call("isConnectedDeviceRepeater", "{}");
    ON_CALL(*videoPortMock, IsVideoPortDisplayConnected(_, _))
        .WillByDefault(DoAll(SetArgReferee<1>(false),
                             Return(Core::ERROR_NONE)));
    Call("isConnectedDeviceRepeater", "{}");

    ON_CALL(*audioMock, SetAudioDucking(_, _, _, _))
        .WillByDefault(Return(Core::ERROR_NONE));
    const std::vector<std::string> invalidDucking = {
        "{\"mode\":\"attenuate\",\"enable\":true,\"relative\":true,"
            "\"volume\":-0.1}",
        "{\"mode\":\"raw\",\"action\":\"start\",\"duckingType\":\"absolute\","
            "\"level\":-1}",
        "{\"mode\":\"raw\",\"action\":\"invalid\",\"duckingType\":\"absolute\","
            "\"level\":50}",
        "{\"mode\":\"raw\",\"action\":\"stop\",\"duckingType\":\"invalid\","
            "\"level\":50}",
        "{\"mode\":\"raw\",\"action\":\"start\",\"duckingType\":\"absolute\"}",
        "{\"audioPort\":\"missing\",\"mode\":\"mute\",\"mute\":true}"
    };
    for (const auto& request : invalidDucking) {
        Call("setAudioDucking", request);
    }
    ON_CALL(*audioMock, SetAudioDucking(_, _, _, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    Call("setAudioDucking",
         "{\"audioPort\":\"HDMI0\",\"mode\":\"mute\",\"mute\":true}");

    DisplaySettingsL1TestAccess::CloseDeviceSettings(*plugin);
    VideoPortApi::ResolutionChange change;
    change.width = 3840;
    change.height = 2160;
    videoPortNotification->OnResolutionPostChange(change);
}

TEST_F(DisplaySettingsAudioTest, CacheHitAndPopulatedIteratorBranches)
{
    InitPlugin();

    ON_CALL(*videoPortMock, GetTVSupportedResolutions(_, _))
        .WillByDefault(DoAll(SetArgReferee<1>(0x7FFFFFFF), Return(Core::ERROR_NONE)));
    ON_CALL(*videoDeviceMock, GetHDRCapabilities(_, _))
        .WillByDefault(DoAll(SetArgReferee<1>(0x3F), Return(Core::ERROR_NONE)));
    ON_CALL(*audioMock, IsAudioOutputConnected(_, _))
        .WillByDefault(DoAll(SetArgReferee<1>(true), Return(Core::ERROR_NONE)));

    Call("getSupportedTvResolutions", "{\"videoDisplay\":\"HDMI0\"}");
    Call("getSettopHDRSupport", "{}");
    Call("getSettopHDRSupport", "{}");
    Call("getConnectedVideoDisplays", "{}");
    Call("getConnectedVideoDisplays", "{}");
    Call("getConnectedAudioPorts", "{}");
    Call("getConnectedAudioPorts", "{}");
}

TEST_F(DisplaySettingsAudioTest, SoundModeMatrixCoversPortAndFailureAlternates)
{
    const auto invoke = [this](const char* port, const char* mode,
                               bool persist) {
        JsonObject parameters;
        parameters["audioPort"] = port;
        parameters["soundMode"] = mode;
        parameters["persist"] = persist;
        std::string params;
        parameters.ToString(params);
        const std::string response = Call("setSoundMode", params);
        JsonObject result;
        EXPECT_TRUE(result.FromString(response));
        EXPECT_TRUE(result.HasLabel("success"));
    };

    ON_CALL(*audioMock, SetStereoAuto(_, _, _))
        .WillByDefault(Return(Core::ERROR_NONE));
    ON_CALL(*audioMock, SetStereoMode(_, _, _))
        .WillByDefault(Return(Core::ERROR_NONE));
    InitPlugin();

    const std::vector<const char*> modes = {
        "mono", "stereo", "surround", "passthru",
        "dolbydigital", "dolbydigitalplus",
        "dolby digital 5.1", "auto"
    };
    for (const char* mode : modes) {
        invoke("HDMI0", mode, true);
        invoke("SPDIF0", mode, false);
        invoke("HEADPHONE0", mode, true);
    }

    SetArcConnected(true);
    DisplaySettingsL1TestAccess::SetDeviceConnected(*plugin, true);
    DisplaySettingsL1TestAccess::SetDeviceType(
        *plugin, static_cast<int>(Audio::AudioARCType::AUDIO_ARCTYPE_ARC));
    for (const char* mode : {"stereo", "surround", "passthru", "auto"}) {
        DisplaySettingsL1TestAccess::SetSadState(
            *plugin, Plugin::DisplaySettings::AUDIO_DEVICE_SAD_CLEARED);
        invoke("HDMI_ARC0", mode, true);
    }

    DisplaySettingsL1TestAccess::SetSadState(
        *plugin, Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UPDATED);
    DisplaySettingsL1TestAccess::SetDeviceType(
        *plugin, static_cast<int>(Audio::AudioARCType::AUDIO_ARCTYPE_EARC));
    invoke("HDMI_ARC0", "auto", false);

    ON_CALL(*audioMock, SetStereoMode(_, _, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    invoke("HDMI0", "stereo", false);
    ON_CALL(*videoPortMock, GetVideoPortDisplaySurroundMode(_, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    invoke("HDMI0", "auto", true);

    JsonObject omitted;
    omitted["soundMode"] = "stereo";
    std::string omittedParams;
    omitted.ToString(omittedParams);
    Call("setSoundMode", omittedParams);
}

TEST_F(DisplaySettingsAudioTest, SoundModeGetterCoversEveryStereoAndConnectionAlternate)
{
    const std::vector<StereoMode> modes = {
        Audio::AUDIO_STEREO_MONO,
        Audio::AUDIO_STEREO_STEREO,
        Audio::AUDIO_STEREO_SURROUND,
        Audio::AUDIO_STEREO_DD,
        Audio::AUDIO_STEREO_DDPLUS,
        Audio::AUDIO_STEREO_PASSTHROUGH
    };
    InitPlugin();

    for (size_t index = 0; index < modes.size(); ++index) {
        SetStereoMode(kHdmiHandle, modes[index]);
        SetStereoAuto(kHdmiHandle, static_cast<int32_t>(index == 2));
        (void)SoundMode("{\"audioPort\":\"HDMI0\"}");
    }

    SetHdmiConnected(false);
    (void)SoundMode("{\"audioPort\":\"HDMI0\"}");
    (void)SoundMode("{\"audioPort\":\"SPDIF0\"}");
    (void)SoundMode("{\"audioPort\":\"HEADPHONE0\"}");
    SetArcConnected(false);
    (void)SoundMode("{\"audioPort\":\"HDMI_ARC0\"}");

    ON_CALL(*audioMock, GetStereoMode(_, _, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, GetStereoAuto(_, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    (void)SoundMode("{\"audioPort\":\"HDMI0\"}");
}

TEST_F(DisplaySettingsAudioTest, VideoCodecInfoCoversProfilesAndFailures)
{
    ON_CALL(*videoDeviceMock, GetCodecInfo(_, _, _))
        .WillByDefault(
            [](const int32_t, const VideoDevice::VideoCodec,
               CodecIterator*& iterator) -> Core::hresult {
                const std::list<CodecProfile> profiles = {
                    {VideoDevice::DS_VIDEO_CODEC_HEVC_PROFILE_MAIN, 4.1F},
                    {VideoDevice::DS_VIDEO_CODEC_HEVC_PROFILE_MAIN10, 5.2F},
                    {VideoDevice::DS_VIDEO_CODEC_HEVC_PROFILE_MAIN_STILLPICTURE, 6.3F},
                    {static_cast<VideoDevice::VideoCodecHEVCProfile>(99), 9.9F}
                };
                iterator =
                    Core::Service<CodecIteratorImpl>::Create<CodecIterator>(
                        profiles);
                return Core::ERROR_NONE;
            });
    InitPlugin();

    for (const char* codec : {
             "MPEGH-Part2", "HEVC", "MPEG4-Part10", "H264", "MPEG2"}) {
        JsonObject parameters;
        parameters["codec"] = codec;
        std::string params;
        parameters.ToString(params);
        JsonObject result;
        ASSERT_TRUE(result.FromString(Call("getVideoCodecInfo", params)));
        ASSERT_TRUE(result.HasLabel("success"));
        EXPECT_TRUE(result["success"].Boolean());
        ASSERT_TRUE(result.HasLabel("entries"));
        EXPECT_EQ(4u, result["entries"].Array().Length());
        ASSERT_TRUE(result.HasLabel("numberOfEntries"));
        EXPECT_EQ(4, result["numberOfEntries"].Number());
    }

    ON_CALL(*videoDeviceMock, GetCodecInfo(_, _, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    Call("getVideoCodecInfo", "{\"codec\":\"HEVC\"}");
    Call("getVideoCodecInfo", "{\"codec\":\"VP9\"}");
}

TEST_F(DisplaySettingsAudioTest, TransfersAudioFormatMappingsAndPortScenarios)
{
    ON_CALL(*powerMock, GetPowerState(_, _))
        .WillByDefault([this](Exchange::IPowerManager::PowerState& current,
                              Exchange::IPowerManager::PowerState& previous) {
            current = Exchange::IPowerManager::POWER_STATE_ON;
            previous = Exchange::IPowerManager::POWER_STATE_STANDBY;
            {
                std::lock_guard<std::mutex> lock(powerMutex);
                ++powerStateQueries;
            }
            powerCv.notify_all();
            return Core::ERROR_NONE;
        });
    InitPlugin();

    const std::vector<std::pair<Audio::AudioFormat, const char*>> formats = {
        {Audio::AudioFormat::AUDIO_FORMAT_NONE, "NONE"},
        {Audio::AudioFormat::AUDIO_FORMAT_PCM, "PCM"},
        {Audio::AudioFormat::AUDIO_FORMAT_DOLBY_AC3, "DOLBY AC3"},
        {Audio::AudioFormat::AUDIO_FORMAT_DOLBY_EAC3, "DOLBY EAC3"},
        {Audio::AudioFormat::AUDIO_FORMAT_DOLBY_AC4, "DOLBY AC4"},
        {Audio::AudioFormat::AUDIO_FORMAT_DOLBY_TRUEHD, "DOLBY TRUEHD"},
        {Audio::AudioFormat::AUDIO_FORMAT_DOLBY_MAT, "DOLBY MAT"},
        {Audio::AudioFormat::AUDIO_FORMAT_DOLBY_EAC3_ATMOS,
         "DOLBY EAC3 ATMOS"},
        {Audio::AudioFormat::AUDIO_FORMAT_DOLBY_TRUEHD_ATMOS,
         "DOLBY TRUEHD ATMOS"},
        {Audio::AudioFormat::AUDIO_FORMAT_DOLBY_MAT_ATMOS,
         "DOLBY MAT ATMOS"},
        {Audio::AudioFormat::AUDIO_FORMAT_DOLBY_AC4_ATMOS,
         "DOLBY AC4 ATMOS"},
        {Audio::AudioFormat::AUDIO_FORMAT_AAC, "AAC"},
        {Audio::AudioFormat::AUDIO_FORMAT_VORBIS, "VORBIS"},
        {Audio::AudioFormat::AUDIO_FORMAT_WMA, "WMA"},
        {static_cast<Audio::AudioFormat>(99), "UNKNOWN"}
    };
    for (const auto& format : formats) {
        ON_CALL(*audioMock, GetAudioFormat(_, _))
            .WillByDefault(DoAll(
                SetArgReferee<1>(format.first), Return(Core::ERROR_NONE)));
        JsonObject result;
        ASSERT_TRUE(result.FromString(
            Call("getAudioFormat", "{\"audioPort\":\"HDMI0\"}")));
        ASSERT_TRUE(result.HasLabel("success"));
        EXPECT_TRUE(result["success"].Boolean());
        EXPECT_EQ(format.second,
                  result["currentAudioFormat"].String());
    }

    const auto setPort = [this](const char* port, bool enable,
                                bool expected) {
        JsonObject parameters;
        parameters["audioPort"] = port;
        parameters["enable"] = enable;
        std::string params;
        parameters.ToString(params);
        JsonObject result;
        ASSERT_TRUE(result.FromString(
            Call("setEnableAudioPort", params)));
        ASSERT_TRUE(result.HasLabel("success"));
        EXPECT_EQ(expected, result["success"].Boolean()) << port;
    };

    ON_CALL(*audioMock, SetAudioEnablePersist(_, _, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, EnableAudioPort(_, _))
        .WillByDefault(Return(Core::ERROR_NONE));
    ON_CALL(*audioMock, IsAudioMuted(_, _))
        .WillByDefault(DoAll(SetArgReferee<1>(true),
                             Return(Core::ERROR_NONE)));
    ON_CALL(*audioMock, SetAudioMute(_, _))
        .WillByDefault(Return(Core::ERROR_NONE));
    for (const char* port : {
             "HDMI0", "SPDIF0", "SPEAKER0", "HEADPHONE0"}) {
        setPort(port, true, true);
        setPort(port, false, true);
    }

    ON_CALL(*audioMock, SetAudioMute(_, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    setPort("HDMI0", true, true);
    ON_CALL(*audioMock, IsAudioMuted(_, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    setPort("SPDIF0", true, true);
    ON_CALL(*audioMock, EnableAudioPort(_, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    setPort("HEADPHONE0", false, false);
    setPort("missing", false, false);
}

TEST_F(DisplaySettingsAudioTest, ExpandsSoundModeAndArcPortFailureMatrix)
{
    ON_CALL(*powerMock, GetPowerState(_, _))
        .WillByDefault([this](Exchange::IPowerManager::PowerState& current,
                              Exchange::IPowerManager::PowerState& previous) {
            current = Exchange::IPowerManager::POWER_STATE_ON;
            previous = Exchange::IPowerManager::POWER_STATE_STANDBY;
            {
                std::lock_guard<std::mutex> lock(powerMutex);
                ++powerStateQueries;
            }
            powerCv.notify_all();
            return Core::ERROR_NONE;
        });
    ON_CALL(*audioMock, SetStereoAuto(_, _, _))
        .WillByDefault(Return(Core::ERROR_NONE));
    ON_CALL(*audioMock, SetStereoMode(_, _, _))
        .WillByDefault(Return(Core::ERROR_NONE));
    ON_CALL(*audioMock, EnableARC(_, _))
        .WillByDefault(Return(Core::ERROR_NONE));
    InitPlugin();

    const auto invokeSound = [this](const char* port, const char* mode,
                                    bool persist, bool expected) {
        JsonObject parameters;
        parameters["audioPort"] = port;
        parameters["soundMode"] = mode;
        parameters["persist"] = persist;
        std::string params;
        parameters.ToString(params);
        JsonObject result;
        ASSERT_TRUE(result.FromString(Call("setSoundMode", params)));
        ASSERT_TRUE(result.HasLabel("success"));
        EXPECT_EQ(expected, result["success"].Boolean()) << port << ": " << mode;
    };

    for (const char* port : {
             "HDMI0", "SPDIF0", "SPEAKER0", "HEADPHONE0"}) {
        for (const char* mode : {
                 "mono", "stereo", "surround", "passthru",
                 "dolbydigital", "dolbydigitalplus", "auto"}) {
            invokeSound(port, mode, false, true);
        }
    }
    invokeSound("missing", "stereo", false, false);
    invokeSound("HDMI0", "unsupported", false, true);

    SetArcConnected(true);
    DisplaySettingsL1TestAccess::SetDeviceConnected(*plugin, true);
    DisplaySettingsL1TestAccess::SetDeviceType(
        *plugin, static_cast<int>(
            Audio::AudioARCType::AUDIO_ARCTYPE_ARC));
    for (const int sadState : {
             Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UNKNOWN,
             Plugin::DisplaySettings::AUDIO_DEVICE_SAD_CLEARED,
             Plugin::DisplaySettings::AUDIO_DEVICE_SAD_REQUESTED,
             Plugin::DisplaySettings::AUDIO_DEVICE_SAD_RECEIVED,
             Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UPDATED}) {
        DisplaySettingsL1TestAccess::SetSadState(*plugin, sadState);
        invokeSound("HDMI_ARC0", "passthru", true, true);
        invokeSound("HDMI_ARC0", "stereo", false, true);
        invokeSound("HDMI_ARC0", "auto", true, true);
    }

    ON_CALL(*audioMock, SetStereoAuto(_, _, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    invokeSound("HDMI0", "auto", true, false);
    ON_CALL(*audioMock, SetStereoAuto(_, _, _))
        .WillByDefault(Return(Core::ERROR_NONE));
    ON_CALL(*audioMock, SetStereoMode(_, _, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    invokeSound("SPDIF0", "stereo", false, false);
}

TEST_F(DisplaySettingsAudioTest, CoversInitHotPlugConnectedAndSadTransitions)
{
    ON_CALL(*powerMock, GetPowerState(_, _))
        .WillByDefault([this](Exchange::IPowerManager::PowerState& current,
                              Exchange::IPowerManager::PowerState& previous) {
            current = Exchange::IPowerManager::POWER_STATE_ON;
            previous = Exchange::IPowerManager::POWER_STATE_STANDBY;
            {
                std::lock_guard<std::mutex> lock(powerMutex);
                ++powerStateQueries;
            }
            powerCv.notify_all();
            return Core::ERROR_NONE;
        });
    ON_CALL(*audioMock, GetAudioEnablePersist(_, _, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    InitPlugin();

    DisplaySettingsL1TestAccess::InitAudioPorts(*plugin);

    ON_CALL(*audioMock, GetAudioEnablePersist(_, _, _))
        .WillByDefault(DoAll(SetArgReferee<1>(true),
                             Return(Core::ERROR_NONE)));
    ON_CALL(*audioMock, GetAudioHDMIARCPortId(kArcHandle, _))
        .WillByDefault(DoAll(SetArgReferee<1>(1),
                             Return(Core::ERROR_NONE)));
    DisplaySettingsL1TestAccess::InitAudioPorts(*plugin);

    SetArcConnected(false);
    DisplaySettingsL1TestAccess::SetDeviceConnected(*plugin, true);
    DisplaySettingsL1TestAccess::SetDeviceType(
        *plugin, static_cast<int>(
            Audio::AudioARCType::AUDIO_ARCTYPE_ARC));
    DisplaySettingsL1TestAccess::SetArcEnabled(*plugin, false);
    JsonObject connected;
    ASSERT_TRUE(connected.FromString(
        Call("getConnectedAudioPorts", "{}")));
    EXPECT_TRUE(connected["success"].Boolean());
    EXPECT_FALSE(DisplaySettingsL1TestAccess::SetUpArcRouting(
        *plugin, false));

    JsonObject missingSad;
    DisplaySettingsL1TestAccess::SetSadState(
        *plugin, Plugin::DisplaySettings::AUDIO_DEVICE_SAD_REQUESTED);
    DisplaySettingsL1TestAccess::ShortAudioDescriptor(
        *plugin, missingSad);

    JsonArray descriptors;
    descriptors.Add(0x107);
    descriptors.Add(0x106);
    JsonObject sad;
    sad["shortAudioDescriptor"] = descriptors;
    for (const int routingState : {
             Plugin::DisplaySettings::ARC_STATE_ARC_INITIATED,
             Plugin::DisplaySettings::ARC_STATE_ARC_TERMINATED}) {
        for (const bool arcEnabled : {false, true}) {
            DisplaySettingsL1TestAccess::SetArcState(
                *plugin, routingState);
            DisplaySettingsL1TestAccess::SetArcEnabled(
                *plugin, arcEnabled);
            DisplaySettingsL1TestAccess::SetSadState(
                *plugin, Plugin::DisplaySettings::AUDIO_DEVICE_SAD_REQUESTED);
            ON_CALL(*audioMock, GetStereoAuto(kArcHandle, _))
                .WillByDefault(DoAll(
                    SetArgReferee<1>(arcEnabled ? 0 : 1),
                    Return(Core::ERROR_NONE)));
            ON_CALL(*audioMock, GetStereoMode(kArcHandle, _, _))
                .WillByDefault(DoAll(
                    SetArgReferee<1>(
                        Audio::AUDIO_STEREO_PASSTHROUGH),
                    Return(Core::ERROR_NONE)));
            DisplaySettingsL1TestAccess::StartSadTimer(*plugin);
            DisplaySettingsL1TestAccess::ShortAudioDescriptor(*plugin, sad);
        }
    }

    ON_CALL(*audioMock, SetSAD(_, _, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, GetStereoAuto(_, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, GetStereoMode(_, _, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, SetStereoAuto(_, _, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, SetStereoMode(_, _, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, EnableARC(_, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    DisplaySettingsL1TestAccess::SetArcState(
        *plugin, Plugin::DisplaySettings::ARC_STATE_ARC_INITIATED);
    DisplaySettingsL1TestAccess::SetArcEnabled(*plugin, false);
    DisplaySettingsL1TestAccess::SetSadState(
        *plugin, Plugin::DisplaySettings::AUDIO_DEVICE_SAD_REQUESTED);
    DisplaySettingsL1TestAccess::StartSadTimer(*plugin);
    DisplaySettingsL1TestAccess::ShortAudioDescriptor(*plugin, sad);
}

TEST_F(DisplaySettingsAudioTest, CoversRemainingAudioHalAndInitBranches)
{
    ON_CALL(*powerMock, GetPowerState(_, _))
        .WillByDefault([this](Exchange::IPowerManager::PowerState& current,
                              Exchange::IPowerManager::PowerState& previous) {
            current = Exchange::IPowerManager::POWER_STATE_ON;
            previous = Exchange::IPowerManager::POWER_STATE_STANDBY;
            {
                std::lock_guard<std::mutex> lock(powerMutex);
                ++powerStateQueries;
            }
            powerCv.notify_all();
            return Core::ERROR_NONE;
        });
    InitPlugin();

    const auto invoke = [this](const char* method, const std::string& params,
                               bool expectSuccessField = true) {
        JsonObject result;
        ASSERT_TRUE(result.FromString(Call(method, params)));
        EXPECT_EQ(expectSuccessField, result.HasLabel("success"));
    };

    ON_CALL(*audioMock, SetStereoAuto(_, _, _))
        .WillByDefault(Return(Core::ERROR_NONE));
    ON_CALL(*audioMock, SetStereoMode(_, _, _))
        .WillByDefault(Return(Core::ERROR_NONE));

    for (const bool connected : {true, false}) {
        SetHdmiConnected(connected);
        SetHeadphoneConnected(connected);
        invoke("setSoundMode",
               "{\"audioPort\":\"HDMI0\",\"soundMode\":\"passthru\","
               "\"persist\":true}");
        invoke("setSoundMode",
               "{\"audioPort\":\"HEADPHONE0\",\"soundMode\":\"auto\","
               "\"persist\":false}");
        invoke("getSoundMode", "{\"audioPort\":\"HDMI0\"}");
        invoke("getSoundMode", "{}");
    }

    SetHdmiConnected(true);
    ON_CALL(*audioMock, GetStereoAuto(_, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, GetStereoMode(_, _, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    invoke("getSoundMode", "{\"audioPort\":\"HDMI0\"}");
    invoke("getSoundMode", "{\"audioPort\":\"SPDIF0\"}");
    invoke("getSoundMode", "{\"audioPort\":\"missing\"}");

    ON_CALL(*videoPortMock, GetVideoPortDisplaySurroundMode(_, _))
        .WillByDefault(DoAll(
            SetArgReferee<1>(
                VideoPortApi::DS_VIDEO_PORT_SURROUNDMODE_NONE),
            Return(Core::ERROR_NONE)));
    ON_CALL(*audioMock, SetStereoAuto(_, _, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    invoke("setSoundMode",
           "{\"audioPort\":\"HDMI0\",\"soundMode\":\"auto\"}");
    ON_CALL(*audioMock, SetStereoAuto(_, _, _))
        .WillByDefault(Return(Core::ERROR_NONE));
    ON_CALL(*videoPortMock, GetVideoPortDisplaySurroundMode(_, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    invoke("setSoundMode",
           "{\"audioPort\":\"HDMI0\",\"soundMode\":\"auto\"}");

    ON_CALL(*audioMock, SetAudioEnablePersist(_, _, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, EnableAudioPort(_, _))
        .WillByDefault(Return(Core::ERROR_NONE));
    ON_CALL(*audioMock, IsAudioMuted(_, _))
        .WillByDefault(DoAll(SetArgReferee<1>(false),
                             Return(Core::ERROR_NONE)));
    invoke("setEnableAudioPort",
           "{\"audioPort\":\"HDMI0\",\"enable\":true}");
    ON_CALL(*audioMock, IsAudioMuted(_, _))
        .WillByDefault(DoAll(SetArgReferee<1>(true),
                             Return(Core::ERROR_GENERAL)));
    invoke("setEnableAudioPort",
           "{\"audioPort\":\"SPDIF0\",\"enable\":true}");
    ON_CALL(*audioMock, IsAudioMuted(_, _))
        .WillByDefault(DoAll(SetArgReferee<1>(true),
                             Return(Core::ERROR_NONE)));
    ON_CALL(*audioMock, SetAudioMute(_, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    invoke("setEnableAudioPort",
           "{\"audioPort\":\"SPEAKER0\",\"enable\":true}");
    invoke("setEnableAudioPort",
           "{\"audioPort\":\"HEADPHONE0\",\"enable\":\"invalid\"}");
    invoke("setEnableAudioPort",
           "{\"audioPort\":\"missing\",\"enable\":false}");

    DisplaySettingsL1TestAccess::SetDeviceConnected(*plugin, true);
    DisplaySettingsL1TestAccess::SetDeviceType(
        *plugin, static_cast<int>(
            Audio::AudioARCType::AUDIO_ARCTYPE_EARC));
    DisplaySettingsL1TestAccess::SetArcEnabled(*plugin, false);
    ON_CALL(*audioMock, EnableARC(_, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    invoke("setEnableAudioPort",
           "{\"audioPort\":\"HDMI_ARC0\",\"enable\":true}");
    DisplaySettingsL1TestAccess::SetArcEnabled(*plugin, true);
    invoke("setEnableAudioPort",
           "{\"audioPort\":\"HDMI_ARC0\",\"enable\":false}");

    DisplaySettingsL1TestAccess::SetDeviceType(
        *plugin, static_cast<int>(
            Audio::AudioARCType::AUDIO_ARCTYPE_ARC));
    DisplaySettingsL1TestAccess::SetArcEnabled(*plugin, false);
    ON_CALL(*audioMock, GetStereoAuto(_, _))
        .WillByDefault(DoAll(SetArgReferee<1>(1),
                             Return(Core::ERROR_GENERAL)));
    ON_CALL(*audioMock, GetStereoMode(_, _, _))
        .WillByDefault(DoAll(
            SetArgReferee<1>(Audio::AUDIO_STEREO_PASSTHROUGH),
            Return(Core::ERROR_GENERAL)));
    for (const int sadState : {
             Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UNKNOWN,
             Plugin::DisplaySettings::AUDIO_DEVICE_SAD_REQUESTED,
             Plugin::DisplaySettings::AUDIO_DEVICE_SAD_RECEIVED,
             Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UPDATED}) {
        DisplaySettingsL1TestAccess::SetSadState(*plugin, sadState);
        invoke("setEnableAudioPort",
               "{\"audioPort\":\"HDMI_ARC0\",\"enable\":true}");
    }

    SetHdmiConnected(true);
    for (const Audio::DolbyAtmosCapability capability : {
             Audio::DolbyAtmosCapability::AUDIO_DOLBY_ATMOS_NOT_SUPPORTED,
             Audio::DolbyAtmosCapability::AUDIO_DOLBY_ATMOS_METADATA,
             static_cast<Audio::DolbyAtmosCapability>(99)}) {
        ON_CALL(*audioMock, GetAudioSinkDeviceAtmosCapability(_, _))
            .WillByDefault(DoAll(
                SetArgReferee<1>(capability), Return(Core::ERROR_NONE)));
        invoke("getSinkAtmosCapability", "{\"audioPort\":\"HDMI0\"}");
    }
    ON_CALL(*audioMock, GetAudioSinkDeviceAtmosCapability(_, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    invoke("getSinkAtmosCapability", "{\"audioPort\":\"HDMI0\"}");
    invoke("getSinkAtmosCapability", "{\"audioPort\":\"missing\"}");
    SetHdmiConnected(false);
    invoke("getSinkAtmosCapability", "{\"audioPort\":\"HDMI0\"}");
    invoke("getSinkAtmosCapability", "{}");

    SetHdmiConnected(true);
    ON_CALL(*audioMock, GetAudioEnablePersist(_, _, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, GetAudioHDMIARCPortId(_, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    DisplaySettingsL1TestAccess::StartReconnectTimer(*plugin);
    DisplaySettingsL1TestAccess::InitAudioPorts(*plugin);

    ON_CALL(*audioMock, GetAudioEnablePersist(_, _, _))
        .WillByDefault(DoAll(SetArgReferee<1>(false),
                             Return(Core::ERROR_NONE)));
    ON_CALL(*audioMock, GetAudioHDMIARCPortId(_, _))
        .WillByDefault(DoAll(SetArgReferee<1>(1),
                             Return(Core::ERROR_NONE)));
    DisplaySettingsL1TestAccess::InitAudioPorts(*plugin);
}

TEST_F(DisplaySettingsAudioTest, AudioControlAndDisplayBranchMatrix)
{
    ON_CALL(*audioMock, EnableAudioPort(_, _))
        .WillByDefault(Return(Core::ERROR_NONE));
    ON_CALL(*audioMock, SetAudioDucking(_, _, _, _))
        .WillByDefault(Return(Core::ERROR_NONE));
    InitPlugin();

    DisplaySettingsL1TestAccess::InitAudioPorts(*plugin);

    const std::vector<std::string> ducking = {
        "{\"audioPort\":\"HDMI0\",\"mode\":\"mute\",\"mute\":true}",
        "{\"audioPort\":\"HDMI0\",\"mode\":\"mute\",\"mute\":false}",
        "{\"audioPort\":\"HDMI0\",\"mode\":\"attenuate\",\"enable\":true,"
            "\"relative\":true,\"volume\":0.0}",
        "{\"audioPort\":\"HDMI0\",\"mode\":\"attenuate\",\"enable\":false,"
            "\"relative\":false,\"volume\":1.0}",
        "{\"audioPort\":\"HDMI0\",\"mode\":\"raw\",\"action\":\"start\","
            "\"duckingType\":\"relative\",\"level\":0}",
        "{\"audioPort\":\"HDMI0\",\"mode\":\"raw\",\"action\":\"stop\","
            "\"duckingType\":\"absolute\",\"level\":100}"
    };
    for (const std::string& parameters : ducking) {
        Call("setAudioDucking", parameters);
    }

    ON_CALL(*audioMock, IsAudioMuted(_, _))
        .WillByDefault(DoAll(SetArgReferee<1>(true), Return(Core::ERROR_NONE)));
    ON_CALL(*audioMock, SetAudioMute(_, _))
        .WillByDefault(Return(Core::ERROR_NONE));
    Call("setEnableAudioPort",
         "{\"audioPort\":\"HDMI0\",\"enable\":true}");
    ON_CALL(*audioMock, EnableAudioPort(_, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    Call("setEnableAudioPort",
         "{\"audioPort\":\"HDMI0\",\"enable\":false}");

    const std::vector<VideoDevice::VideoZoom> zooms = {
        VideoDevice::DS_VIDEO_DEVICE_ZOOM_NONE,
        VideoDevice::DS_VIDEO_DEVICE_ZOOM_FULL,
        VideoDevice::DS_VIDEO_DEVICE_ZOOM_LB_16_9,
        VideoDevice::DS_VIDEO_DEVICE_ZOOM_LB_14_9,
        VideoDevice::DS_VIDEO_DEVICE_ZOOM_CCO,
        VideoDevice::DS_VIDEO_DEVICE_ZOOM_PAN_SCAN,
        VideoDevice::DS_VIDEO_DEVICE_ZOOM_PLATFORM,
        VideoDevice::DS_VIDEO_DEVICE_ZOOM_16_9_ZOOM,
        VideoDevice::DS_VIDEO_DEVICE_ZOOM_PILLARBOX_4_3,
        VideoDevice::DS_VIDEO_DEVICE_ZOOM_WIDE_4_3,
        VideoDevice::DS_VIDEO_DEVICE_ZOOM_UNKNOWN
    };
    for (const auto zoom : zooms) {
        ON_CALL(*videoDeviceMock, GetVideoDeviceDFC(_, _))
            .WillByDefault(DoAll(SetArgReferee<1>(zoom),
                                 Return(Core::ERROR_NONE)));
        Call("getZoomSetting", "{}");
    }
    ON_CALL(*videoDeviceMock, GetVideoDeviceDFC(_, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    Call("getZoomSetting", "{}");

    ON_CALL(*videoDeviceMock, SetVideoDeviceDFC(_, _))
        .WillByDefault(Return(Core::ERROR_NONE));
    for (const char* zoom : {
             "NONE", "FULL", "LB_16_9", "LB_14_9", "CCO",
             "PAN_SCAN", "PLATFORM", "16_9_ZOOM",
             "PILLARBOX_4_3", "WIDE_4_3", "unknown"}) {
        JsonObject parameters;
        parameters["zoomSetting"] = zoom;
        std::string params;
        parameters.ToString(params);
        Call("setZoomSetting", params);
    }
    ON_CALL(*videoDeviceMock, SetVideoDeviceDFC(_, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    Call("setZoomSetting", "{\"zoomSetting\":\"FULL\"}");

    for (const char* codec : {
             "MPEGH-Part2", "HEVC", "MPEG4-Part10", "H264", "MPEG2",
             "unsupported"}) {
        JsonObject parameters;
        parameters["codec"] = codec;
        std::string params;
        parameters.ToString(params);
        Call("getVideoCodecInfo", params);
    }
}

TEST_F(DisplaySettingsAudioTest, CoversExactRemainingAudioAndDisplayScenarios)
{
    InitPlugin();

    const auto invoke = [this](const char* method, const std::string& params) {
        JsonObject result;
        ASSERT_TRUE(result.FromString(Call(method, params)));
        EXPECT_TRUE(result.HasLabel("success"));
    };
    const auto invokeV2 = [this](const char* method,
                                 const std::string& params) {
        JsonObject result;
        ASSERT_TRUE(result.FromString(CallV2(method, params)));
        EXPECT_TRUE(result.HasLabel("success"));
    };

    for (const bool connected : {true, false}) {
        SetHdmiConnected(connected);
        SetHeadphoneConnected(connected);
        SetArcConnected(connected);
        for (const char* port : {
                 "HDMI0", "SPDIF0", "SPEAKER0", "HEADPHONE0", "HDMI_ARC0"}) {
            const std::string portName(port);
            for (const StereoMode mode : {
                     Audio::AUDIO_STEREO_MONO,
                     Audio::AUDIO_STEREO_STEREO,
                     Audio::AUDIO_STEREO_SURROUND,
                     Audio::AUDIO_STEREO_PASSTHROUGH,
                     Audio::AUDIO_STEREO_DD,
                     Audio::AUDIO_STEREO_DDPLUS}) {
                SetStereoMode(
                    portName == "HDMI0" ? kHdmiHandle :
                    portName == "SPDIF0" ? kSpdifHandle :
                    portName == "SPEAKER0" ? kSpeakerHandle :
                    portName == "HEADPHONE0" ? kHeadphoneHandle : kArcHandle,
                    mode);
                SetStereoAuto(
                    portName == "HDMI0" ? kHdmiHandle :
                    portName == "SPDIF0" ? kSpdifHandle :
                    portName == "SPEAKER0" ? kSpeakerHandle :
                    portName == "HEADPHONE0" ? kHeadphoneHandle : kArcHandle,
                    static_cast<int32_t>(
                        mode == Audio::AUDIO_STEREO_SURROUND));
                JsonObject parameters;
                parameters["audioPort"] = port;
                std::string encoded;
                parameters.ToString(encoded);
                invoke("getSoundMode", encoded);
            }
        }
    }
    SetHdmiConnected(false);
    invoke("getSoundMode", "{}");
    invoke("getSoundMode", "{\"audioPort\":\"\"}");

    ON_CALL(*audioMock, SetStereoAuto(_, _, _))
        .WillByDefault(Return(Core::ERROR_NONE));
    ON_CALL(*audioMock, SetStereoMode(_, _, _))
        .WillByDefault(Return(Core::ERROR_NONE));
    for (const char* mode : {
             "mono", "stereo", "surround", "passthru",
             "dolbydigital", "dolbydigitalplus",
             "dolby digital 5.1", "auto", "unsupported"}) {
        for (const char* port : {
                 "HDMI0", "SPDIF0", "HEADPHONE0", "HDMI_ARC0"}) {
            JsonObject parameters;
            parameters["audioPort"] = port;
            parameters["soundMode"] = mode;
            std::string encoded;
            parameters.ToString(encoded);
            invoke("setSoundMode", encoded);
        }
    }
    ON_CALL(*audioMock, SetStereoAuto(_, _, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, SetStereoMode(_, _, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    invoke("setSoundMode",
           "{\"audioPort\":\"HDMI0\",\"soundMode\":\"auto\"}");
    invoke("setSoundMode",
           "{\"audioPort\":\"HDMI_ARC0\",\"soundMode\":\"passthru\"}");
    invoke("setSoundMode",
           "{\"audioPort\":\"SPDIF0\",\"soundMode\":\"stereo\"}");

    ON_CALL(*audioMock, SetAudioVolumeLeveller(_, _))
        .WillByDefault(Return(Core::ERROR_NONE));
    ON_CALL(*audioMock, SetAudioSurroundVirtualizer(_, _))
        .WillByDefault(Return(Core::ERROR_NONE));
    for (const char* request : {
             "{\"audioPort\":\"HDMI0\",\"mode\":\"0\",\"level\":\"99\"}",
             "{\"audioPort\":\"HDMI0\",\"mode\":\"1\",\"level\":\"0\"}",
             "{\"audioPort\":\"HDMI0\",\"mode\":\"1\",\"level\":\"10\"}",
             "{\"audioPort\":\"HDMI0\",\"mode\":\"2\",\"level\":\"bad\"}"}) {
        invokeV2("setVolumeLeveller", request);
    }
    for (const char* request : {
             "{\"audioPort\":\"HDMI0\",\"mode\":\"0\"}",
             "{\"audioPort\":\"HDMI0\",\"mode\":\"1\",\"boost\":\"0\"}",
             "{\"audioPort\":\"HDMI0\",\"mode\":\"1\",\"boost\":\"96\"}",
             "{\"audioPort\":\"HDMI0\",\"mode\":\"2\"}"}) {
        invokeV2("setSurroundVirtualizer", request);
    }
    ON_CALL(*audioMock, GetAudioVolumeLeveller(_, _))
        .WillByDefault([](const int32_t,
                          Audio::VolumeLeveller& value) {
            value.mode = 2;
            value.level = 0;
            return Core::ERROR_NONE;
        });
    ON_CALL(*audioMock, GetAudioSurroundVirtualizer(_, _))
        .WillByDefault([](const int32_t,
                          Audio::SurroundVirtualizer& value) {
            value.mode = 1;
            value.boost = 12;
            return Core::ERROR_NONE;
        });
    invokeV2("getVolumeLeveller", "{\"audioPort\":\"HDMI0\"}");
    invokeV2("getSurroundVirtualizer", "{\"audioPort\":\"HDMI0\"}");
    ON_CALL(*audioMock, SetAudioVolumeLeveller(_, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, SetAudioSurroundVirtualizer(_, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    invokeV2("setVolumeLeveller",
             "{\"audioPort\":\"HDMI0\",\"mode\":\"1\",\"level\":\"5\"}");
    invokeV2("setSurroundVirtualizer",
             "{\"audioPort\":\"HDMI0\",\"mode\":\"1\",\"boost\":\"10\"}");

    ON_CALL(*audioMock, SetAudioDucking(_, _, _, _))
        .WillByDefault(Return(Core::ERROR_NONE));
    const std::vector<std::string> ducking = {
        "{\"audioPort\":\"HDMI0\",\"mode\":\"mute\",\"mute\":true}",
        "{\"audioPort\":\"HDMI0\",\"mode\":\"mute\",\"mute\":false}",
        "{\"audioPort\":\"HDMI0\",\"mode\":\"attenuate\",\"enable\":true,"
            "\"relative\":true,\"volume\":0.0}",
        "{\"audioPort\":\"HDMI0\",\"mode\":\"attenuate\",\"enable\":false,"
            "\"relative\":false,\"volume\":1.0}",
        "{\"audioPort\":\"HDMI0\",\"mode\":\"raw\",\"action\":\"start\","
            "\"duckingType\":\"absolute\",\"level\":0}",
        "{\"audioPort\":\"HDMI0\",\"mode\":\"raw\",\"action\":\"stop\","
            "\"duckingType\":\"relative\",\"level\":100}",
        "{\"audioPort\":\"HDMI0\",\"mode\":\"attenuate\",\"enable\":true,"
            "\"relative\":true,\"volume\":1.1}",
        "{\"audioPort\":\"HDMI0\",\"mode\":\"raw\",\"action\":\"start\","
            "\"duckingType\":\"absolute\",\"level\":101}",
        "{\"audioPort\":\"HDMI0\",\"mode\":\"raw\",\"action\":\"stop\","
            "\"duckingType\":\"invalid\",\"level\":50}",
        "{\"audioPort\":\"HDMI0\",\"mode\":\"unknown\"}"
    };
    for (const auto& request : ducking) {
        invoke("setAudioDucking", request);
    }
    ON_CALL(*audioMock, SetAudioDucking(_, _, _, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    invoke("setAudioDucking",
           "{\"audioPort\":\"HDMI0\",\"mode\":\"mute\",\"mute\":true}");

    ON_CALL(*videoPortMock, GetVideoPortResolution(_, _, _))
        .WillByDefault(
            [](const int32_t, VideoPortApi::VideoPortResolution& value,
               const bool) {
                value.name = "1080p60";
                value.pixelResolution =
                    VideoPortApi::VideoResolution::DS_VIDEO_PIXELRES_1920X1080;
                return Core::ERROR_NONE;
            });
    for (const auto& resolution : {
             std::pair<int, int>{720, 480},
             std::pair<int, int>{720, 576},
             std::pair<int, int>{1280, 720},
             std::pair<int, int>{1366, 768},
             std::pair<int, int>{1920, 1080},
             std::pair<int, int>{3840, 2160},
             std::pair<int, int>{4096, 2160},
             std::pair<int, int>{1, 1}}) {
        DisplaySettingsL1TestAccess::ResolutionChanged(
            *plugin, resolution.first, resolution.second);
    }
    ON_CALL(*videoPortMock, GetVideoPortResolution(_, _, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    DisplaySettingsL1TestAccess::ResolutionChanged(*plugin, 1920, 1080);
}

TEST_F(DisplaySettingsAudioTest, CoversTvAtmosAndAudioSelectionWithoutHdmi)
{
    RemoveAudioType(Audio::AUDIO_PORT_TYPE_HDMI);
    RemoveAudioPort(Audio::AUDIO_PORT_TYPE_HDMI);
    ON_CALL(*audioMock, IsAudioPortEnabled(_, _))
        .WillByDefault(DoAll(SetArgReferee<1>(true),
                             Return(Core::ERROR_NONE)));
    ON_CALL(*audioMock, IsAudioOutputConnected(_, _))
        .WillByDefault(DoAll(SetArgReferee<1>(true),
                             Return(Core::ERROR_NONE)));
    InitPlugin();

    for (const Audio::DolbyAtmosCapability capability : {
             Audio::DolbyAtmosCapability::AUDIO_DOLBY_ATMOS_NOT_SUPPORTED,
             Audio::DolbyAtmosCapability::AUDIO_DOLBY_ATMOS_METADATA,
             static_cast<Audio::DolbyAtmosCapability>(99)}) {
        ON_CALL(*audioMock, GetAudioSinkDeviceAtmosCapability(_, _))
            .WillByDefault(DoAll(
                SetArgReferee<1>(capability), Return(Core::ERROR_NONE)));
        Call("getSinkAtmosCapability", "{}");
        Call("getSinkAtmosCapability", "{\"audioPort\":\"SPDIF0\"}");
    }
    ON_CALL(*audioMock, GetAudioSinkDeviceAtmosCapability(_, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    Call("getSinkAtmosCapability", "{}");
    Call("getSinkAtmosCapability", "{\"audioPort\":\"HEADPHONE0\"}");

    ON_CALL(*audioMock, SetAudioAtmosOutputMode(_, _))
        .WillByDefault(Return(Core::ERROR_NONE));
    Call("setAudioAtmosOutputMode", "{\"enable\":true}");
    ON_CALL(*audioMock, SetAudioAtmosOutputMode(_, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    Call("setAudioAtmosOutputMode", "{\"enable\":false}");
    Call("setAudioAtmosOutputMode", "{\"enable\":\"invalid\"}");

    const std::vector<std::pair<const char*, const char*>> hostCalls = {
        {"setAssociatedAudioMixing",
         "{\"mixing\":true,\"audioPort\":\"HDMI0\"}"},
        {"getAssociatedAudioMixing", "{\"audioPort\":\"HDMI0\"}"},
        {"setFaderControl",
         "{\"mixerBalance\":\"-32\",\"audioPort\":\"HDMI0\"}"},
        {"getFaderControl", "{\"audioPort\":\"HDMI0\"}"},
        {"setPrimaryLanguage",
         "{\"lang\":\"eng\",\"audioPort\":\"HDMI0\"}"},
        {"getPrimaryLanguage", "{\"audioPort\":\"HDMI0\"}"},
        {"setSecondaryLanguage",
         "{\"lang\":\"spa\",\"audioPort\":\"HDMI0\"}"},
        {"getSecondaryLanguage", "{\"audioPort\":\"HDMI0\"}"}
    };
    ON_CALL(*audioMock, SetAssociatedAudioMixing(_, _))
        .WillByDefault(Return(Core::ERROR_NONE));
    ON_CALL(*audioMock, GetAssociatedAudioMixing(_, _))
        .WillByDefault(DoAll(SetArgReferee<1>(true),
                             Return(Core::ERROR_NONE)));
    ON_CALL(*audioMock, SetAudioFaderControl(_, _))
        .WillByDefault(Return(Core::ERROR_NONE));
    ON_CALL(*audioMock, GetAudioFaderControl(_, _))
        .WillByDefault(DoAll(SetArgReferee<1>(12),
                             Return(Core::ERROR_NONE)));
    ON_CALL(*audioMock, SetAudioPrimaryLanguage(_, _))
        .WillByDefault(Return(Core::ERROR_NONE));
    ON_CALL(*audioMock, GetAudioPrimaryLanguage(_, _))
        .WillByDefault(DoAll(SetArgReferee<1>("eng"),
                             Return(Core::ERROR_NONE)));
    ON_CALL(*audioMock, SetAudioSecondaryLanguage(_, _))
        .WillByDefault(Return(Core::ERROR_NONE));
    ON_CALL(*audioMock, GetAudioSecondaryLanguage(_, _))
        .WillByDefault(DoAll(SetArgReferee<1>("spa"),
                             Return(Core::ERROR_NONE)));
    for (const auto& call : hostCalls) {
        Call(call.first, call.second);
    }

    ON_CALL(*audioMock, SetAssociatedAudioMixing(_, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, GetAssociatedAudioMixing(_, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, SetAudioFaderControl(_, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, GetAudioFaderControl(_, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, SetAudioPrimaryLanguage(_, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, GetAudioPrimaryLanguage(_, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, SetAudioSecondaryLanguage(_, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, GetAudioSecondaryLanguage(_, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    for (const auto& call : hostCalls) {
        Call(call.first, call.second);
    }

    SetHdmiConnected(false);
    Call("getAudioDelay", "{\"audioPort\":\"\"}");
    Call("setAudioDelay", "{\"audioPort\":\"\",\"audioDelay\":\"10\"}");

    for (const Audio::AudioFormat format : {
             Audio::AUDIO_FORMAT_NONE,
             Audio::AUDIO_FORMAT_PCM,
             Audio::AUDIO_FORMAT_AAC,
             static_cast<Audio::AudioFormat>(99)}) {
        ON_CALL(*audioMock, GetAudioFormat(_, _))
            .WillByDefault(DoAll(
                SetArgReferee<1>(format), Return(Core::ERROR_NONE)));
        Call("getAudioFormat", "{}");
    }
    ON_CALL(*audioMock, IsAudioPortEnabled(_, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    Call("getAudioFormat", "{}");
    ON_CALL(*audioMock, IsAudioPortEnabled(_, _))
        .WillByDefault(DoAll(SetArgReferee<1>(false),
                             Return(Core::ERROR_NONE)));
    Call("getAudioFormat", "{}");
}

TEST_F(DisplaySettingsAudioTest, CoversRemainingParserScartAndHdrCapabilityBranches)
{
    InitPlugin();

    JsonObject invalidDolby;
    invalidDolby["dolbyVolumeMode"] = JsonObject();
    invalidDolby["audioPort"] = "HDMI0";
    std::string invalidDolbyParams;
    invalidDolby.ToString(invalidDolbyParams);
    Call("setDolbyVolumeMode", invalidDolbyParams);

    Call("setScartParameter", "{}");
    Call("setScartParameter", "{\"scartParameter\":\"aspect\"}");
    Call("setScartParameter",
         "{\"scartParameter\":\"aspect\",\"scartParameterData\":\"16:9\"}");

    const std::vector<int32_t> capabilityMasks = {
        0,
        static_cast<int32_t>(VideoPortApi::HDRStandard::DS_HDRSTANDARD_HDR10),
        static_cast<int32_t>(VideoPortApi::HDRStandard::DS_HDRSTANDARD_HLG),
        static_cast<int32_t>(VideoPortApi::HDRStandard::DS_HDRSTANDARD_DOLBYVISION),
        static_cast<int32_t>(VideoPortApi::HDRStandard::DS_HDRSTANDARD_TECHNICOLORPRIME),
        static_cast<int32_t>(VideoPortApi::HDRStandard::DS_HDRSTANDARD_HDR10PLUS),
        static_cast<int32_t>(VideoPortApi::HDRStandard::DS_HDRSTANDARD_SDR),
        0x7FFFFFFF
    };
    for (const int32_t mask : capabilityMasks) {
        ON_CALL(*videoDeviceMock, GetHDRCapabilities(_, _))
            .WillByDefault(DoAll(SetArgReferee<1>(mask),
                                 Return(Core::ERROR_NONE)));
        Call("getVideoFormat", "{\"videoPort\":\"HDMI0\"}");
    }
    ON_CALL(*videoDeviceMock, GetHDRCapabilities(_, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    Call("getVideoFormat", "{\"videoPort\":\"HDMI0\"}");
}

TEST_F(DisplaySettingsAudioTest, CoversAttachmentFallbackAndControlBranches)
{
    InitPlugin();

    WPEFramework::Plugin::VideoPortResolution resolution{};
    resolution.name = "2160p60";
    resolution.pixelResolution =
        VideoPortApi::VideoResolution::DS_VIDEO_PIXELRES_3840X2160;
    DisplaySettingsL1TestAccess::StoreVideoResolutions(
        *plugin, VideoPortApi::DS_VIDEO_PORT_TYPE_HDMI, {resolution});
    JsonObject supported;
    ASSERT_TRUE(supported.FromString(
        Call("getSupportedSettopResolutions", "{}")));
    EXPECT_TRUE(supported.HasLabel("supportedSettopResolutions"));

    Call("getSupportedAudioModes", "{}");
    Call("getSupportedAudioModes", "{\"audioPort\":\"SPDIF0\"}");
    Call("getSupportedAudioModes", "{\"audioPort\":\"HDMI_ARC0\"}");

    ON_CALL(*videoPortMock, GetVideoPortResolution(_, _, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    Call("getCurrentResolution", "{\"videoDisplay\":\"HDMI0\"}");

    SetHdmiConnected(true);
    SetSurroundMode(VideoPortApi::DS_VIDEO_PORT_SURROUNDMODE_NONE);
    Call("getSoundMode", "{\"audioPort\":\"\"}");
    ON_CALL(*videoPortMock, GetVideoPortDisplaySurroundMode(_, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    Call("getSoundMode", "{\"audioPort\":\"HDMI0\"}");

    ON_CALL(*audioMock, SetStereoAuto(_, _, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    Call("setSoundMode",
         "{\"audioPort\":\"HDMI0\",\"soundMode\":\"auto\"}");
    ON_CALL(*audioMock, GetAudioLevel(_, _))
        .WillByDefault(DoAll(SetArgReferee<1>(10.0F),
                             Return(Core::ERROR_NONE)));
    ON_CALL(*audioMock, SetAudioLevel(_, _))
        .WillByDefault(Return(Core::ERROR_NONE));
    Call("setVolumeLevel",
         "{\"audioPort\":\"HDMI0\",\"volumeLevel\":\"20\"}");

    ON_CALL(*audioMock, GetAudioVolumeLeveller(_, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    Call("getVolumeLeveller", "{\"audioPort\":\"HDMI0\"}");
    ON_CALL(*audioMock, GetAudioBassEnhancer(_, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    Call("getBassEnhancer", "{\"audioPort\":\"HDMI0\"}");
    ON_CALL(*audioMock, GetAudioMS12Profile(_, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    Call("getMS12AudioProfile", "{\"audioPort\":\"HDMI0\"}");
    Call("getMS12AudioProfile", "{\"audioPort\":\"missing\"}");

    Call("setFaderControl",
         "{\"audioPort\":\"HDMI0\",\"mixerBalance\":\"33\"}");
    ON_CALL(*audioMock, GetAudioPrimaryLanguage(_, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, GetAudioSecondaryLanguage(_, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    Call("getPrimaryLanguage", "{\"audioPort\":\"HDMI0\"}");
    Call("getSecondaryLanguage", "{\"audioPort\":\"HDMI0\"}");

    ON_CALL(*audioMock, GetStereoAuto(kArcHandle, _))
        .WillByDefault(DoAll(SetArgReferee<1>(1),
                             Return(Core::ERROR_NONE)));
    ON_CALL(*audioMock, SetStereoAuto(kArcHandle, _, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    DisplaySettingsL1TestAccess::SetDeviceConnected(*plugin, true);
    DisplaySettingsL1TestAccess::SetArcEnabled(*plugin, false);
    DisplaySettingsL1TestAccess::SetSadState(
        *plugin, Plugin::DisplaySettings::AUDIO_DEVICE_SAD_RECEIVED);
    DisplaySettingsL1TestAccess::SetRequestSadRetrigger(*plugin, false);
    DisplaySettingsL1TestAccess::CheckSad(*plugin);

    JsonObject getArc;
    getArc["audioPort"] = "HDMI_ARC0";
    std::string params;
    getArc.ToString(params);
    Call("getEnableAudioPort", params);

    JsonObject systemAudioMode;
    systemAudioMode["audioMode"] = "Off";
    DisplaySettingsL1TestAccess::SetArcEnabled(*plugin, false);
    DisplaySettingsL1TestAccess::SetDeviceConnected(*plugin, true);
    DisplaySettingsL1TestAccess::SystemAudioMode(*plugin, systemAudioMode);

    JsonObject connected;
    connected["audioDeviceConnected"] = "false";
    DisplaySettingsL1TestAccess::SetSadState(
        *plugin, Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UPDATED);
    DisplaySettingsL1TestAccess::AudioDeviceConnected(*plugin, connected);

    DisplaySettingsL1TestAccess::SetArcState(
        *plugin, Plugin::DisplaySettings::ARC_STATE_ARC_TERMINATED);
    DisplaySettingsL1TestAccess::SetDeviceConnected(*plugin, false);
    DisplaySettingsL1TestAccess::SetCecEnabled(*plugin, true);
    ON_CALL(*audioMock, GetSupportedARCTypes(_, _))
        .WillByDefault(DoAll(
            SetArgReferee<1>(static_cast<int32_t>(
                Audio::AudioARCType::AUDIO_ARCTYPE_ARC)),
            Return(Core::ERROR_NONE)));
    for (int retry = 0; retry < 4; ++retry) {
        DisplaySettingsL1TestAccess::CheckArc(*plugin);
    }
}

TEST_F(DisplaySettingsAudioTest, CoversDisplayIteratorAndRequestFailureBranches)
{
    InitPlugin();

    DisplayApi::IDSVideoPortResolutionIterator* iterator = nullptr;
    ON_CALL(*displayMock, GetDisplayEdid(_, _, _))
        .WillByDefault(
            [&iterator](
                const int32_t,
                DisplayApi::DisplayEDID& edid,
                DisplayApi::IDSVideoPortResolutionIterator*& output) {
                edid.isRepeater = true;
                const std::list<DisplayApi::DisplayVideoPortResolution> resolutions =
                    {};
                output = Core::Service<
                    RPC::IteratorType<
                        DisplayApi::IDSVideoPortResolutionIterator>>::
                    Create<DisplayApi::IDSVideoPortResolutionIterator>(
                        resolutions);
                iterator = output;
                return Core::ERROR_NONE;
            });
    Call("isConnectedDeviceRepeater", "{}");
    (void)iterator;

    ON_CALL(*displayMock, SetAVIContentType(_, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*displayMock, SetAVIScanInformation(_, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*displayMock, SetAllmEnabled(_, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    EXPECT_EQ(Core::ERROR_NONE, plugin->Request("GAME"));
    EXPECT_EQ(Core::ERROR_NONE, plugin->Request("OTHER"));
}

TEST_F(DisplaySettingsAudioTest, CoversPopulatedMs12ProfileIterator)
{
    const std::list<Ms12Profile> profiles = {
        [] {
            Ms12Profile profile{};
            profile.audioProfile = "Movie";
            return profile;
        }(),
        [] {
            Ms12Profile profile{};
            profile.audioProfile = "Night";
            return profile;
        }()
    };
    ON_CALL(*audioMock, GetAudioMS12ProfileList(_, _))
        .WillByDefault([profiles](
            const int32_t,
            Ms12ProfileIterator*& iterator) {
            iterator =
                Core::Service<Ms12ProfileIteratorImpl>::Create<
                    Ms12ProfileIterator>(profiles);
            return Core::ERROR_NONE;
        });
    InitPlugin();

    JsonObject result;
    ASSERT_TRUE(result.FromString(Call(
        "getSupportedMS12AudioProfiles",
        "{\"audioPort\":\"HDMI0\"}")));
    ASSERT_TRUE(result.HasLabel("supportedMS12AudioProfiles"));
    EXPECT_EQ(2u, result["supportedMS12AudioProfiles"].Array().Length());

    ON_CALL(*audioMock, GetAudioMS12ProfileList(_, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    Call("getSupportedMS12AudioProfiles",
         "{\"audioPort\":\"HDMI0\"}");
}

TEST_F(DisplaySettingsAudioTest, CoversRemainingArcPowerAndSadFailureBranches)
{
    InitPlugin();
    ON_CALL(*audioMock, GetStereoAuto(_, _))
        .WillByDefault(DoAll(SetArgReferee<1>(1),
                             Return(Core::ERROR_NONE)));
    ON_CALL(*audioMock, SetStereoAuto(_, _, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    DisplaySettingsL1TestAccess::SetDeviceConnected(*plugin, true);
    DisplaySettingsL1TestAccess::SetDeviceType(
        *plugin, static_cast<int>(
            Audio::AudioARCType::AUDIO_ARCTYPE_ARC));
    DisplaySettingsL1TestAccess::SetArcEnabled(*plugin, false);
    DisplaySettingsL1TestAccess::SetSadState(
        *plugin, Plugin::DisplaySettings::AUDIO_DEVICE_SAD_RECEIVED);
    DisplaySettingsL1TestAccess::StartSadTimer(*plugin);
    DisplaySettingsL1TestAccess::CheckSad(*plugin);

    Call("getEnableAudioPort", "{\"audioPort\":\"HDMI_ARC0\"}");
    DisplaySettingsL1TestAccess::SetArcState(
        *plugin, Plugin::DisplaySettings::ARC_STATE_ARC_INITIATED);
    DisplaySettingsL1TestAccess::SetDeviceConnected(*plugin, true);
    DisplaySettingsL1TestAccess::SetArcEnabled(*plugin, true);
    plugin->onPowerModeChanged(
        Exchange::IPowerManager::POWER_STATE_ON,
        Exchange::IPowerManager::POWER_STATE_STANDBY);
}

TEST_F(DisplaySettingsAudioTest, RegisteredDelegatesDriveExactEventCoverage)
{
    ON_CALL(*audioMock, GetAudioHDMIARCPortId(kArcHandle, _))
        .WillByDefault(DoAll(SetArgReferee<1>(1),
                             Return(Core::ERROR_NONE)));
    InitPlugin();

    ASSERT_NE(videoPortNotification, nullptr);
    ASSERT_NE(audioNotification, nullptr);
    ASSERT_NE(displayHotPlugNotification, nullptr);
    ASSERT_NE(displayNotification, nullptr);
    ASSERT_NE(videoDeviceNotification, nullptr);
    ASSERT_NE(hdmiInNotification, nullptr);

    struct ResolutionEvent {
        uint32_t width;
        uint32_t height;
        VideoPortApi::VideoResolution pixel;
    };
    const std::vector<ResolutionEvent> resolutions = {
        {720, 480, VideoPortApi::VideoResolution::DS_VIDEO_PIXELRES_720X480},
        {720, 576, VideoPortApi::VideoResolution::DS_VIDEO_PIXELRES_720X576},
        {1280, 720, VideoPortApi::VideoResolution::DS_VIDEO_PIXELRES_1280X720},
        {1366, 768, VideoPortApi::VideoResolution::DS_VIDEO_PIXELRES_1366X768},
        {1920, 1080, VideoPortApi::VideoResolution::DS_VIDEO_PIXELRES_1920X1080},
        {3840, 2160, VideoPortApi::VideoResolution::DS_VIDEO_PIXELRES_3840X2160},
        {4096, 2160, VideoPortApi::VideoResolution::DS_VIDEO_PIXELRES_4096X2160}
    };
    for (const auto& event : resolutions) {
        size_t observed = 0;
        ON_CALL(*videoPortMock, GetVideoPortResolution(_, _, _))
            .WillByDefault(
                [&event, &observed](
                    const int32_t,
                    VideoPortApi::VideoPortResolution& resolution,
                    const bool) {
                    resolution.name = "event-resolution";
                    resolution.pixelResolution = event.pixel;
                    ++observed;
                    return Core::ERROR_NONE;
                });
        VideoPortApi::ResolutionChange change;
        change.width = event.width;
        change.height = event.height;
        videoPortNotification->OnResolutionPreChange(change);
        videoPortNotification->OnResolutionPostChange(change);
        ASSERT_TRUE(WaitUntil(
            [&observed] { return observed > 0; },
            std::chrono::milliseconds(1000)));
    }

    ON_CALL(*videoPortMock, GetVideoPortResolution(_, _, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    VideoPortApi::ResolutionChange failed;
    failed.width = 3840;
    failed.height = 2160;
    videoPortNotification->OnResolutionPostChange(failed);
    std::this_thread::sleep_for(std::chrono::milliseconds(50));

    ON_CALL(*audioMock, GetAudioEnablePersist(_, _, _))
        .WillByDefault(DoAll(SetArgReferee<1>(false),
                             Return(Core::ERROR_GENERAL)));
    for (const auto portType : {
             Audio::AUDIO_PORT_TYPE_HDMI,
             Audio::AUDIO_PORT_TYPE_HDMIARC,
             Audio::AUDIO_PORT_TYPE_SPDIF,
             Audio::AUDIO_PORT_TYPE_HEADPHONE}) {
        audioNotification->OnAudioOutHotPlug(portType, 0, true);
        audioNotification->OnAudioOutHotPlug(portType, 0, false);
    }
    for (const int port : {0, 1, 2}) {
        hdmiInNotification->OnHDMIInEventHotPlug(
            static_cast<HdmiInApi::HDMIInPort>(port), true);
        hdmiInNotification->OnHDMIInEventHotPlug(
            static_cast<HdmiInApi::HDMIInPort>(port), false);
    }

    for (const Audio::AudioFormat format : {
             Audio::AUDIO_FORMAT_NONE,
             Audio::AUDIO_FORMAT_PCM,
             Audio::AUDIO_FORMAT_DOLBY_AC4,
             static_cast<Audio::AudioFormat>(99)}) {
        audioNotification->OnAudioFormatUpdate(format);
    }
    for (const Audio::DolbyAtmosCapability capability : {
             Audio::DolbyAtmosCapability::AUDIO_DOLBY_ATMOS_NOT_SUPPORTED,
             Audio::DolbyAtmosCapability::AUDIO_DOLBY_ATMOS_METADATA,
             static_cast<Audio::DolbyAtmosCapability>(99)}) {
        audioNotification->OnDolbyAtmosCapabilitiesChanged(capability, true);
        audioNotification->OnDolbyAtmosCapabilitiesChanged(capability, false);
    }
    for (const auto event : {
             DisplayApi::DS_DISPLAY_EVENT_CONNECTED,
             DisplayApi::DS_DISPLAY_EVENT_DISCONNECTED}) {
        displayHotPlugNotification->OnDisplayHDMIHotPlug(event);
    }
    displayNotification->OnDisplayRxSense(
        DisplayApi::DS_DISPLAY_RXSENSE_ON);
    displayNotification->OnDisplayRxSense(
        DisplayApi::DS_DISPLAY_RXSENSE_OFF);
    videoPortNotification->OnVideoFormatUpdate(
        VideoPortApi::DS_HDRSTANDARD_HDR10);
    videoPortNotification->OnVideoFormatUpdate(
        VideoPortApi::DS_HDRSTANDARD_HLG);
    videoDeviceNotification->OnZoomSettingsChanged(
        VideoDevice::DS_VIDEO_DEVICE_ZOOM_FULL);

    DisplaySettingsL1TestAccess::SetArcState(
        *plugin, Plugin::DisplaySettings::ARC_STATE_ARC_INITIATED);
    DisplaySettingsL1TestAccess::SetDeviceConnected(*plugin, true);
    DisplaySettingsL1TestAccess::SetDeviceType(
        *plugin, static_cast<int>(
            Audio::AudioARCType::AUDIO_ARCTYPE_ARC));
    DisplaySettingsL1TestAccess::SetSadState(
        *plugin, Plugin::DisplaySettings::AUDIO_DEVICE_SAD_UPDATED);
    hdmiInNotification->OnHDMIInEventHotPlug(
        static_cast<HdmiInApi::HDMIInPort>(1), false);

    std::this_thread::sleep_for(std::chrono::milliseconds(50));
}

// ===========================================================================
// getSupportedAudioModes — HDMI0
// ===========================================================================

// Vendor HALs report the surround capability as a bitmask: DD (1) | DD+ (2) == 3.
TEST_F(DisplaySettingsAudioTest, SupportedAudioModes_Hdmi0_DdAndDdPlusMask_ReportsDdPlus)
{
    SetSurroundMode(kSurroundDdAndDdPlus);
    InitPlugin();

    EXPECT_THAT(SupportedModes("{\"audioPort\":\"HDMI0\"}"),
                ElementsAre("STEREO", "PASSTHRU", "AUTO (Dolby Digital Plus)"));
}

TEST_F(DisplaySettingsAudioTest, SupportedAudioModes_Hdmi0_DdBitWithVendorBit_ReportsDd)
{
    SetSurroundMode(kSurroundDdWithVendorBit);
    InitPlugin();

    EXPECT_THAT(SupportedModes("{\"audioPort\":\"HDMI0\"}"),
                ElementsAre("STEREO", "PASSTHRU", "AUTO (Dolby Digital 5.1)"));
}

TEST_F(DisplaySettingsAudioTest, SupportedAudioModes_Hdmi0_NoSurround_ReportsAutoStereo)
{
    SetSurroundMode(VideoPortApi::DS_VIDEO_PORT_SURROUNDMODE_NONE);
    InitPlugin();

    EXPECT_THAT(SupportedModes("{\"audioPort\":\"HDMI0\"}"),
                ElementsAre("STEREO", "PASSTHRU", "AUTO (Stereo)"));
}

// ===========================================================================
// getSoundMode — HDMI0 connected
// ===========================================================================
TEST_F(DisplaySettingsAudioTest, SoundMode_Hdmi0_AutoWithDdAndDdPlusMask_ReportsDdPlus)
{
    SetStereoAuto(kHdmiHandle, 1);
    SetSurroundMode(kSurroundDdAndDdPlus);
    InitPlugin();

    EXPECT_EQ("AUTO (Dolby Digital Plus)", SoundMode("{\"audioPort\":\"HDMI0\"}"));
}

TEST_F(DisplaySettingsAudioTest, SoundMode_Hdmi0_AutoWithDdBitAndVendorBit_ReportsDd)
{
    SetStereoAuto(kHdmiHandle, 1);
    SetSurroundMode(kSurroundDdWithVendorBit);
    InitPlugin();

    EXPECT_EQ("AUTO (Dolby Digital 5.1)", SoundMode("{\"audioPort\":\"HDMI0\"}"));
}

TEST_F(DisplaySettingsAudioTest, SoundMode_Hdmi0_SurroundModeWithoutSurroundCapability_ReportsAutoStereo)
{
    SetStereoAuto(kHdmiHandle, 0);
    SetStereoMode(kHdmiHandle, Audio::AUDIO_STEREO_SURROUND);
    SetSurroundMode(VideoPortApi::DS_VIDEO_PORT_SURROUNDMODE_NONE);
    InitPlugin();

    EXPECT_EQ("AUTO (Stereo)", SoundMode("{\"audioPort\":\"HDMI0\"}"));
}

TEST_F(DisplaySettingsAudioTest, AttachmentResolutionAndEmptyPortFallbackScenarios)
{
    videoPorts.push_back(
        MakeVideoPort(VideoPortApi::DS_VIDEO_PORT_TYPE_INTERNAL));
    SetHdmiConnected(true);
    SetInternalConnected(true);
    InitPlugin();

    WPEFramework::Plugin::VideoPortResolution resolution{};
    resolution.name = "1080p60";
    resolution.pixelResolution =
        VideoPortApi::DS_VIDEO_PIXELRES_1920X1080;
    DisplaySettingsL1TestAccess::StoreVideoResolutions(
        *plugin, VideoPortApi::DS_VIDEO_PORT_TYPE_HDMI, {resolution});

    Call("getSupportedResolutions", "{\"videoDisplay\":\"HDMI0\"}");
    Call("getSupportedSettopResolutions", "{}");
    SetHdmiConnected(false);
    ASSERT_NE(displayHotPlugNotification, nullptr);
    displayHotPlugNotification->OnDisplayHDMIHotPlug(
        DisplayApi::DS_DISPLAY_EVENT_DISCONNECTED);
    Call("getSoundMode", "{}");
    Call("setSoundMode", "{\"soundMode\":\"auto\"}");

    ON_CALL(*displayMock, GetDisplay(_, _, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    Call("readEDID", "{}");
}

TEST_F(DisplaySettingsAudioTest, AttachmentGetterAndSetterNegativeScenarios)
{
    InitPlugin();

    ON_CALL(*audioMock, GetAudioVolumeLeveller(_, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    Call("getVolumeLeveller", "{\"audioPort\":\"HDMI0\"}");
    CallV2("getVolumeLeveller", "{\"audioPort\":\"HDMI0\"}");

    ON_CALL(*audioMock, GetAudioSurroundVirtualizer(_, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    Call("getSurroundVirtualizer", "{\"audioPort\":\"HDMI0\"}");
    CallV2("getSurroundVirtualizer", "{\"audioPort\":\"HDMI0\"}");

    Call("getVolumeLevel", "{\"audioPort\":\"HDMI_ARC0\"}");

    ON_CALL(*audioMock, EnableAudioSurroundDecoder(_, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    Call("enableSurroundDecoder",
         "{\"audioPort\":\"HDMI0\",\"surroundDecoderEnable\":true}");
    ON_CALL(*audioMock, SetAudioCompression(_, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    Call("setMS12AudioCompression",
         "{\"audioPort\":\"HDMI0\",\"compresionLevel\":\"5\"}");

    Call("setAudioDucking",
         "{\"audioPort\":\"HDMI0\",\"mode\":\"attenuate\","
         "\"enable\":true,\"relative\":false,\"volume\":1.1}");

    ON_CALL(*videoPortMock, IsVideoPortEnabled(_, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    Call("getEnableVideoPort", "{\"videoDisplay\":\"HDMI0\"}");
    ON_CALL(*videoPortMock, GetTVHDRCapabilities(_, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    Call("getTvHDRSupport", "{}");
    ON_CALL(*videoPortMock, GetColorDepthCapabilities(_, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    Call("getColorDepthCapabilities", "{\"videoDisplay\":\"HDMI0\"}");
    ON_CALL(*videoPortMock, GetColorDepthCapabilities(_, _))
        .WillByDefault(DoAll(
            SetArgReferee<1>(static_cast<uint32_t>(
                VideoPortApi::DisplayColorDepth::DS_DISPLAY_COLORDEPTH_AUTO)),
            Return(Core::ERROR_NONE)));
    Call("getColorDepthCapabilities", "{\"videoDisplay\":\"HDMI0\"}");

    ON_CALL(*videoPortMock, GetVideoPortResolution(_, _, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    ASSERT_NE(videoPortNotification, nullptr);
    VideoPortApi::ResolutionChange resolutionChange{};
    videoPortNotification->OnResolutionPreChange(resolutionChange);
    Call("getCurrentResolution", "{\"videoDisplay\":\"HDMI0\"}");

    DisplaySettingsL1TestAccess::SetArcEnabled(*plugin, true);
    DisplaySettingsL1TestAccess::SetDeviceConnected(*plugin, false);
    DisplaySettingsL1TestAccess::SetDeviceType(
        *plugin, static_cast<int>(
            Audio::AudioARCType::AUDIO_ARCTYPE_EARC));
    Call("setEnableAudioPort",
         "{\"audioPort\":\"HDMI_ARC0\",\"enable\":false}");
    DisplaySettingsL1TestAccess::SetArcEnabled(*plugin, false);
    DisplaySettingsL1TestAccess::SetDeviceType(
        *plugin, static_cast<int>(
            Audio::AudioARCType::AUDIO_ARCTYPE_ARC));
    DisplaySettingsL1TestAccess::SetCecEnabled(*plugin, false);

    DisplaySettingsL1TestAccess::QueueMessage(
        *plugin, static_cast<Plugin::DisplaySettings::msg_t>(0x7FFF));
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
}

TEST_F(DisplaySettingsAudioTest, AttachmentUnavailableInterfaceAndInvalidHandleScenarios)
{
    InitPlugin();
    Call("getTvHDRSupport", "{}");
    DisplaySettingsL1TestAccess::CloseDeviceSettings(*plugin);

    DisplaySettingsL1TestAccess::RestoreCachedAudioHandle(
        *plugin, "HDMI0", kHdmiHandle);
    Call("enableSurroundDecoder",
         "{\"audioPort\":\"HDMI0\",\"surroundDecoderEnable\":true}");
    Call("setMS12AudioCompression",
         "{\"audioPort\":\"HDMI0\",\"compresionLevel\":\"5\"}");

    DisplaySettingsL1TestAccess::RestoreCachedVideoHandle(
        *plugin, "HDMI0", kVideoHdmiHandle);
    ASSERT_NE(videoPortNotification, nullptr);
    VideoPortApi::ResolutionChange resolutionChange{};
    videoPortNotification->OnResolutionPreChange(resolutionChange);
    Call("getCurrentResolution", "{\"videoDisplay\":\"HDMI0\"}");
    Call("getTvHDRSupport", "{}");
    Call("getEnableVideoPort", "{\"videoDisplay\":\"HDMI0\"}");
    Call("getColorDepthCapabilities", "{\"videoDisplay\":\"HDMI0\"}");

    DisplaySettingsL1TestAccess::RestoreCachedAudioHandle(
        *plugin, "HDMI0", INVALID_DS_HANDLE);
    Call("enableSurroundDecoder",
         "{\"audioPort\":\"HDMI0\",\"surroundDecoderEnable\":true}");
    Call("setMS12AudioCompression",
         "{\"audioPort\":\"HDMI0\",\"compresionLevel\":\"5\"}");

    DisplaySettingsL1TestAccess::RestoreCachedVideoHandle(
        *plugin, "HDMI0", INVALID_DS_HANDLE);
    Call("getCurrentResolution", "{\"videoDisplay\":\"HDMI0\"}");
    Call("getTvHDRSupport", "{}");
    Call("getEnableVideoPort", "{\"videoDisplay\":\"HDMI0\"}");
    Call("getColorDepthCapabilities", "{\"videoDisplay\":\"HDMI0\"}");

    Call("readEDID", "{}");
    Call("readHostEDID", "{}");
}

TEST_F(DisplaySettingsAudioTest, AttachmentCecStatusExceptionsAreContained)
{
    InitPlugin();

    EXPECT_CALL(service, QueryInterfaceByCallsign(
        ::testing::Eq(static_cast<uint32_t>(PluginHost::IShell::ID)),
        ::testing::Eq(std::string("org.rdk.HdmiCecSink"))))
        .WillOnce(::testing::Throw(
            std::runtime_error("simulated CEC service query failure")))
        .WillRepeatedly(Return(nullptr));

    DisplaySettingsL1TestAccess::InitAudioPorts(*plugin);
}

TEST_F(DisplaySettingsAudioTest, AttachmentCecClientUnsubscribesRegisteredEvents)
{
    InitPlugin();
    DisplaySettingsL1TestAccess::InitializeHdmiCecClient(*plugin);
    DisplaySettingsL1TestAccess::AddCecSubscription(
        *plugin, "simulatedCecEvent");

    DisplaySettingsL1TestAccess::StopCecAndUnsubscribe(*plugin);
}

TEST_F(DisplaySettingsAudioTest, SupportedResolutions_UsesDisplayEdidList)
{
    ON_CALL(*displayMock, GetDisplayEdid(kDisplayHdmiHandle, _, _))
        .WillByDefault([](const int32_t, DisplayApi::DisplayEDID&,
                          DisplayApi::IDSVideoPortResolutionIterator*& iterator) -> Core::hresult {
            std::list<DisplayApi::DisplayVideoPortResolution> resolutions;
            DisplayApi::DisplayVideoPortResolution resolution {};
            resolution.name = "720p60";
            resolutions.push_back(resolution);
            resolution.name = "1080p60";
            resolutions.push_back(resolution);
            iterator = Core::Service<RPC::IteratorType<
                DisplayApi::IDSVideoPortResolutionIterator>>::Create<
                    DisplayApi::IDSVideoPortResolutionIterator>(resolutions);
            return Core::ERROR_NONE;
        });
    InitPlugin();

    const std::string result = Call(
        "getSupportedResolutions", "{\"videoDisplay\":\"HDMI0\"}");
    JsonObject json;
    ASSERT_TRUE(json.FromString(result)) << result;
    EXPECT_TRUE(json["success"].Boolean()) << result;
    const JsonArray resolutions = json["supportedResolutions"].Array();
    ASSERT_EQ(2u, resolutions.Length());
    EXPECT_EQ("720p60", resolutions[0].String());
    EXPECT_EQ("1080p60", resolutions[1].String());
}

TEST_F(DisplaySettingsAudioTest, SupportedResolutions_FallsBackWhenDisplayEdidFails)
{
    ON_CALL(*displayMock, GetDisplayEdid(kDisplayHdmiHandle, _, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    InitPlugin();

    const std::string result = Call(
        "getSupportedResolutions", "{\"videoDisplay\":\"HDMI0\"}");
    JsonObject json;
    ASSERT_TRUE(json.FromString(result)) << result;
    EXPECT_TRUE(json["success"].Boolean()) << result;
    const JsonArray resolutions = json["supportedResolutions"].Array();
    ASSERT_EQ(3u, resolutions.Length());
    EXPECT_EQ("480p60", resolutions[0].String());
    EXPECT_EQ("720p60", resolutions[1].String());
    EXPECT_EQ("1080p60", resolutions[2].String());
}
