/*
 * This confidential and proprietary software should be used
 * under the licensing agreement from Allwinner Technology.

 * Copyright (C) 2024-2034 Allwinner Technology Limited
 * All rights reserved.

 * Author:zhengwanyu <zhengwanyu@allwinnertech.com>

 * The entire notice above must be reproduced on all authorised
 * copies and copies may only be made to the extent permitted
 * by a licensing agreement from Allwinner Technology Limited.
 */

#ifdef __ANDROID__
#define LOG_NDEBUG 0
#define LOG_TAG "librender"
#include <log/log.h>
#define AWLOG ALOGD
#else
#define AWLOG printf
#endif

#include "scaler2D.hpp"
#include "drm_fourcc.h"
#include "opencv2/opencv.hpp"


#define ALIGN(x, a) (((x) + (a - 1)) & ~(a - 1))

static const char *
eglErrorString(EGLint code)
{
#define MYERRCODE(x) case x: return #x;
    switch (code) {
    MYERRCODE(EGL_SUCCESS)
    MYERRCODE(EGL_NOT_INITIALIZED)
    MYERRCODE(EGL_BAD_ACCESS)
    MYERRCODE(EGL_BAD_ALLOC)
    MYERRCODE(EGL_BAD_ATTRIBUTE)
    MYERRCODE(EGL_BAD_CONTEXT)
    MYERRCODE(EGL_BAD_CONFIG)
    MYERRCODE(EGL_BAD_CURRENT_SURFACE)
    MYERRCODE(EGL_BAD_DISPLAY)
    MYERRCODE(EGL_BAD_SURFACE)
    MYERRCODE(EGL_BAD_MATCH)
    MYERRCODE(EGL_BAD_PARAMETER)
    MYERRCODE(EGL_BAD_NATIVE_PIXMAP)
    MYERRCODE(EGL_BAD_NATIVE_WINDOW)
    MYERRCODE(EGL_CONTEXT_LOST)
    default:
        return "unknown";
    }
#undef MYERRCODE
}

static int
checkEglErrorState(void)
{
    EGLint code;

    code = eglGetError();
    if (code != EGL_SUCCESS) {
        AWLOG("EGL error state: %s (0x%04lx)\n",
            eglErrorString(code), (long)code);
        return -1;
    }

    return 0;
}

static const char *
glErrorString(EGLint code)
{
#define MYERRCODE(x) case x: return #x;
    switch (code) {
    MYERRCODE(GL_NO_ERROR);
    MYERRCODE(GL_INVALID_ENUM);
    MYERRCODE(GL_INVALID_VALUE);
    MYERRCODE(GL_INVALID_OPERATION);
    MYERRCODE(GL_STACK_OVERFLOW_KHR);
    MYERRCODE(GL_STACK_UNDERFLOW_KHR);
    MYERRCODE(GL_OUT_OF_MEMORY);
    default:
        return "unknown";
}
#undef MYERRCODE
}


static int checkGlErrorState(void)
{
    EGLint code;

    code = glGetError();
    if (code != GL_NO_ERROR) {
        AWLOG("GL error state: %s (0x%04lx)\n",
            glErrorString(code), (long)code);
        return -1;
    }

    return 0;
}

Scaler2D::Scaler2D()
{
    initEGL();
}

Scaler2D::~Scaler2D()
{
    destroyEGL();
}

