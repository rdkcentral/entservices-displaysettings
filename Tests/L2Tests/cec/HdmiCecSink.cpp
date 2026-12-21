/*
 * If not stated otherwise in this file or this component's LICENSE file the
 * following copyright and licenses apply:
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

#include "Module.h"

namespace WPEFramework {

namespace Plugin {

class HdmiCecSink : public PluginHost::IPlugin, public PluginHost::JSONRPC {
public:
    HdmiCecSink(const HdmiCecSink&) = delete;
    HdmiCecSink& operator=(const HdmiCecSink&) = delete;

    HdmiCecSink()
        : PluginHost::JSONRPC()
    {
        Register<JsonObject, JsonObject>(
            "setTestResult", &HdmiCecSink::SetTestResult, this);
        Register<JsonObject, JsonObject>(
            "setupARCRouting", &HdmiCecSink::Success, this);
        Register<JsonObject, JsonObject>(
            "getEnabled", &HdmiCecSink::Enabled, this);
        Register<JsonObject, JsonObject>(
            "getAudioDeviceConnectedStatus", &HdmiCecSink::Connected, this);
        Register<JsonObject, JsonObject>(
            "sendAudioDevicePowerOnMessage", &HdmiCecSink::Success, this);
        Register<JsonObject, JsonObject>(
            "requestShortAudioDescriptor", &HdmiCecSink::Success, this);
        Register<JsonObject, JsonObject>(
            "requestAudioDevicePowerStatus", &HdmiCecSink::Success, this);
        Register<JsonObject, JsonObject>(
            "sendGetAudioStatusMessage", &HdmiCecSink::Success, this);
        Register<JsonObject, JsonObject>(
            "sendUserControlPressed", &HdmiCecSink::Success, this);
    }

    ~HdmiCecSink() override = default;

    const string Initialize(PluginHost::IShell*) override
    {
        return string();
    }

    void Deinitialize(PluginHost::IShell*) override
    {
    }

    string Information() const override
    {
        return string();
    }

    BEGIN_INTERFACE_MAP(HdmiCecSink)
        INTERFACE_ENTRY(PluginHost::IPlugin)
        INTERFACE_ENTRY(PluginHost::IDispatcher)
    END_INTERFACE_MAP

private:
    uint32_t SetTestResult(
        const JsonObject& parameters,
        JsonObject& response)
    {
        _success = parameters.HasLabel("success")
            ? parameters["success"].Boolean()
            : true;
        _enabled = parameters.HasLabel("enabled")
            ? parameters["enabled"].Boolean()
            : _success;
        _connected = parameters.HasLabel("connected")
            ? parameters["connected"].Boolean()
            : _success;
        response["success"] = true;
        return Core::ERROR_NONE;
    }

    uint32_t Success(
        const JsonObject&,
        JsonObject& response)
    {
        response["success"] = _success;
        return Core::ERROR_NONE;
    }

    uint32_t Enabled(
        const JsonObject&,
        JsonObject& response)
    {
        response["success"] = _success;
        response["enabled"] = _enabled;
        return Core::ERROR_NONE;
    }

    uint32_t Connected(
        const JsonObject&,
        JsonObject& response)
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
