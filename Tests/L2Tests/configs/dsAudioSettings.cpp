/*
 * Combined STB/TV DeviceSettings configuration for L2 coverage.
 */

#ifdef __cplusplus
extern "C" {
#endif

#include "dsTypes.h"
#include "dsUtl.h"

namespace {

dsAudioEncoding_t kHdmiEncodings[] = {
    dsAUDIO_ENC_PCM, dsAUDIO_ENC_AC3, dsAUDIO_ENC_EAC3
};
dsAudioCompression_t kHdmiCompressions[] = {
    dsAUDIO_CMP_NONE, dsAUDIO_CMP_LIGHT,
    dsAUDIO_CMP_MEDIUM, dsAUDIO_CMP_HEAVY
};
dsAudioStereoMode_t kHdmiStereoModes[] = {
    dsAUDIO_STEREO_STEREO, dsAUDIO_STEREO_SURROUND,
    dsAUDIO_STEREO_PASSTHRU, dsAUDIO_STEREO_DD,
    dsAUDIO_STEREO_DDPLUS
};

dsAudioEncoding_t kTvEncodings[] = {
    dsAUDIO_ENC_PCM, dsAUDIO_ENC_AC3
};
dsAudioCompression_t kTvCompressions[] = {
    dsAUDIO_CMP_NONE, dsAUDIO_CMP_LIGHT,
    dsAUDIO_CMP_MEDIUM, dsAUDIO_CMP_HEAVY
};
dsAudioStereoMode_t kTvStereoModes[] = {
    dsAUDIO_STEREO_STEREO, dsAUDIO_STEREO_SURROUND,
    dsAUDIO_STEREO_PASSTHRU
};

dsAudioTypeConfig_t kAudioConfigs[] = {
    {
        dsAUDIOPORT_TYPE_HDMI,
        "HDMI",
        dsUTL_DIM(kHdmiCompressions),
        kHdmiCompressions,
        dsUTL_DIM(kHdmiEncodings),
        kHdmiEncodings,
        dsUTL_DIM(kHdmiStereoModes),
        kHdmiStereoModes
    },
    {
        dsAUDIOPORT_TYPE_SPDIF,
        "SPDIF",
        dsUTL_DIM(kTvCompressions),
        kTvCompressions,
        dsUTL_DIM(kTvEncodings),
        kTvEncodings,
        dsUTL_DIM(kTvStereoModes),
        kTvStereoModes
    },
    {
        dsAUDIOPORT_TYPE_HEADPHONE,
        "HEADPHONE",
        dsUTL_DIM(kTvCompressions),
        kTvCompressions,
        1,
        kTvEncodings,
        2,
        kTvStereoModes
    },
    {
        dsAUDIOPORT_TYPE_SPEAKER,
        "SPEAKER",
        dsUTL_DIM(kTvCompressions),
        kTvCompressions,
        dsUTL_DIM(kTvEncodings),
        kTvEncodings,
        2,
        kTvStereoModes
    },
    {
        dsAUDIOPORT_TYPE_HDMI_ARC,
        "HDMI_ARC",
        dsUTL_DIM(kTvCompressions),
        kTvCompressions,
        dsUTL_DIM(kTvEncodings),
        kTvEncodings,
        dsUTL_DIM(kTvStereoModes),
        kTvStereoModes
    }
};

dsVideoPortPortId_t connectedVOPs[dsAUDIOPORT_TYPE_MAX][dsVIDEOPORT_TYPE_MAX] = {
    {},
    {{dsVIDEOPORT_TYPE_HDMI, 0}},
    {{dsVIDEOPORT_TYPE_INTERNAL, 0}},
    {{dsVIDEOPORT_TYPE_INTERNAL, 0}},
    {{dsVIDEOPORT_TYPE_INTERNAL, 0}},
    {{dsVIDEOPORT_TYPE_INTERNAL, 0}}
};

dsAudioPortConfig_t kAudioPorts[] = {
    {{dsAUDIOPORT_TYPE_HDMI, 0}, connectedVOPs[dsAUDIOPORT_TYPE_HDMI]},
    {{dsAUDIOPORT_TYPE_SPDIF, 0}, connectedVOPs[dsAUDIOPORT_TYPE_SPDIF]},
    {{dsAUDIOPORT_TYPE_HEADPHONE, 0},
        connectedVOPs[dsAUDIOPORT_TYPE_HEADPHONE]},
    {{dsAUDIOPORT_TYPE_SPEAKER, 0},
        connectedVOPs[dsAUDIOPORT_TYPE_SPEAKER]},
    {{dsAUDIOPORT_TYPE_HDMI_ARC, 0},
        connectedVOPs[dsAUDIOPORT_TYPE_HDMI_ARC]}
};

int kAudioConfigs_size = sizeof(kAudioConfigs) / sizeof(kAudioConfigs[0]);
int kAudioPorts_size = sizeof(kAudioPorts) / sizeof(kAudioPorts[0]);

}

#ifdef __cplusplus
}
#endif