int Scaler2D::initEGL(void)
{
    EGLConfig config;
    EGLint num_config;

    mEglDisplay = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (mEglDisplay == EGL_NO_DISPLAY) {
        checkEglErrorState();
        AWLOG("Error: No display found!\n");
        return -1;
    }


    EGLint eglMajor, eglMinor;
    if (!eglInitialize(mEglDisplay,
        &eglMajor, &eglMinor)) {
        AWLOG("Error: eglInitialise failed!\n");
        return -1;
    }
    AWLOG("support EGL version: %d.%d\n", eglMajor, eglMinor);

    AWLOG("EGL Version: \"%s\"\n",
           eglQueryString(mEglDisplay, EGL_VERSION));
    AWLOG("EGL Vendor: \"%s\"\n",
           eglQueryString(mEglDisplay, EGL_VENDOR));
    AWLOG("EGL Extensions: \"%s\"\n",
           eglQueryString(mEglDisplay, EGL_EXTENSIONS));
    AWLOG("\n\n\n");

    /*if (!eglBindAPI (EGL_OPENGL_ES_API)) {
        AWLOG("failed to bind api EGL_OPENGL_ES_API\n");
        return -1;
    }*/

    EGLint const config_attribute_list[] = {
        EGL_RED_SIZE, 8,
        EGL_GREEN_SIZE, 8,
        EGL_BLUE_SIZE, 8,
        EGL_ALPHA_SIZE, 8,
        EGL_BUFFER_SIZE, 32,
        EGL_DEPTH_SIZE, 24,
        EGL_NONE
    };
    eglChooseConfig(mEglDisplay, config_attribute_list, &config, 1, &num_config);
    if (num_config < 1) {
        AWLOG("No matching egl configs found\n");
        return -1;
    }
    if (!config) {
        AWLOG("get matching config failed");
        return -1;
    }

    static const EGLint context_attribute_list[] = {
        EGL_CONTEXT_CLIENT_VERSION, 2,
        EGL_NONE
    };
    mEglContext = eglCreateContext(mEglDisplay, config, EGL_NO_CONTEXT, context_attribute_list);
    if (mEglContext == EGL_NO_CONTEXT) {
        AWLOG("eglCreateContext failed!\n");
        checkEglErrorState();
        return -1;
    }

    if (!eglMakeCurrent(mEglDisplay, EGL_NO_SURFACE, EGL_NO_SURFACE, mEglContext)) {
        AWLOG("eglMakeCurrent failed!\n");
        checkEglErrorState();
        return -1;
    }

    if (checkEglErrorState())
        return -1;

    eglCreateImageKHR = (PFNEGLCREATEIMAGEKHRPROC)
                eglGetProcAddress("eglCreateImageKHR");
    if (!eglCreateImageKHR) {
        AWLOG("get eglCreateImageKHR failed\n");
        return -1;
    }

    eglDestroyImageKHR = (PFNEGLDESTROYIMAGEKHRPROC)
                eglGetProcAddress("eglDestroyImageKHR");
    if (!eglDestroyImageKHR) {
        AWLOG("get eglDestroyImageKHR failed\n");
        return -1;
    }

    glEGLImageTargetTexture2DOES = (PFNGLEGLIMAGETARGETTEXTURE2DOESPROC)
                eglGetProcAddress("glEGLImageTargetTexture2DOES");
    if (!glEGLImageTargetTexture2DOES) {
        AWLOG("get glEGLImageTargetTexture2DOES failed\n");
        return -1;
    }

    eglCreateSyncKHR = (PFNEGLCREATESYNCKHRPROC)
                eglGetProcAddress("eglCreateSyncKHR");
    if (!eglCreateSyncKHR) {
        AWLOG("get eglCreateSyncKHR failed\n");
        return -1;
    }

    eglDestroySyncKHR = (PFNEGLDESTROYSYNCKHRPROC)
                eglGetProcAddress("eglDestroySyncKHR");
    if (!eglDestroySyncKHR) {
        AWLOG("get eglDestroySyncKHR\n");
        return -1;
    }
    eglClientWaitSyncKHR = (PFNEGLCLIENTWAITSYNCKHRPROC)
                eglGetProcAddress("eglClientWaitSyncKHR");
    if (!eglClientWaitSyncKHR) {
        AWLOG("get eglClientWaitSyncKHR\n");
        return -1;
    }

    return 0;
}

void Scaler2D::destroyEGL(void)
{
    destroyShaderProgram();
    eglDestroyContext(mEglDisplay, mEglContext);
}

int Scaler2D::createShader(struct Shader *shader, int type, const char *source)
{
    GLint ret;

    shader->id = glCreateShader(type);
    if (!shader->id) {
        checkGlErrorState();
        return -1;
    }

    glShaderSource(shader->id, 1, &source, NULL);
    glCompileShader(shader->id);

    glGetShaderiv(shader->id, GL_COMPILE_STATUS, &ret);
    if (!ret) {
        char *log;

        AWLOG("Error: shader compilation failed, type:%d!\n",
                        type);
        glGetShaderiv(shader->id, GL_INFO_LOG_LENGTH, &ret);

        if (ret > 1) {
            log = (char *)malloc(ret);
            glGetShaderInfoLog(shader->id, ret, NULL, log);
            AWLOG("%s", log);
            free(log);
        }
        return -1;
    }

    return 0;
}

