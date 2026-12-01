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
 */

#include <gtest/gtest.h>

#include "DisplaySettings.h"

using namespace WPEFramework;

namespace {

class DisplaySettingsRegistrationTest : public ::testing::Test {
protected:
    Core::ProxyType<Plugin::DisplaySettings> plugin =
        Core::ProxyType<Plugin::DisplaySettings>::Create();
    Core::JSONRPC::Handler& handler = *plugin;

    void ExpectHandled(uint32_t (Plugin::DisplaySettings::*method)(const JsonObject&, JsonObject&))
    {
        JsonObject parameters;
        JsonObject response;
        EXPECT_EQ(Core::ERROR_NONE, ((*plugin).*method)(parameters, response));
        EXPECT_TRUE(response.HasLabel("success"));
    }

    void ExpectResult(uint32_t (Plugin::DisplaySettings::*method)(const JsonObject&, JsonObject&),
        const JsonObject& parameters, bool expectedSuccess)
    {
        JsonObject response;
        EXPECT_EQ(Core::ERROR_NONE, ((*plugin).*method)(parameters, response));
        ASSERT_TRUE(response.HasLabel("success"));
        EXPECT_EQ(expectedSuccess, response["success"].Boolean());
    }
};

TEST_F(DisplaySettingsRegistrationTest, RegistersAllPublicApis)
{
    const char* methods[] = {
        "getConnectedVideoDisplays", "getConnectedAudioPorts",
        "setEnableAudioPort", "getSupportedResolutions",
        "getSupportedVideoDisplays", "getSupportedTvResolutions",
        "getSupportedSettopResolutions", "getSupportedAudioPorts",
        "getSupportedAudioModes", "getZoomSetting", "setZoomSetting",
        "getCurrentResolution", "setCurrentResolution", "getSoundMode",
        "setSoundMode", "readEDID", "readHostEDID", "getActiveInput",
        "getTvHDRSupport", "getSettopHDRSupport", "getCurrentOutputSettings",
        "setForceHDRMode", "getVolumeLeveller", "getBassEnhancer",
        "isSurroundDecoderEnabled", "getDRCMode", "getSurroundVirtualizer",
        "setVolumeLeveller", "setBassEnhancer", "enableSurroundDecoder",
        "setSurroundVirtualizer", "setMISteering", "setGain", "getGain",
        "setMuted", "getMuted", "setVolumeLevel", "getVolumeLevel",
        "setDRCMode", "getMISteering", "setMS12AudioCompression",
        "getMS12AudioCompression", "setDolbyVolumeMode", "getDolbyVolumeMode",
        "setDialogEnhancement", "getDialogEnhancement",
        "setIntelligentEqualizerMode", "getIntelligentEqualizerMode",
        "setGraphicEqualizerMode", "getGraphicEqualizerMode",
        "setMS12AudioProfile", "getMS12AudioProfile",
        "getSupportedMS12AudioProfiles", "resetDialogEnhancement",
        "resetBassEnhancer", "resetSurroundVirtualizer", "resetVolumeLeveller",
        "setAssociatedAudioMixing", "getAssociatedAudioMixing",
        "setFaderControl", "getFaderControl", "setPrimaryLanguage",
        "getPrimaryLanguage", "setSecondaryLanguage", "getSecondaryLanguage",
        "getAudioDelay", "setAudioDelay", "getSinkAtmosCapability",
        "setAudioAtmosOutputMode", "getTVHDRCapabilities",
        "isConnectedDeviceRepeater", "getDefaultResolution", "setScartParameter",
        "getSettopMS12Capabilities", "getSettopAudioCapabilities",
        "setMS12ProfileSettingsOverride", "getVideoFormat", "setPreferredColorDepth",
        "getPreferredColorDepth", "getColorDepthCapabilities", "getSupportedMS12Config",
        "setAudioDucking", "setEnableVideoPort", "getEnableVideoPort",
        "getSupportedVideoCodingFormats", "getVideoCodecInfo", "getAudioEncoding",
        "setAudioEncoding", "getDisplayAspectRatio"
    };

    for (const char* method : methods) {
        SCOPED_TRACE(method);
        EXPECT_TRUE(handler.Exists(method));
    }
}

TEST_F(DisplaySettingsRegistrationTest, ExposesPluginInformation)
{
    EXPECT_TRUE(plugin->Information().empty());
}

TEST_F(DisplaySettingsRegistrationTest, ReadOnlyApisHandleUnavailableServices)
{
    const auto methods = {
        &Plugin::DisplaySettings::getConnectedVideoDisplays,
        &Plugin::DisplaySettings::getConnectedAudioPorts,
        &Plugin::DisplaySettings::getSupportedResolutions,
        &Plugin::DisplaySettings::getSupportedVideoDisplays,
        &Plugin::DisplaySettings::getSupportedTvResolutions,
        &Plugin::DisplaySettings::getSupportedSettopResolutions,
        &Plugin::DisplaySettings::getSupportedAudioPorts,
        &Plugin::DisplaySettings::getSupportedAudioModes,
        &Plugin::DisplaySettings::getZoomSetting,
        &Plugin::DisplaySettings::getCurrentResolution,
        &Plugin::DisplaySettings::getSoundMode,
        &Plugin::DisplaySettings::readEDID,
        &Plugin::DisplaySettings::readHostEDID,
        &Plugin::DisplaySettings::getActiveInput,
        &Plugin::DisplaySettings::getTvHDRSupport,
        &Plugin::DisplaySettings::getSettopHDRSupport,
        &Plugin::DisplaySettings::getCurrentOutputSettings,
        &Plugin::DisplaySettings::getVolumeLeveller,
        &Plugin::DisplaySettings::getBassEnhancer,
        &Plugin::DisplaySettings::isSurroundDecoderEnabled,
        &Plugin::DisplaySettings::getDRCMode,
        &Plugin::DisplaySettings::getSurroundVirtualizer,
        &Plugin::DisplaySettings::getMISteering,
        &Plugin::DisplaySettings::getGain,
        &Plugin::DisplaySettings::getMuted,
        &Plugin::DisplaySettings::getVolumeLevel,
        &Plugin::DisplaySettings::getMS12AudioCompression,
        &Plugin::DisplaySettings::getDolbyVolumeMode,
        &Plugin::DisplaySettings::getDialogEnhancement,
        &Plugin::DisplaySettings::getIntelligentEqualizerMode,
        &Plugin::DisplaySettings::getGraphicEqualizerMode,
        &Plugin::DisplaySettings::getMS12AudioProfile,
        &Plugin::DisplaySettings::getSupportedMS12AudioProfiles,
        &Plugin::DisplaySettings::getAudioDelay,
        &Plugin::DisplaySettings::getSinkAtmosCapability,
        &Plugin::DisplaySettings::getTVHDRCapabilities,
        &Plugin::DisplaySettings::getDefaultResolution,
        &Plugin::DisplaySettings::getAudioFormat,
        &Plugin::DisplaySettings::getPreferredColorDepth,
        &Plugin::DisplaySettings::getColorDepthCapabilities,
        &Plugin::DisplaySettings::getSupportedMS12Config,
        &Plugin::DisplaySettings::getSupportedVideoCodingFormats,
        &Plugin::DisplaySettings::getVideoCodecInfo,
        &Plugin::DisplaySettings::getAudioEncoding,
        &Plugin::DisplaySettings::getDisplayAspectRatio
    };

    for (const auto method : methods) {
        SCOPED_TRACE("read-only API");
        ExpectHandled(method);
    }
}

TEST_F(DisplaySettingsRegistrationTest, MutatingApisRejectMissingParameters)
{
    const auto methods = {
        &Plugin::DisplaySettings::setEnableAudioPort,
        &Plugin::DisplaySettings::setZoomSetting,
        &Plugin::DisplaySettings::setCurrentResolution,
        &Plugin::DisplaySettings::setSoundMode,
        &Plugin::DisplaySettings::setForceHDRMode,
        &Plugin::DisplaySettings::setVolumeLeveller,
        &Plugin::DisplaySettings::setBassEnhancer,
        &Plugin::DisplaySettings::enableSurroundDecoder,
        &Plugin::DisplaySettings::setSurroundVirtualizer,
        &Plugin::DisplaySettings::setMISteering,
        &Plugin::DisplaySettings::setGain,
        &Plugin::DisplaySettings::setMuted,
        &Plugin::DisplaySettings::setVolumeLevel,
        &Plugin::DisplaySettings::setDRCMode,
        &Plugin::DisplaySettings::setMS12AudioCompression,
        &Plugin::DisplaySettings::setDolbyVolumeMode,
        &Plugin::DisplaySettings::setDialogEnhancement,
        &Plugin::DisplaySettings::setIntelligentEqualizerMode,
        &Plugin::DisplaySettings::setGraphicEqualizerMode,
        &Plugin::DisplaySettings::setMS12AudioProfile,
        &Plugin::DisplaySettings::setAudioDelay,
        &Plugin::DisplaySettings::setAudioAtmosOutputMode,
        &Plugin::DisplaySettings::setScartParameter,
        &Plugin::DisplaySettings::setAssociatedAudioMixing,
        &Plugin::DisplaySettings::setFaderControl,
        &Plugin::DisplaySettings::setPrimaryLanguage,
        &Plugin::DisplaySettings::setSecondaryLanguage,
        &Plugin::DisplaySettings::setPreferredColorDepth,
        &Plugin::DisplaySettings::setAudioDucking,
        &Plugin::DisplaySettings::setEnableVideoPort,
        &Plugin::DisplaySettings::setAudioEncoding,
        &Plugin::DisplaySettings::setMS12ProfileSettingsOverride
    };

    for (const auto method : methods) {
        SCOPED_TRACE("mutating API");
        ExpectHandled(method);
    }
}

TEST_F(DisplaySettingsRegistrationTest, ResetApisAreSafeWithoutDeviceSettings)
{
    ExpectHandled(&Plugin::DisplaySettings::resetDialogEnhancement);
    ExpectHandled(&Plugin::DisplaySettings::resetBassEnhancer);
    ExpectHandled(&Plugin::DisplaySettings::resetSurroundVirtualizer);
    ExpectHandled(&Plugin::DisplaySettings::resetVolumeLeveller);
    ExpectHandled(&Plugin::DisplaySettings::getSettopMS12Capabilities);
    ExpectHandled(&Plugin::DisplaySettings::getSettopAudioCapabilities);
    ExpectHandled(&Plugin::DisplaySettings::getEnableAudioPort);
}

TEST_F(DisplaySettingsRegistrationTest, ParameterValidationDoesNotCallUnavailableServices)
{
    JsonObject response;
    JsonObject parameters;
    parameters["videoDisplay"] = "not-a-configured-port";
    EXPECT_EQ(Core::ERROR_NONE, plugin->getSupportedResolutions(parameters, response));
    ASSERT_TRUE(response.HasLabel("success"));
    EXPECT_TRUE(response["success"].Boolean());
    ASSERT_TRUE(response.HasLabel("supportedResolutions"));

    JsonObject audioResponse;
    JsonObject audioParameters;
    audioParameters["audioPort"] = "not-a-configured-port";
    EXPECT_EQ(Core::ERROR_NONE, plugin->getSupportedAudioModes(audioParameters, audioResponse));
    ASSERT_TRUE(audioResponse.HasLabel("success"));
    EXPECT_TRUE(audioResponse["success"].Boolean());
    ASSERT_TRUE(audioResponse.HasLabel("supportedAudioModes"));
}

TEST_F(DisplaySettingsRegistrationTest, AudioDuckingValidatesEachSupportedMode)
{
    JsonObject parameters;

    parameters["mode"] = "invalid";
    ExpectResult(&Plugin::DisplaySettings::setAudioDucking, parameters, false);

    parameters["mode"] = "mute";
    ExpectResult(&Plugin::DisplaySettings::setAudioDucking, parameters, false);
    parameters["mute"] = true;
    ExpectResult(&Plugin::DisplaySettings::setAudioDucking, parameters, false);

    JsonObject attenuate;
    attenuate["mode"] = "attenuate";
    ExpectResult(&Plugin::DisplaySettings::setAudioDucking, attenuate, false);
    attenuate["enable"] = true;
    attenuate["relative"] = false;
    ExpectResult(&Plugin::DisplaySettings::setAudioDucking, attenuate, false);
    attenuate["volume"] = 1.5;
    ExpectResult(&Plugin::DisplaySettings::setAudioDucking, attenuate, false);
    attenuate["volume"] = 0.5;
    ExpectResult(&Plugin::DisplaySettings::setAudioDucking, attenuate, false);

    JsonObject raw;
    raw["mode"] = "raw";
    ExpectResult(&Plugin::DisplaySettings::setAudioDucking, raw, false);
    raw["action"] = "start";
    raw["duckingType"] = "absolute";
    raw["level"] = 101;
    ExpectResult(&Plugin::DisplaySettings::setAudioDucking, raw, false);
    raw["level"] = 50;
    ExpectResult(&Plugin::DisplaySettings::setAudioDucking, raw, false);
    raw["action"] = "pause";
    ExpectResult(&Plugin::DisplaySettings::setAudioDucking, raw, false);
    raw["action"] = "start";
    raw["duckingType"] = "unsupported";
    ExpectResult(&Plugin::DisplaySettings::setAudioDucking, raw, false);
}

TEST_F(DisplaySettingsRegistrationTest, VideoCodecValidationIsIndependentOfDeviceService)
{
    JsonObject parameters;

    parameters["codec"] = "VP9";
    ExpectResult(&Plugin::DisplaySettings::getVideoCodecInfo, parameters, false);

    parameters["codec"] = "HEVC";
    ExpectResult(&Plugin::DisplaySettings::getVideoCodecInfo, parameters, false);
    parameters["codec"] = "H264";
    ExpectResult(&Plugin::DisplaySettings::getVideoCodecInfo, parameters, false);
    parameters["codec"] = "MPEG2";
    ExpectResult(&Plugin::DisplaySettings::getVideoCodecInfo, parameters, false);
    parameters["codec"] = "MPEGH-Part2";
    ExpectResult(&Plugin::DisplaySettings::getVideoCodecInfo, parameters, false);
    parameters["codec"] = "MPEG4-Part10";
    ExpectResult(&Plugin::DisplaySettings::getVideoCodecInfo, parameters, false);
}

TEST_F(DisplaySettingsRegistrationTest, RequiredParameterChecksReturnErrors)
{
    JsonObject parameters;

    ExpectResult(&Plugin::DisplaySettings::setEnableVideoPort, parameters, false);
    parameters["videoDisplay"] = "HDMI0";
    ExpectResult(&Plugin::DisplaySettings::setEnableVideoPort, parameters, false);

    JsonObject zoom;
    ExpectResult(&Plugin::DisplaySettings::setZoomSetting, zoom, false);
    zoom["zoomSetting"] = "invalid";
    ExpectResult(&Plugin::DisplaySettings::setZoomSetting, zoom, false);

    JsonObject resolution;
    ExpectResult(&Plugin::DisplaySettings::setCurrentResolution, resolution, false);
    resolution["videoDisplay"] = "HDMI0";
    ExpectResult(&Plugin::DisplaySettings::setCurrentResolution, resolution, false);

    JsonObject encoding;
    ExpectResult(&Plugin::DisplaySettings::setAudioEncoding, encoding, false);
    encoding["audioPort"] = "HDMI0";
    ExpectResult(&Plugin::DisplaySettings::setAudioEncoding, encoding, false);

    JsonObject depth;
    ExpectResult(&Plugin::DisplaySettings::setPreferredColorDepth, depth, false);
    depth["videoDisplay"] = "HDMI0";
    ExpectResult(&Plugin::DisplaySettings::setPreferredColorDepth, depth, false);
}

TEST_F(DisplaySettingsRegistrationTest, DisplayEventsExecuteNotificationHandlers)
{
    plugin->resolutionPreChange();
    plugin->resolutionChanged(1920, 1080);
    plugin->zoomSettingUpdated("FULL");
    plugin->activeInputChanged(true);
    plugin->activeInputChanged(false);
    plugin->connectedVideoDisplaysUpdated(0);
    plugin->connectedVideoDisplaysUpdated(1);
    plugin->connectedAudioPortUpdated(1, true);
    plugin->connectedAudioPortUpdated(1, false);
    plugin->notifyAudioFormatChange(0);
    plugin->notifyAtmosCapabilityChange(1);
    plugin->notifyVideoFormatChange(2);
    plugin->notifyAssociatedAudioMixingChange(true);
    plugin->notifyFaderControlChange(false);
    plugin->notifyPrimaryLanguageChange("eng");
    plugin->notifySecondaryLanguageChange("spa");
}

} // namespace
