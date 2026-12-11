/*
 * Combined STB/TV DeviceSettings configuration for L2 coverage.
 */

#include "dsTypes.h"
#include "dsUtl.h"
#include "dsVideoResolutionSettings.h"

#ifdef __cplusplus
extern "C" {
#endif

namespace {

dsVideoPortTypeConfig_t kVideoPortConfigs[] = {
    {
        dsVIDEOPORT_TYPE_HDMI,
        "HDMI",
        false,
        true,
        -1,
        dsUTL_DIM(kResolutionsSettings),
        kResolutionsSettings
    },
    {
        dsVIDEOPORT_TYPE_INTERNAL,
        "INTERNAL",
        false,
        true,
        -1,
        dsUTL_DIM(kResolutionsSettings),
        kResolutionsSettings
    }
};

dsVideoPortPortConfig_t kVideoPortPorts[] = {
    {
        {dsVIDEOPORT_TYPE_HDMI, 0},
        {dsAUDIOPORT_TYPE_HDMI, 0},
        "1080p50"
    },
    {
        {dsVIDEOPORT_TYPE_INTERNAL, 0},
        {dsAUDIOPORT_TYPE_SPEAKER, 0},
        "1080i50"
    }
};

int kVideoPortConfigs_size =
    sizeof(kVideoPortConfigs) / sizeof(kVideoPortConfigs[0]);
int kVideoPortPorts_size =
    sizeof(kVideoPortPorts) / sizeof(kVideoPortPorts[0]);

}

#ifdef __cplusplus
}
#endif