int Scaler2D::createShaderProgram(const char *vertex, const char *fragment)
{
    GLint ret;

    if (createShader(&mVs, GL_VERTEX_SHADER, vertex) < 0) {
        AWLOG("createShader vertex shader failed!\n");
        return -1;
    }

    if (createShader(&mFs, GL_FRAGMENT_SHADER, fragment) < 0) {
        AWLOG("createShader fragment shader failed!\n");
        return -1;
    }

    mShaderProgram = glCreateProgram();
    if (!mShaderProgram) {
        AWLOG("Error: failed to create shader_program!\n");
        return -1;
    }

    glAttachShader(mShaderProgram, mVs.id);
    glAttachShader(mShaderProgram, mFs.id);

    glLinkProgram(mShaderProgram);

    glGetProgramiv(mShaderProgram, GL_LINK_STATUS, &ret);
    if (!ret) {
        char *log;

        AWLOG("Error: shader_program linking failed!\n");
        glGetProgramiv(mShaderProgram, GL_INFO_LOG_LENGTH, &ret);

        if (ret > 1) {
            log = (char *)malloc(ret);
            glGetProgramInfoLog(mShaderProgram, ret, NULL, log);
            AWLOG("%s", log);
            free(log);
        }
        return -1;
    }
    glUseProgram(mShaderProgram);

    return 0;
}

void Scaler2D::destroyShaderProgram(void)
{
    if (mShaderProgram) {
        glDeleteProgram(mShaderProgram);
        mShaderProgram = 0;
    }

    if (mFs.id)
        glDeleteShader(mFs.id);

    if (mVs.id)
        glDeleteShader(mVs.id);
}

int Scaler2D::createTexture(EGLint dmaFd, EGLint offset,
                                 EGLint width, EGLint height, EGLint format,
                                 struct Texture *tex)
{
    int atti = 0;
    EGLint attribs0[30] = { 0 };

    AWLOG("createTexture offset=%d, width=%d, height=%d\n", offset, width, height);
    //offset = offset & ~0x3F;
    //width = width & ~0x3F;
    //height = height & ~0x1F;
    //AWLOG("aligned offset=%d, width=%d, height=%d\n", offset, width, height);
    attribs0[atti++] = EGL_WIDTH;
    attribs0[atti++] = width;
    attribs0[atti++] = EGL_HEIGHT;
    attribs0[atti++] = height;

    switch (format) {
    case DRM_FORMAT_R8:
        attribs0[atti++] = EGL_LINUX_DRM_FOURCC_EXT;
        attribs0[atti++] = DRM_FORMAT_R8;

        attribs0[atti++] = EGL_DMA_BUF_PLANE0_FD_EXT;
        attribs0[atti++] = dmaFd;
        attribs0[atti++] = EGL_DMA_BUF_PLANE0_OFFSET_EXT;
        attribs0[atti++] = offset;
        attribs0[atti++] = EGL_DMA_BUF_PLANE0_PITCH_EXT;
        attribs0[atti++] = width;
        break;
    case DRM_FORMAT_GR88:
        attribs0[atti++] = EGL_LINUX_DRM_FOURCC_EXT;
        attribs0[atti++] = DRM_FORMAT_GR88;

        attribs0[atti++] = EGL_DMA_BUF_PLANE0_FD_EXT;
        attribs0[atti++] = dmaFd;
        attribs0[atti++] = EGL_DMA_BUF_PLANE0_OFFSET_EXT;
        attribs0[atti++] = offset;
        attribs0[atti++] = EGL_DMA_BUF_PLANE0_PITCH_EXT;
        attribs0[atti++] = width * 2;
        break;
    default:
        AWLOG("UnSupport pixel format:0x%x\n", format);
        return -1;
    }
    attribs0[atti++] = EGL_NONE;

