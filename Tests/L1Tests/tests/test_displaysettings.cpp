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
#include <list>
#include <mutex>
#include <string>
#include <vector>

#include "DisplaySettings.h"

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
using VideoPortApi = Exchange::IDeviceSettingsVideoPort;
using SurroundMode = VideoPortApi::VideoPortSurroundMode;
using HdmiInApi    = Exchange::IDeviceSettingsHDMIIn;
using PortStatusIterator = HdmiInApi::IHDMIInPortConnectionStatusIterator;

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

} // namespace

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
    DeviceSettingsHDMIInMock* hdmiInMock = nullptr;
    PowerManagerMock* powerMock = nullptr;

    // Static DeviceSettings configuration served by GetDeviceSettingConfigs()
    std::vector<Exchange::IDeviceSettings::AudioTypeConfigInfo> audioTypes;
    std::vector<Exchange::IDeviceSettings::AudioPortConfigInfo> audioPorts;
    std::vector<Exchange::IDeviceSettings::VideoPortPortConfig> videoPorts;

    std::mutex powerMutex;
    std::condition_variable powerCv;
    unsigned int powerStateQueries = 0;
    bool initialized = false;

    DisplaySettingsAudioTest()
        : plugin(Core::ProxyType<Plugin::DisplaySettings>::Create())
        , handler(*(plugin))
        , INIT_CONX(1, 0)
    {
    }

    void SetUp() override
    {
        PluginHost::IFactories::Assign(&factories);

        workerPool = Core::ProxyType<WorkerPoolImplementation>::Create(2, Core::Thread::DefaultStackSize(), 16);
        Core::IWorkerPool::Assign(&(*workerPool));
        workerPool->Run();

        dsMock = &DeviceSettingsMock::Mock();
        audioMock = &DeviceSettingsAudioMock::Mock();
        videoPortMock = &DeviceSettingsVideoPortMock::Mock();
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
        videoPorts = { MakeVideoPort(VideoPortApi::DS_VIDEO_PORT_TYPE_HDMI) };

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
                configs.videoPorts = videoPorts;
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

        // Connected HDMI display with Dolby Digital surround unless a test says otherwise.
        SetHdmiConnected(true);
        SetSurroundMode(VideoPortApi::DS_VIDEO_PORT_SURROUNDMODE_DD);
    }

    void TearDown() override
    {
        if (initialized) {
            plugin->Deinitialize(&service);
            initialized = false;
        }

        DeviceSettingsMock::Delete();
        PowerManagerMock::Delete();

        Core::IWorkerPool::Assign(nullptr);
        workerPool->Stop();
        workerPool.Release();
        PluginHost::IFactories::Assign(nullptr);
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

    // ------------------------------------------------------------------
    // JSON-RPC helpers
    // ------------------------------------------------------------------
    std::string Call(const std::string& method, const std::string& params)
    {
        std::string response;
        EXPECT_EQ(Core::ERROR_NONE, handler.Invoke(connection, method, params, response)) << response;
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

// ===========================================================================
// getSupportedAudioModes — HDMI0
// ===========================================================================

TEST_F(DisplaySettingsAudioTest, SupportedAudioModes_Hdmi0_DolbyDigitalSurround)
{
    SetSurroundMode(VideoPortApi::DS_VIDEO_PORT_SURROUNDMODE_DD);
    InitPlugin();

    EXPECT_THAT(SupportedModes("{\"audioPort\":\"HDMI0\"}"),
                ElementsAre("STEREO", "PASSTHRU", "AUTO (Dolby Digital 5.1)"));
}

TEST_F(DisplaySettingsAudioTest, SupportedAudioModes_Hdmi0_DolbyDigitalPlusSurround)
{
    SetSurroundMode(VideoPortApi::DS_VIDEO_PORT_SURROUNDMODE_DDPLUS);
    InitPlugin();

    EXPECT_THAT(SupportedModes("{\"audioPort\":\"HDMI0\"}"),
                ElementsAre("STEREO", "PASSTHRU", "AUTO (Dolby Digital Plus)"));
}

TEST_F(DisplaySettingsAudioTest, SupportedAudioModes_Hdmi0_NoSurround_ReportsAutoStereo)
{
    SetSurroundMode(VideoPortApi::DS_VIDEO_PORT_SURROUNDMODE_NONE);
    InitPlugin();

    EXPECT_THAT(SupportedModes("{\"audioPort\":\"HDMI0\"}"),
                ElementsAre("STEREO", "PASSTHRU", "AUTO (Stereo)"));
}

TEST_F(DisplaySettingsAudioTest, SupportedAudioModes_Hdmi0_DisplayDisconnected_ReportsAutoStereo)
{
    SetHdmiConnected(false);
    InitPlugin();

    // Surround capability is only queried when a display is connected.
    EXPECT_CALL(*videoPortMock, GetVideoPortDisplaySurroundMode(_, _)).Times(0);

    EXPECT_THAT(SupportedModes("{\"audioPort\":\"HDMI0\"}"),
                ElementsAre("STEREO", "PASSTHRU", "AUTO (Stereo)"));
}

TEST_F(DisplaySettingsAudioTest, SupportedAudioModes_Hdmi0_SurroundQueryFails_ReportsAutoStereo)
{
    ON_CALL(*videoPortMock, GetVideoPortDisplaySurroundMode(kVideoHdmiHandle, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    InitPlugin();

    EXPECT_THAT(SupportedModes("{\"audioPort\":\"HDMI0\"}"),
                ElementsAre("STEREO", "PASSTHRU", "AUTO (Stereo)"));
}

TEST_F(DisplaySettingsAudioTest, SupportedAudioModes_Hdmi0_DoesNotListSurroundMode)
{
    InitPlugin();

    // SURROUND is replaced by the AUTO entry for HDMI0.
    EXPECT_THAT(SupportedModes("{\"audioPort\":\"HDMI0\"}"), ::testing::Not(::testing::Contains("SURROUND")));
}

TEST_F(DisplaySettingsAudioTest, SupportedAudioModes_Hdmi0_DolbyModesFromTypeMask)
{
    SetAudioTypeMask(Audio::AUDIO_PORT_TYPE_HDMI,
                     Bit(Audio::AUDIO_STEREO_STEREO) | Bit(Audio::AUDIO_STEREO_DD) | Bit(Audio::AUDIO_STEREO_DDPLUS));
    InitPlugin();

    EXPECT_THAT(SupportedModes("{\"audioPort\":\"HDMI0\"}"),
                ElementsAre("STEREO", "DOLBYDIGITAL", "DOLBYDIGITALPLUS", "AUTO (Dolby Digital 5.1)"));
}

TEST_F(DisplaySettingsAudioTest, SupportedAudioModes_Hdmi0_NoAudioTypeConfig_OnlyAutoEntry)
{
    RemoveAudioType(Audio::AUDIO_PORT_TYPE_HDMI);
    InitPlugin();

    EXPECT_THAT(SupportedModes("{\"audioPort\":\"HDMI0\"}"), ElementsAre("AUTO (Dolby Digital 5.1)"));
}

TEST_F(DisplaySettingsAudioTest, SupportedAudioModes_Hdmi0_NoAudioPortConfig_OnlyAutoEntry)
{
    audioPorts.clear();
    InitPlugin();

    EXPECT_THAT(SupportedModes("{\"audioPort\":\"HDMI0\"}"), ElementsAre("AUTO (Dolby Digital 5.1)"));
}

// ===========================================================================
// getSupportedAudioModes — other ports
// ===========================================================================

TEST_F(DisplaySettingsAudioTest, SupportedAudioModes_Spdif0_AppendsSurround)
{
    InitPlugin();

    EXPECT_THAT(SupportedModes("{\"audioPort\":\"SPDIF0\"}"), ElementsAre("STEREO", "PASSTHRU", "SURROUND"));
}

TEST_F(DisplaySettingsAudioTest, SupportedAudioModes_Spdif0_WithoutSurroundSupport_OmitsSurround)
{
    SetAudioTypeMask(Audio::AUDIO_PORT_TYPE_SPDIF, Bit(Audio::AUDIO_STEREO_STEREO) | Bit(Audio::AUDIO_STEREO_PASSTHROUGH));
    InitPlugin();

    EXPECT_THAT(SupportedModes("{\"audioPort\":\"SPDIF0\"}"), ElementsAre("STEREO", "PASSTHRU"));
}

TEST_F(DisplaySettingsAudioTest, SupportedAudioModes_Spdif0_DolbyModesFromTypeMask)
{
    SetAudioTypeMask(Audio::AUDIO_PORT_TYPE_SPDIF,
                     Bit(Audio::AUDIO_STEREO_STEREO) | Bit(Audio::AUDIO_STEREO_PASSTHROUGH) | Bit(Audio::AUDIO_STEREO_DD) | Bit(Audio::AUDIO_STEREO_DDPLUS));
    InitPlugin();

    EXPECT_THAT(SupportedModes("{\"audioPort\":\"SPDIF0\"}"),
                ElementsAre("STEREO", "PASSTHRU", "DOLBYDIGITAL", "DOLBYDIGITALPLUS"));
}

TEST_F(DisplaySettingsAudioTest, SupportedAudioModes_HdmiArc0_AppendsSurround)
{
    InitPlugin();

    EXPECT_THAT(SupportedModes("{\"audioPort\":\"HDMI_ARC0\"}"), ElementsAre("STEREO", "PASSTHRU", "SURROUND"));
}

TEST_F(DisplaySettingsAudioTest, SupportedAudioModes_HdmiArc0_IsNotMatchedByHdmi0)
{
    InitPlugin();

    // "HDMI_ARC0" does not contain "HDMI0": no AUTO entries are produced for ARC.
    const std::vector<std::string> modes = SupportedModes("{\"audioPort\":\"HDMI_ARC0\"}");
    for (const std::string& mode : modes) {
        EXPECT_EQ(std::string::npos, mode.find("AUTO")) << mode;
    }
}

TEST_F(DisplaySettingsAudioTest, SupportedAudioModes_Headphone0_ListsMaskModesOnly)
{
    InitPlugin();

    EXPECT_THAT(SupportedModes("{\"audioPort\":\"HEADPHONE0\"}"), ElementsAre("MONO", "STEREO"));
}

TEST_F(DisplaySettingsAudioTest, SupportedAudioModes_Speaker0_ListsMaskModesOnly)
{
    InitPlugin();

    EXPECT_THAT(SupportedModes("{\"audioPort\":\"SPEAKER0\"}"), ElementsAre("STEREO"));
}

TEST_F(DisplaySettingsAudioTest, SupportedAudioModes_UnknownPort_ReturnsEmptyList)
{
    InitPlugin();

    EXPECT_THAT(SupportedModes("{\"audioPort\":\"FOO0\"}"), IsEmpty());
}

// ===========================================================================
// getSupportedAudioModes — no audioPort (all ports)
// ===========================================================================

TEST_F(DisplaySettingsAudioTest, SupportedAudioModes_NoPort_ReturnsDeduplicatedUnionWithSurround)
{
    InitPlugin();

    // STEREO is advertised by every port but must be listed once; no AUTO entries without "HDMI0".
    EXPECT_THAT(SupportedModes("{}"), UnorderedElementsAre("STEREO", "PASSTHRU", "MONO", "SURROUND"));
}

TEST_F(DisplaySettingsAudioTest, SupportedAudioModes_EmptyPort_BehavesLikeNoPort)
{
    InitPlugin();

    EXPECT_THAT(SupportedModes("{\"audioPort\":\"\"}"), UnorderedElementsAre("STEREO", "PASSTHRU", "MONO", "SURROUND"));
}

TEST_F(DisplaySettingsAudioTest, SupportedAudioModes_NoPort_WithoutSurroundSupport_OmitsSurround)
{
    SetAudioTypeMask(Audio::AUDIO_PORT_TYPE_HDMI, Bit(Audio::AUDIO_STEREO_STEREO) | Bit(Audio::AUDIO_STEREO_PASSTHROUGH));
    SetAudioTypeMask(Audio::AUDIO_PORT_TYPE_HDMIARC, Bit(Audio::AUDIO_STEREO_STEREO));
    SetAudioTypeMask(Audio::AUDIO_PORT_TYPE_SPDIF, Bit(Audio::AUDIO_STEREO_STEREO));
    InitPlugin();

    EXPECT_THAT(SupportedModes("{}"), UnorderedElementsAre("STEREO", "PASSTHRU", "MONO"));
}

// ===========================================================================
// getSoundMode — HDMI0 connected
// ===========================================================================

TEST_F(DisplaySettingsAudioTest, SoundMode_Hdmi0_AutoWithDolbyDigital)
{
    SetStereoAuto(kHdmiHandle, 1);
    SetSurroundMode(VideoPortApi::DS_VIDEO_PORT_SURROUNDMODE_DD);
    InitPlugin();

    EXPECT_EQ("AUTO (Dolby Digital 5.1)", SoundMode("{\"audioPort\":\"HDMI0\"}"));
}

TEST_F(DisplaySettingsAudioTest, SoundMode_Hdmi0_AutoWithDolbyDigitalPlus)
{
    SetStereoAuto(kHdmiHandle, 1);
    SetSurroundMode(VideoPortApi::DS_VIDEO_PORT_SURROUNDMODE_DDPLUS);
    InitPlugin();

    EXPECT_EQ("AUTO (Dolby Digital Plus)", SoundMode("{\"audioPort\":\"HDMI0\"}"));
}

TEST_F(DisplaySettingsAudioTest, SoundMode_Hdmi0_AutoWithoutSurround)
{
    SetStereoAuto(kHdmiHandle, 1);
    SetSurroundMode(VideoPortApi::DS_VIDEO_PORT_SURROUNDMODE_NONE);
    InitPlugin();

    EXPECT_EQ("AUTO (Stereo)", SoundMode("{\"audioPort\":\"HDMI0\"}"));
}

TEST_F(DisplaySettingsAudioTest, SoundMode_Hdmi0_SurroundModeIsTreatedAsAuto)
{
    SetStereoAuto(kHdmiHandle, 0);
    SetStereoMode(kHdmiHandle, Audio::AUDIO_STEREO_SURROUND);
    SetSurroundMode(VideoPortApi::DS_VIDEO_PORT_SURROUNDMODE_DD);
    InitPlugin();

    EXPECT_EQ("AUTO (Dolby Digital 5.1)", SoundMode("{\"audioPort\":\"HDMI0\"}"));
}

TEST_F(DisplaySettingsAudioTest, SoundMode_Hdmi0_AutoSurroundQueryFails_ReportsAutoStereo)
{
    SetStereoAuto(kHdmiHandle, 1);
    ON_CALL(*videoPortMock, GetVideoPortDisplaySurroundMode(kVideoHdmiHandle, _))
        .WillByDefault(Return(Core::ERROR_GENERAL));
    InitPlugin();

    EXPECT_EQ("AUTO (Stereo)", SoundMode("{\"audioPort\":\"HDMI0\"}"));
}

TEST_F(DisplaySettingsAudioTest, SoundMode_Hdmi0_DolbyDigitalMode)
{
    SetStereoAuto(kHdmiHandle, 0);
    SetStereoMode(kHdmiHandle, Audio::AUDIO_STEREO_DD);
    InitPlugin();

    EXPECT_EQ("DOLBYDIGITAL", SoundMode("{\"audioPort\":\"HDMI0\"}"));
}

TEST_F(DisplaySettingsAudioTest, SoundMode_Hdmi0_DolbyDigitalPlusMode)
{
    SetStereoAuto(kHdmiHandle, 0);
    SetStereoMode(kHdmiHandle, Audio::AUDIO_STEREO_DDPLUS);
    InitPlugin();

    EXPECT_EQ("DOLBYDIGITALPLUS", SoundMode("{\"audioPort\":\"HDMI0\"}"));
}

TEST_F(DisplaySettingsAudioTest, SoundMode_Hdmi0_ManualModesUseModeName)
{
    SetStereoAuto(kHdmiHandle, 0);
    InitPlugin();

    const struct {
        StereoMode mode;
        const char* expected;
    } cases[] = {
        { Audio::AUDIO_STEREO_MONO, "MONO" },
        { Audio::AUDIO_STEREO_STEREO, "STEREO" },
        { Audio::AUDIO_STEREO_PASSTHROUGH, "PASSTHRU" },
    };
    for (const auto& c : cases) {
        SCOPED_TRACE(c.expected);
        SetStereoMode(kHdmiHandle, c.mode);
        EXPECT_EQ(c.expected, SoundMode("{\"audioPort\":\"HDMI0\"}"));
    }
}

TEST_F(DisplaySettingsAudioTest, SoundMode_Hdmi0_StereoQueriesFail_FallsBackToStereo)
{
    ON_CALL(*audioMock, GetStereoMode(kHdmiHandle, _, _)).WillByDefault(Return(Core::ERROR_GENERAL));
    ON_CALL(*audioMock, GetStereoAuto(kHdmiHandle, _)).WillByDefault(Return(Core::ERROR_GENERAL));
    InitPlugin();

    EXPECT_EQ("STEREO", SoundMode("{\"audioPort\":\"HDMI0\"}"));
}

// ===========================================================================
// getSoundMode — HDMI0 disconnected
// ===========================================================================

TEST_F(DisplaySettingsAudioTest, SoundMode_Hdmi0_Disconnected_AutoReportsAutoStereo)
{
    SetHdmiConnected(false);
    SetStereoAuto(kHdmiHandle, 1);
    InitPlugin();

    // No surround lookup for a disconnected port.
    EXPECT_CALL(*videoPortMock, GetVideoPortDisplaySurroundMode(_, _)).Times(0);

    EXPECT_EQ("AUTO (Stereo)", SoundMode("{\"audioPort\":\"HDMI0\"}"));
}

TEST_F(DisplaySettingsAudioTest, SoundMode_Hdmi0_Disconnected_SurroundModeReportsAutoStereo)
{
    SetHdmiConnected(false);
    SetStereoAuto(kHdmiHandle, 0);
    SetStereoMode(kHdmiHandle, Audio::AUDIO_STEREO_SURROUND);
    InitPlugin();

    EXPECT_EQ("AUTO (Stereo)", SoundMode("{\"audioPort\":\"HDMI0\"}"));
}

TEST_F(DisplaySettingsAudioTest, SoundMode_Hdmi0_Disconnected_ManualModeUsesModeName)
{
    SetHdmiConnected(false);
    SetStereoAuto(kHdmiHandle, 0);
    SetStereoMode(kHdmiHandle, Audio::AUDIO_STEREO_DD);
    InitPlugin();

    EXPECT_EQ("DOLBYDIGITAL", SoundMode("{\"audioPort\":\"HDMI0\"}"));
}

// ===========================================================================
// getSoundMode — HDMI_ARC0
// ===========================================================================

TEST_F(DisplaySettingsAudioTest, SoundMode_HdmiArc0_Connected_Auto)
{
    SetArcConnected(true);
    SetStereoAuto(kArcHandle, 1);
    InitPlugin();

    EXPECT_EQ("AUTO", SoundMode("{\"audioPort\":\"HDMI_ARC0\"}"));
}

TEST_F(DisplaySettingsAudioTest, SoundMode_HdmiArc0_Connected_ManualMode)
{
    SetArcConnected(true);
    SetStereoAuto(kArcHandle, 0);
    SetStereoMode(kArcHandle, Audio::AUDIO_STEREO_PASSTHROUGH);
    InitPlugin();

    EXPECT_EQ("PASSTHRU", SoundMode("{\"audioPort\":\"HDMI_ARC0\"}"));
}

TEST_F(DisplaySettingsAudioTest, SoundMode_HdmiArc0_Disconnected_Auto)
{
    SetArcConnected(false);
    SetStereoAuto(kArcHandle, 1);
    InitPlugin();

    EXPECT_EQ("AUTO", SoundMode("{\"audioPort\":\"HDMI_ARC0\"}"));
}

TEST_F(DisplaySettingsAudioTest, SoundMode_HdmiArc0_Disconnected_ManualMode)
{
    SetArcConnected(false);
    SetStereoAuto(kArcHandle, 0);
    SetStereoMode(kArcHandle, Audio::AUDIO_STEREO_MONO);
    InitPlugin();

    EXPECT_EQ("MONO", SoundMode("{\"audioPort\":\"HDMI_ARC0\"}"));
}

TEST_F(DisplaySettingsAudioTest, SoundMode_ArcPortNameIsNormalised)
{
    SetArcConnected(true);
    SetStereoAuto(kArcHandle, 1);
    InitPlugin();

    EXPECT_EQ("AUTO", SoundMode("{\"audioPort\":\"HDMI_ARC\"}"));
}

// ===========================================================================
// getSoundMode — SPDIF0 / HEADPHONE0 / SPEAKER0
// ===========================================================================

TEST_F(DisplaySettingsAudioTest, SoundMode_Spdif0_Auto)
{
    SetStereoAuto(kSpdifHandle, 1);
    InitPlugin();

    EXPECT_EQ("AUTO", SoundMode("{\"audioPort\":\"SPDIF0\"}"));
}

TEST_F(DisplaySettingsAudioTest, SoundMode_Spdif0_ManualMode)
{
    SetStereoAuto(kSpdifHandle, 0);
    SetStereoMode(kSpdifHandle, Audio::AUDIO_STEREO_PASSTHROUGH);
    InitPlugin();

    EXPECT_EQ("PASSTHRU", SoundMode("{\"audioPort\":\"SPDIF0\"}"));
}

TEST_F(DisplaySettingsAudioTest, SoundMode_Headphone0_Connected_Auto)
{
    SetHeadphoneConnected(true);
    SetStereoAuto(kHeadphoneHandle, 1);
    InitPlugin();

    EXPECT_EQ("AUTO", SoundMode("{\"audioPort\":\"HEADPHONE0\"}"));
}

TEST_F(DisplaySettingsAudioTest, SoundMode_Headphone0_Connected_ManualMode)
{
    SetHeadphoneConnected(true);
    SetStereoAuto(kHeadphoneHandle, 0);
    SetStereoMode(kHeadphoneHandle, Audio::AUDIO_STEREO_MONO);
    InitPlugin();

    EXPECT_EQ("MONO", SoundMode("{\"audioPort\":\"HEADPHONE0\"}"));
}

TEST_F(DisplaySettingsAudioTest, SoundMode_Headphone0_Disconnected_DefaultsToStereo)
{
    SetHeadphoneConnected(false);
    SetStereoAuto(kHeadphoneHandle, 1);
    SetStereoMode(kHeadphoneHandle, Audio::AUDIO_STEREO_MONO);
    InitPlugin();

    EXPECT_EQ("STEREO", SoundMode("{\"audioPort\":\"HEADPHONE0\"}"));
}

TEST_F(DisplaySettingsAudioTest, SoundMode_Speaker0_UsesModeName)
{
    SetStereoAuto(kSpeakerHandle, 1);
    SetStereoMode(kSpeakerHandle, Audio::AUDIO_STEREO_MONO);
    InitPlugin();

    // SPEAKER ports are always connected and never report AUTO.
    EXPECT_EQ("MONO", SoundMode("{\"audioPort\":\"SPEAKER0\"}"));
}

// ===========================================================================
// getSoundMode — audioPort resolution
// ===========================================================================

TEST_F(DisplaySettingsAudioTest, SoundMode_InvalidPort_FallsBackToHdmi0)
{
    SetStereoAuto(kHdmiHandle, 0);
    SetStereoMode(kHdmiHandle, Audio::AUDIO_STEREO_DD);
    InitPlugin();

    EXPECT_EQ("DOLBYDIGITAL", SoundMode("{\"audioPort\":\"FOO0\"}"));
}

TEST_F(DisplaySettingsAudioTest, SoundMode_HdmiPortNameIsNormalised)
{
    SetStereoAuto(kHdmiHandle, 0);
    SetStereoMode(kHdmiHandle, Audio::AUDIO_STEREO_DDPLUS);
    InitPlugin();

    EXPECT_EQ("DOLBYDIGITALPLUS", SoundMode("{\"audioPort\":\"HDMI1\"}"));
}

TEST_F(DisplaySettingsAudioTest, SoundMode_NoPort_HdmiConnected_UsesHdmi0)
{
    SetStereoAuto(kHdmiHandle, 1);
    SetSurroundMode(VideoPortApi::DS_VIDEO_PORT_SURROUNDMODE_DD);
    InitPlugin();

    EXPECT_EQ("AUTO (Dolby Digital 5.1)", SoundMode("{}"));
}

TEST_F(DisplaySettingsAudioTest, SoundMode_NoPort_NoDisplayConnected_StaysOnHdmi0)
{
    SetHdmiConnected(false);
    SetStereoAuto(kHdmiHandle, 1);
    InitPlugin();

    EXPECT_EQ("AUTO (Stereo)", SoundMode("{}"));
}

TEST_F(DisplaySettingsAudioTest, SoundMode_NoPort_OnlyOtherDisplayConnected_UsesSpdif0)
{
    videoPorts.push_back(MakeVideoPort(VideoPortApi::DS_VIDEO_PORT_TYPE_INTERNAL));
    SetHdmiConnected(false);
    SetInternalConnected(true);
    SetStereoAuto(kHdmiHandle, 1);
    SetStereoAuto(kSpdifHandle, 0);
    SetStereoMode(kSpdifHandle, Audio::AUDIO_STEREO_PASSTHROUGH);
    InitPlugin();

    EXPECT_EQ("PASSTHRU", SoundMode("{}"));
}
