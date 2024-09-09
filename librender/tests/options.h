
#ifndef _options_h_
#define _options_h_

enum GlscaleTestMode {
    AVERAGE_FRAME_TIME,
    FIXED_FRAME_RATE,
    VERIFY_RENDER_OUTPUT,
};

enum GlscaleTestOutputSize {
    OutputSizeFromConfigFile,
    OutputSizeApproximateInput,
    OutputSize320x180,
    OutputSize640x480,
    OutputSize320x240,
};

typedef struct params {
    const char* config;
    const char* testCase;
    int output;
    int mode;
    int fps;
    int period;
    const char* profile;
} params_t;

int parse_options(int argc, char** argv, params_t* p);

#endif