    tex->img = eglCreateImageKHR(mEglDisplay, EGL_NO_CONTEXT, EGL_LINUX_DMA_BUF_EXT, 0, attribs0);
    if (tex->img == EGL_NO_IMAGE_KHR) {
        checkEglErrorState();
        AWLOG("eglCreateImageKHR failed\n");
        return -1;
    }


    glGenTextures(1, &tex->id);
    glBindTexture(GL_TEXTURE_EXTERNAL_OES, tex->id);

    glTexParameteri(GL_TEXTURE_EXTERNAL_OES, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_EXTERNAL_OES, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_EXTERNAL_OES, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_EXTERNAL_OES, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    glEGLImageTargetTexture2DOES(GL_TEXTURE_EXTERNAL_OES, tex->img);
    if (checkEglErrorState())
        return -1;
    if (checkGlErrorState())
        return -1;

    return 0;
}

void Scaler2D::destroyTexture(const struct Texture *tex)
{
    glDeleteTextures(1, &tex->id);
    eglDestroyImageKHR(mEglDisplay, tex->img);
}

int Scaler2D::setTexture(EGLint dmaFd, EGLint offset,
                                 EGLint width, EGLint height, EGLint format)
{
    struct Texture tex;

    memset(&tex, 0, sizeof(tex));

    if (createTexture(dmaFd, offset, width, height, format, &tex) < 0) {
        AWLOG("createTexture failed\n");
        return -1;
    }

    mTex.push_back(tex);

    return 0;
}

int Scaler2D::setFBO(EGLint dmaFd, EGLint offset,
                     EGLint width, EGLint height, EGLint format)
{
    struct FBO fbo;

    memset(&fbo, 0, sizeof(fbo));

    if (createTexture(dmaFd, offset, width, height, format, &fbo.tex) < 0) {
        AWLOG("createTexture failed\n");
        return -1;
    }

    glGenFramebuffers(1, &fbo.id);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo.id);

    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_EXTERNAL_OES, fbo.tex.id, 0);
    uint32_t glStatus = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    if (glStatus != GL_FRAMEBUFFER_COMPLETE) {
        AWLOG("glCheckFramebufferStatus error 0x%x Tex:%d fbo:%d\n", glStatus, fbo.tex.id, fbo.id);
        return -1;
    }

    if (checkGlErrorState())
        return -1;

    mFbo.push_back(fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    return 0;
}

int Scaler2D::setTexFbo(int fdIn, int fdOut, RenderData& data) {
    if (setTexture(fdIn, data.texOffset, data.texWidth, data.texHeight, data.texFormat) < 0) {
        AWLOG("setTexture failed\n");
        return -1;
    }

    if (setFBO(fdOut, data.fboOffset, data.fboWidth, data.fboHeight, data.fboFormat) < 0) {
        AWLOG("setFBO failed\n");
        return -1;
    }
    return 0;
}

static inline void* map_dmabuf(int fd, int size)
{
    void* vaddr = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (vaddr == MAP_FAILED) {
        ALOGE("mmap failed: %s", strerror(errno));
        return NULL;
    }
    return vaddr;
}

static inline void unmap_dmabuf(void* vaddr, int size)
{
    munmap(vaddr, size);
}

void Scaler2D::destroyFBO(const struct FBO *fbo)
{
    glDeleteFramebuffers(1, &fbo->id);
    destroyTexture(&fbo->tex);
}

