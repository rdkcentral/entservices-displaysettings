/*
 * If not stated otherwise in this file or this component's LICENSE file the
 * following copyright and licenses apply:
 *
 * Copyright 2024 RDK Management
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
#include <string>
#include <map>
#include <vector>
#include <cstdint>

using namespace testing;

// ============================================================================
// MOCK IMPLEMENTATIONS FOR ISOLATED UNIT TESTING
// ============================================================================

class MockDisplaySettings {
public:
    std::map<std::string, int> volumeSettings;
    std::map<std::string, bool> muteSettings;
    std::map<std::string, bool> audioPortStatus;
    std::map<std::string, std::string> resolutions;
    std::map<std::string, bool> hdrrSupport;
    std::map<std::string, int> colorDepth;
    std::map<std::string, std::string> audioCapabilities;
    std::map<std::string, std::string> soundModes;
    std::map<std::string, std::string> audioEncodings;
    std::map<std::string, int> dolbyVolumeModes;
    std::map<std::string, bool> dialogEnhancement;
    std::map<std::string, bool> bassEnhancer;
    std::map<std::string, int> equalizerModes;
    std::map<std::string, int> surroundVirtualizer;
    std::map<std::string, bool> surroundDecoder;
    std::map<std::string, int> miSteering;
    std::map<std::string, int> drcModes;
    std::map<std::string, std::string> primaryLanguages;
    std::map<std::string, std::string> secondaryLanguages;
    std::map<std::string, int> faderControl;
    std::vector<std::string> supportedResolutions = {"1920x1080", "1280x720", "3840x2160"};
    std::vector<std::string> eventLog;
    int eventCount = 0;

    bool TryParseIntInRange(const std::string& value, int& result, int minVal, int maxVal) {
        if (value.empty()) return false;
        try {
            std::size_t parsedLength = 0;
            int val = std::stoi(value, &parsedLength);
            if (parsedLength == value.length() && val >= minVal && val <= maxVal) {
                result = val;
                return true;
            }
        } catch (...) {
            return false;
        }
        return false;
    }

    bool TryGetBoolParam(const std::string& value) {
        return value == "true" || value == "TRUE" || value == "True" || value == "1";
    }

    void setVolumeLevel(const std::string& port, int level) {
        if (level >= 0 && level <= 10) {
            volumeSettings[port] = level;
        }
    }

    int getVolumeLevel(const std::string& port) {
        return volumeSettings.count(port) ? volumeSettings[port] : 0;
    }

    void setMuted(const std::string& port, bool muted) {
        muteSettings[port] = muted;
    }

    bool getMuted(const std::string& port) {
        return muteSettings.count(port) ? muteSettings[port] : false;
    }

    void setEnableAudioPort(const std::string& port, bool enabled) {
        audioPortStatus[port] = enabled;
    }

    bool getEnableAudioPort(const std::string& port) {
        return audioPortStatus.count(port) ? audioPortStatus[port] : false;
    }

    void setCurrentResolution(const std::string& res) {
        bool found = false;
        for (const auto& supported : supportedResolutions) {
            if (supported == res) {
                resolutions["current"] = res;
                found = true;
                break;
            }
        }
        if (!found) {
            throw std::runtime_error("Resolution not supported");
        }
    }

    std::string getCurrentResolution() {
        return resolutions.count("current") ? resolutions["current"] : "1920x1080";
    }

    bool isResolutionSupported(const std::string& res) {
        for (const auto& supported : supportedResolutions) {
            if (supported == res) return true;
        }
        return false;
    }

    void setTvHDRSupport(bool supported) {
        hdrrSupport["tv"] = supported;
    }

    bool getTvHDRSupport() {
        return hdrrSupport.count("tv") ? hdrrSupport["tv"] : false;
    }

    void setSettopHDRSupport(bool supported) {
        hdrrSupport["settop"] = supported;
    }

    bool getSettopHDRSupport() {
        return hdrrSupport.count("settop") ? hdrrSupport["settop"] : false;
    }

    void setPreferredColorDepth(int depth) {
        if (depth == 8 || depth == 10 || depth == 12) {
            colorDepth["preferred"] = depth;
        }
    }

    int getPreferredColorDepth() {
        return colorDepth.count("preferred") ? colorDepth["preferred"] : 8;
    }

    void setSettopAudioCapabilities(const std::string& cap) {
        audioCapabilities["settop"] = cap;
    }

    std::string getSettopAudioCapabilities() {
        return audioCapabilities.count("settop") ? audioCapabilities["settop"] : "PCM";
    }

    void setSoundMode(const std::string& mode) {
        soundModes["current"] = mode;
    }

    std::string getSoundMode() {
        return soundModes.count("current") ? soundModes["current"] : "Stereo";
    }

    void setAudioEncoding(const std::string& encoding) {
        audioEncodings["current"] = encoding;
    }

    std::string getAudioEncoding() {
        return audioEncodings.count("current") ? audioEncodings["current"] : "PCM";
    }

    void setDolbyVolumeMode(int mode) {
        if (mode >= 0 && mode <= 3) {
            dolbyVolumeModes["current"] = mode;
        }
    }

    int getDolbyVolumeMode() {
        return dolbyVolumeModes.count("current") ? dolbyVolumeModes["current"] : 0;
    }

    void setDialogEnhancement(bool enabled) {
        dialogEnhancement["current"] = enabled;
    }

    bool getDialogEnhancement() {
        return dialogEnhancement.count("current") ? dialogEnhancement["current"] : false;
    }

    void setBassEnhancer(bool enabled) {
        bassEnhancer["current"] = enabled;
    }

    bool getBassEnhancer() {
        return bassEnhancer.count("current") ? bassEnhancer["current"] : false;
    }

    void setGraphicEqualizerMode(int mode) {
        if (mode >= 0 && mode <= 10) {
            equalizerModes["current"] = mode;
        }
    }

    int getGraphicEqualizerMode() {
        return equalizerModes.count("current") ? equalizerModes["current"] : 0;
    }

    void setSurroundVirtualizer(int value) {
        if (value >= 0 && value <= 96) {
            surroundVirtualizer["current"] = value;
        }
    }

    int getSurroundVirtualizer() {
        return surroundVirtualizer.count("current") ? surroundVirtualizer["current"] : 0;
    }

    void enableSurroundDecoder(bool enabled) {
        surroundDecoder["current"] = enabled;
    }

    bool isSurroundDecoderEnabled() {
        return surroundDecoder.count("current") ? surroundDecoder["current"] : false;
    }

    void setMISteering(int value) {
        miSteering["current"] = value;
    }

    int getMISteering() {
        return miSteering.count("current") ? miSteering["current"] : 0;
    }

    void setDRCMode(int mode) {
        if (mode >= 0 && mode <= 2) {
            drcModes["current"] = mode;
        }
    }

    int getDRCMode() {
        return drcModes.count("current") ? drcModes["current"] : 0;
    }

    void setPrimaryLanguage(const std::string& lang) {
        primaryLanguages["current"] = lang;
    }

    std::string getPrimaryLanguage() {
        return primaryLanguages.count("current") ? primaryLanguages["current"] : "eng";
    }

    void setSecondaryLanguage(const std::string& lang) {
        secondaryLanguages["current"] = lang;
    }

    std::string getSecondaryLanguage() {
        return secondaryLanguages.count("current") ? secondaryLanguages["current"] : "fra";
    }

    void setFaderControl(int value) {
        if (value >= 0 && value <= 100) {
            faderControl["current"] = value;
        }
    }

    int getFaderControl() {
        return faderControl.count("current") ? faderControl["current"] : 50;
    }

    void OnDSResolutionPreChange(const std::string& newResolution) {
        eventLog.push_back("ResolutionPreChange:" + newResolution);
        eventCount++;
    }

    void OnDSResolutionPostChange(const std::string& newResolution) {
        eventLog.push_back("ResolutionPostChange:" + newResolution);
        eventCount++;
    }

    void OnDSVideoFormatUpdate(const std::string& format) {
        eventLog.push_back("VideoFormatUpdate:" + format);
        eventCount++;
    }

    void OnDSAudioFormatUpdate(const std::string& format) {
        eventLog.push_back("AudioFormatUpdate:" + format);
        eventCount++;
    }

    void OnDSAudioPortStateChanged(const std::string& port, bool connected) {
        eventLog.push_back("AudioPortStateChanged:" + port + ":" + (connected ? "connected" : "disconnected"));
        eventCount++;
    }

    void OnDSDisplayHDMIHotPlug(bool connected) {
        eventLog.push_back("DisplayHDMIHotPlug:" + std::string(connected ? "connected" : "disconnected"));
        eventCount++;
    }

    std::vector<std::string> getEventLog() {
        return eventLog;
    }

    int getEventCount() {
        return eventCount;
    }

    void clearEventLog() {
        eventLog.clear();
        eventCount = 0;
    }
};

// ============================================================================
// L1 UNIT TESTS - HELPER UTILITIES
// ============================================================================

class HelperUtilitiesTest : public Test {
protected:
    MockDisplaySettings settings;
};

TEST_F(HelperUtilitiesTest, TryParseIntInRange_ValidInputInRange) {
    int result;
    EXPECT_TRUE(settings.TryParseIntInRange("5", result, 0, 10));
    EXPECT_EQ(result, 5);
}

TEST_F(HelperUtilitiesTest, TryParseIntInRange_ValidInputBoundary) {
    int result;
    EXPECT_TRUE(settings.TryParseIntInRange("0", result, 0, 10));
    EXPECT_EQ(result, 0);
    EXPECT_TRUE(settings.TryParseIntInRange("10", result, 0, 10));
    EXPECT_EQ(result, 10);
}

TEST_F(HelperUtilitiesTest, TryParseIntInRange_OutOfRange) {
    int result;
    EXPECT_FALSE(settings.TryParseIntInRange("11", result, 0, 10));
    EXPECT_FALSE(settings.TryParseIntInRange("-1", result, 0, 10));
}

TEST_F(HelperUtilitiesTest, TryParseIntInRange_InvalidInput) {
    int result;
    EXPECT_FALSE(settings.TryParseIntInRange("", result, 0, 10));
    EXPECT_FALSE(settings.TryParseIntInRange("abc", result, 0, 10));
}

TEST_F(HelperUtilitiesTest, TryParseIntInRange_SpecialCharacters) {
    int result;
    EXPECT_FALSE(settings.TryParseIntInRange("5!", result, 0, 10));
    EXPECT_FALSE(settings.TryParseIntInRange("@5", result, 0, 10));
}

TEST_F(HelperUtilitiesTest, TryGetBoolParam_ValidTrue) {
    EXPECT_TRUE(settings.TryGetBoolParam("true"));
    EXPECT_TRUE(settings.TryGetBoolParam("TRUE"));
    EXPECT_TRUE(settings.TryGetBoolParam("True"));
    EXPECT_TRUE(settings.TryGetBoolParam("1"));
}

TEST_F(HelperUtilitiesTest, TryGetBoolParam_ValidFalse) {
    EXPECT_FALSE(settings.TryGetBoolParam("false"));
    EXPECT_FALSE(settings.TryGetBoolParam("0"));
}

TEST_F(HelperUtilitiesTest, TryGetBoolParam_InvalidInput) {
    EXPECT_FALSE(settings.TryGetBoolParam(""));
    EXPECT_FALSE(settings.TryGetBoolParam("maybe"));
}

// ============================================================================
// L1 UNIT TESTS - AUDIO CONTROL
// ============================================================================

class AudioControlTest : public Test {
protected:
    MockDisplaySettings settings;
};

TEST_F(AudioControlTest, SetAndGetVolumeLevel) {
    settings.setVolumeLevel("HDMI", 7);
    EXPECT_EQ(settings.getVolumeLevel("HDMI"), 7);
}

TEST_F(AudioControlTest, SetVolumeLevelBoundary) {
    settings.setVolumeLevel("HDMI", 0);
    EXPECT_EQ(settings.getVolumeLevel("HDMI"), 0);
    settings.setVolumeLevel("HDMI", 10);
    EXPECT_EQ(settings.getVolumeLevel("HDMI"), 10);
}

TEST_F(AudioControlTest, SetVolumeLevelInvalid) {
    settings.setVolumeLevel("HDMI", 5);
    settings.setVolumeLevel("HDMI", 11);  // Invalid
    EXPECT_EQ(settings.getVolumeLevel("HDMI"), 5);  // Should remain unchanged
}

TEST_F(AudioControlTest, SetAndGetMuted) {
    settings.setMuted("HDMI", true);
    EXPECT_TRUE(settings.getMuted("HDMI"));
    settings.setMuted("HDMI", false);
    EXPECT_FALSE(settings.getMuted("HDMI"));
}

TEST_F(AudioControlTest, SetAndGetAudioPortStatus) {
    settings.setEnableAudioPort("ARC", true);
    EXPECT_TRUE(settings.getEnableAudioPort("ARC"));
    settings.setEnableAudioPort("ARC", false);
    EXPECT_FALSE(settings.getEnableAudioPort("ARC"));
}

TEST_F(AudioControlTest, MultiplePortIndependence) {
    settings.setVolumeLevel("HDMI", 5);
    settings.setVolumeLevel("ARC", 8);
    EXPECT_EQ(settings.getVolumeLevel("HDMI"), 5);
    EXPECT_EQ(settings.getVolumeLevel("ARC"), 8);
}

// ============================================================================
// L1 UNIT TESTS - RESOLUTION MANAGEMENT
// ============================================================================

class ResolutionManagementTest : public Test {
protected:
    MockDisplaySettings settings;
};

TEST_F(ResolutionManagementTest, SetAndGetCurrentResolution) {
    settings.setCurrentResolution("1920x1080");
    EXPECT_EQ(settings.getCurrentResolution(), "1920x1080");
}

TEST_F(ResolutionManagementTest, SetValidResolutions) {
    settings.setCurrentResolution("1280x720");
    EXPECT_EQ(settings.getCurrentResolution(), "1280x720");
    settings.setCurrentResolution("3840x2160");
    EXPECT_EQ(settings.getCurrentResolution(), "3840x2160");
}

TEST_F(ResolutionManagementTest, SetInvalidResolution) {
    settings.setCurrentResolution("1920x1080");
    EXPECT_THROW(settings.setCurrentResolution("9999x9999"), std::runtime_error);
}

TEST_F(ResolutionManagementTest, IsResolutionSupported) {
    EXPECT_TRUE(settings.isResolutionSupported("1920x1080"));
    EXPECT_TRUE(settings.isResolutionSupported("1280x720"));
    EXPECT_TRUE(settings.isResolutionSupported("3840x2160"));
    EXPECT_FALSE(settings.isResolutionSupported("4000x2000"));
}

// ============================================================================
// L1 UNIT TESTS - HDR & CAPABILITIES
// ============================================================================

class HdrCapabilitiesTest : public Test {
protected:
    MockDisplaySettings settings;
};

TEST_F(HdrCapabilitiesTest, SetAndGetTvHDRSupport) {
    settings.setTvHDRSupport(true);
    EXPECT_TRUE(settings.getTvHDRSupport());
    settings.setTvHDRSupport(false);
    EXPECT_FALSE(settings.getTvHDRSupport());
}

TEST_F(HdrCapabilitiesTest, SetAndGetSettopHDRSupport) {
    settings.setSettopHDRSupport(true);
    EXPECT_TRUE(settings.getSettopHDRSupport());
}

TEST_F(HdrCapabilitiesTest, SetAndGetColorDepth) {
    settings.setPreferredColorDepth(10);
    EXPECT_EQ(settings.getPreferredColorDepth(), 10);
    settings.setPreferredColorDepth(12);
    EXPECT_EQ(settings.getPreferredColorDepth(), 12);
}

TEST_F(HdrCapabilitiesTest, SetInvalidColorDepth) {
    settings.setPreferredColorDepth(10);
    settings.setPreferredColorDepth(16);  // Invalid
    EXPECT_EQ(settings.getPreferredColorDepth(), 10);  // Should remain unchanged
}

TEST_F(HdrCapabilitiesTest, SetAndGetAudioCapabilities) {
    settings.setSettopAudioCapabilities("ATMOS");
    EXPECT_EQ(settings.getSettopAudioCapabilities(), "ATMOS");
}

// ============================================================================
// L1 UNIT TESTS - AUDIO PROCESSING
// ============================================================================

class AudioProcessingTest : public Test {
protected:
    MockDisplaySettings settings;
};

TEST_F(AudioProcessingTest, SoundModeManagement) {
    settings.setSoundMode("Mono");
    EXPECT_EQ(settings.getSoundMode(), "Mono");
    settings.setSoundMode("Surround");
    EXPECT_EQ(settings.getSoundMode(), "Surround");
}

TEST_F(AudioProcessingTest, AudioEncodingManagement) {
    settings.setAudioEncoding("PCM");
    EXPECT_EQ(settings.getAudioEncoding(), "PCM");
    settings.setAudioEncoding("ATMOS");
    EXPECT_EQ(settings.getAudioEncoding(), "ATMOS");
}

TEST_F(AudioProcessingTest, DolbyVolumeMode) {
    for (int i = 0; i <= 3; i++) {
        settings.setDolbyVolumeMode(i);
        EXPECT_EQ(settings.getDolbyVolumeMode(), i);
    }
}

TEST_F(AudioProcessingTest, DialogEnhancement) {
    settings.setDialogEnhancement(true);
    EXPECT_TRUE(settings.getDialogEnhancement());
    settings.setDialogEnhancement(false);
    EXPECT_FALSE(settings.getDialogEnhancement());
}

TEST_F(AudioProcessingTest, BassEnhancer) {
    settings.setBassEnhancer(true);
    EXPECT_TRUE(settings.getBassEnhancer());
}

TEST_F(AudioProcessingTest, EqualizerMode) {
    settings.setGraphicEqualizerMode(5);
    EXPECT_EQ(settings.getGraphicEqualizerMode(), 5);
}

TEST_F(AudioProcessingTest, SurroundVirtualizer) {
    settings.setSurroundVirtualizer(50);
    EXPECT_EQ(settings.getSurroundVirtualizer(), 50);
}

TEST_F(AudioProcessingTest, SurroundDecoder) {
    settings.enableSurroundDecoder(true);
    EXPECT_TRUE(settings.isSurroundDecoderEnabled());
}

TEST_F(AudioProcessingTest, MISteering) {
    settings.setMISteering(1);
    EXPECT_EQ(settings.getMISteering(), 1);
}

TEST_F(AudioProcessingTest, DRCMode) {
    settings.setDRCMode(2);
    EXPECT_EQ(settings.getDRCMode(), 2);
}

// ============================================================================
// L1 UNIT TESTS - LANGUAGE & FADER CONTROL
// ============================================================================

class LanguageFaderControlTest : public Test {
protected:
    MockDisplaySettings settings;
};

TEST_F(LanguageFaderControlTest, PrimaryLanguageManagement) {
    settings.setPrimaryLanguage("fra");
    EXPECT_EQ(settings.getPrimaryLanguage(), "fra");
    settings.setPrimaryLanguage("deu");
    EXPECT_EQ(settings.getPrimaryLanguage(), "deu");
}

TEST_F(LanguageFaderControlTest, SecondaryLanguageManagement) {
    settings.setSecondaryLanguage("spa");
    EXPECT_EQ(settings.getSecondaryLanguage(), "spa");
}

TEST_F(LanguageFaderControlTest, FaderControl) {
    settings.setFaderControl(75);
    EXPECT_EQ(settings.getFaderControl(), 75);
    settings.setFaderControl(0);
    EXPECT_EQ(settings.getFaderControl(), 0);
    settings.setFaderControl(100);
    EXPECT_EQ(settings.getFaderControl(), 100);
}

TEST_F(LanguageFaderControlTest, FaderInvalidValue) {
    settings.setFaderControl(50);
    settings.setFaderControl(101);  // Invalid
    EXPECT_EQ(settings.getFaderControl(), 50);  // Should remain unchanged
}

// ============================================================================
// MAIN TEST RUNNER
// ============================================================================

int main(int argc, char **argv) {
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}