int Scaler2D::plannerYUVChannelRenderPass(const RenderData& data)
{
    GLuint tex = data.texId;
    GLuint fbo = data.fboId;
    unsigned int texWidth = data.texWidth;
    unsigned int texHeight = data.texHeight;
    unsigned int fboWidth = data.fboWidth;
    unsigned int fboHeight = data.fboHeight;
    Rect crop = data.texCrop;
    Rect dst = data.fboCrop;

    glBindFramebuffer(GL_FRAMEBUFFER, fbo);

    glViewport(0,  0, fboWidth, fboHeight);

    glDisable(GL_BLEND);
    // glClearColor(0.0, 0.0, 0.0, 0.0);
    // glClear(GL_COLOR_BUFFER_BIT);

    glUseProgram(mShaderProgram);

    float texLeft   = static_cast<float>(crop.left)   / static_cast<float>(texWidth);
    float texTop    = static_cast<float>(crop.top)    / static_cast<float>(texHeight);
    float texRight  = static_cast<float>(crop.right)  / static_cast<float>(texWidth);
    float texBottom = static_cast<float>(crop.bottom) / static_cast<float>(texHeight);

    GLfloat texVertices[] = {
        texLeft,  texBottom,
        texRight, texBottom,
        texRight, texTop,
        texLeft,  texTop,
    };


    float dstLeft   = -1 + (2.0f * static_cast<float>(dst.left))   / static_cast<float>(fboWidth);
    float dstRight  = -1 + (2.0f * static_cast<float>(dst.right))  / static_cast<float>(fboWidth);
    float dstTop    = 1 - (2.0f * (static_cast<float>(fboHeight) - static_cast<float>(dst.top)))    / static_cast<float>(fboHeight);
    float dstBottom = 1 - (2.0f * (static_cast<float>(fboHeight) - static_cast<float>(dst.bottom))) / static_cast<float>(fboHeight);

    GLfloat vertices[] = {
        dstLeft,  dstBottom, 0.0f, 1.0f,
        dstRight, dstBottom, 0.0f, 1.0f,
        dstRight, dstTop,    0.0f, 1.0f,
        dstLeft,  dstTop,    0.0f, 1.0f,
    };
    AWLOG(  "texVertices = [%f %f\n"
            "               %f %f\n"
            "               %f %f\n"
            "               %f %f]\n",
            texVertices[0], texVertices[1],
            texVertices[2], texVertices[3],
            texVertices[4], texVertices[5],
            texVertices[6], texVertices[7]);
    AWLOG(  "vertices = [%f %f %f %f\n"
            "            %f %f %f %f\n"
            "            %f %f %f %f\n"
            "            %f %f %f %f]\n",
            vertices[0], vertices[1], vertices[2], vertices[3],
            vertices[4], vertices[5], vertices[6], vertices[7],
            vertices[8], vertices[9], vertices[10], vertices[11],
            vertices[12], vertices[13], vertices[14], vertices[15]);

    GLint positionLoc = glGetAttribLocation(mShaderProgram, "aPosition");
    glVertexAttribPointer(positionLoc, 4, GL_FLOAT, GL_FALSE, 0, vertices);
    glEnableVertexAttribArray(positionLoc);

    GLint textureLoc = glGetAttribLocation(mShaderProgram, "aTexCoord");
    glVertexAttribPointer(textureLoc, 2, GL_FLOAT, GL_FALSE, 0, texVertices);
    glEnableVertexAttribArray(textureLoc);

    GLint vTexSamplerHandler = glGetUniformLocation(mShaderProgram, "uTexSampler");
    glUniform1i(vTexSamplerHandler, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_EXTERNAL_OES, tex);

    glDrawArrays(GL_TRIANGLE_FAN, 0, 4);

    if (checkGlErrorState()) {
        AWLOG("plannerYUVChannelRenderPass failed\n");
        return -1;
    }
    if (checkEglErrorState())
        return -1;

    return 0;
}

int Scaler2D::renderPlannerYUVChannel(int fdIn, int inWidth, int inHeight, int srcFormat,
        int fdOut, int outWidth, int outHeight, int dstFormat,
        int left, int top, int right, int bottom, int outW, int outH,
        unsigned int channelMask)
{
    if (!mShaderProgram) {
        const char *vertexShaderSource =
            "attribute vec4 aPosition;                               \n"
            "attribute vec2 aTexCoord;                               \n"
            "varying vec2 vTexCoord;                                 \n"
            "void main()                                             \n"
            "{                                                       \n"
            "   vTexCoord = vec2(aTexCoord.x, aTexCoord.y);          \n"
            "   gl_Position = aPosition;                             \n"
            "}                                                       \n";
        const char *fragmentShaderSource =
            "#extension GL_OES_EGL_image_external : require          \n"
            "precision mediump float;                                \n"
            "uniform samplerExternalOES uTexSampler;                 \n"
            "varying vec2 vTexCoord;                                 \n"
            "void main()                                             \n"
            "{                                                       \n"
            "   gl_FragColor = texture2D(uTexSampler, vTexCoord);    \n"
            //"   gl_FragColor = vec4(1.0);                            \n"
            "}                                                       \n";
        if (createShaderProgram(vertexShaderSource, fragmentShaderSource) < 0) {
            AWLOG("createShaderProgram failed\n");
            return -1;
        }
    }
    AWLOG("renderPlannerYUVChannel(in %d, %d, %d, 0x%x; out %d, %d, %d, 0x%x; "
            "%d, %d, %d, %d, %d, %d, 0x%x\n",
            fdIn, inWidth, inHeight, srcFormat, fdOut, outWidth, outHeight, dstFormat,
            left, top, right, bottom, outW, outH, channelMask);

    Rect crop(left, top, right, bottom);
    Rect dst(0, 0, outW, outH);
    Rect uvCrop(left / 2, top / 2, right / 2, bottom / 2);
    Rect uvDst(0, 0, outW / 2, outH / 2);
    RenderData yData = {
        .texId = 0,
        .texOffset = 0,
        .texWidth = inWidth,
        .texHeight = inHeight,
        .texFormat = DRM_FORMAT_R8,
        .texCrop = crop,
        .fboId = 0,
        .fboOffset = 0,
        .fboWidth = outWidth,
        .fboHeight = outHeight,
        .fboFormat = DRM_FORMAT_R8,
        .fboCrop = dst
    };
    RenderData uData = {
        .texId = 0,
        .texOffset = inWidth * inHeight,
        .texWidth = inWidth / 2,
        .texHeight = inHeight / 2,
        .texFormat = DRM_FORMAT_R8,
        .texCrop = uvCrop,
        .fboId = 0,
        .fboOffset = outWidth * outHeight,
        .fboWidth = outWidth / 2,
        .fboHeight = outHeight / 2,
        .fboFormat = DRM_FORMAT_R8,
        .fboCrop = uvDst
    };
    RenderData vData = {
        .texId = 0,
        .texOffset = inWidth * inHeight * 5 / 4,
        .texWidth = inWidth / 2,
        .texHeight = inHeight / 2,
        .texFormat = DRM_FORMAT_R8,
        .texCrop = uvCrop,
        .fboId = 0,
        .fboOffset = outWidth * outHeight * 5 / 4,
        .fboWidth = outWidth / 2,
        .fboHeight = outHeight / 2,
        .fboFormat = DRM_FORMAT_R8,
        .fboCrop = uvDst
    };
    RenderData uvData = {
        .texId = 0,
        .texOffset = inWidth * inHeight,
        .texWidth = inWidth / 2,
        .texHeight = inHeight / 2,
        .texFormat = DRM_FORMAT_GR88,
        .texCrop = uvCrop,
        .fboId = 0,
        .fboOffset = outWidth * outHeight,
        .fboWidth = outWidth / 2,
        .fboHeight = outHeight / 2,
        .fboFormat = DRM_FORMAT_GR88,
        .fboCrop = uvDst
    };

    unsigned int num = 0;
    mGpuDatas.clear();
    mCpuDatas.clear();
    /* (1)Set texture and fbo for each channel.
     *    One Channel is reponsible to one texture and one fbo
     */
    if (channelMask & COLOR_CHANNEL_Y) {
        if ((yData.texWidth & 63) == 0) {
            if (setTexFbo(fdIn, fdOut, yData) < 0) {
                AWLOG("setTexFbo y failed\n");
                return -1;
            } else {
                yData.texId = mTex[num].id;
                yData.fboId = mFbo[num].id;
                num++;
                mGpuDatas.push_back(yData);
            }
        } else {
            AWLOG("use CPU render y\n");
            mCpuDatas.push_back(yData);
        }
    }

    if (channelMask & COLOR_CHANNEL_U) {
        if ((uData.texWidth & 63) == 0) {
            if (setTexFbo(fdIn, fdOut, uData) < 0) {
                AWLOG("setTexFbo u failed\n");
                return -1;
            } else {
                uData.texId = mTex[num].id;
                uData.fboId = mFbo[num].id;
                num++;
                mGpuDatas.push_back(uData);
            }
        } else {
            AWLOG("use CPU render u\n");
            mCpuDatas.push_back(uData);
        }
    }

    if (channelMask & COLOR_CHANNEL_V) {
        if ((vData.texWidth & 63) == 0) {
            if (setTexFbo(fdIn, fdOut, vData) < 0) {
                AWLOG("setTexFbo v failed\n");
                return -1;
            } else {
                vData.texId = mTex[num].id;
                vData.fboId = mFbo[num].id;
                num++;
                mGpuDatas.push_back(vData);
            }
        } else {
            AWLOG("use CPU render v\n");
            mCpuDatas.push_back(vData);
        }
    }

    if (channelMask & COLOR_CHANNEL_UV) {
        if ((uvData.texWidth & 63) == 0) {
            if (setTexFbo(fdIn, fdOut, uvData) < 0) {
                AWLOG("setTexFbo uv failed\n");
                return -1;
            } else {
                uvData.texId = mTex[num].id;
                uvData.fboId = mFbo[num].id;
                num++;
                mGpuDatas.push_back(uvData);
            }
        } else {
            AWLOG("use CPU render uv\n");
            mCpuDatas.push_back(uvData);
        }
    }

    /*(2)Do render pass for each channel*/
    for (const auto &data : mGpuDatas) {
        if (plannerYUVChannelRenderPass(data) < 0) {
            AWLOG("plannerYUVChannelRenderPass %d failed\n", data.texOffset);
            return -1;
        }
    }

    /*(3)Flush to render and wait for finishment*/
    glFlush(); //must flush or rendering can't be started
    glFinish();

    if (!mCpuDatas.empty()) {
        int inSize = (inWidth * inHeight * 3) >> 1;
        int outSize = (outWidth * outHeight * 3) >> 1;
        unsigned char* inBuf = (unsigned char*) map_dmabuf(fdIn, inSize);
        unsigned char* outBuf = (unsigned char*) map_dmabuf(fdOut, outSize);
        for (const auto &data : mCpuDatas) {
            AWLOG("cv::resize offset(%d %dx%d) (%d %d %d %d) -> offset(%d %dx%d) (%d %d %d %d)\n",
                  data.texOffset, data.texWidth, data.texHeight,
                  data.texCrop.left, data.texCrop.top, data.texCrop.right, data.texCrop.bottom,
                  data.fboOffset, data.fboWidth, data.fboHeight,
                  data.fboCrop.left, data.fboCrop.top, data.fboCrop.right, data.fboCrop.bottom);
            cv::Mat src(data.texHeight, data.texWidth, CV_8UC1, inBuf + data.texOffset);
            cv::Mat dst(data.fboHeight, data.fboWidth, CV_8UC1, outBuf + data.fboOffset);
            cv::Size newSize(data.fboWidth, data.fboHeight);
            if (data.texCrop.width() != data.texWidth || data.texCrop.height() != data.texHeight) {
                src = src(cv::Rect(data.texCrop.left, data.texCrop.top, data.texCrop.width(), data.texCrop.height()));
            }
            if (data.fboCrop.width() != data.fboWidth || data.fboCrop.height() != data.fboHeight) {
                dst = dst(cv::Rect(data.fboCrop.left, data.fboCrop.top, data.fboCrop.width(), data.fboCrop.height()));
            }
            cv::resize(src, dst, newSize, 0, 0, cv::INTER_CUBIC); // cv::INTER_LINEAR
        }
        unmap_dmabuf(inBuf, inSize);
        unmap_dmabuf(outBuf, outSize);
    }

    mGpuDatas.clear();
    mCpuDatas.clear();

    if (checkGlErrorState()) {
        AWLOG("glfinish error\n");
        return -1;
    }
    if (checkEglErrorState())
        return -1;

    for (const auto &tex : mTex) {
        destroyTexture(&tex);
    }
    mTex.clear();

    for (const auto &fbo : mFbo) {
        destroyFBO(&fbo);
    }
    mFbo.clear();


    return 0;
}

