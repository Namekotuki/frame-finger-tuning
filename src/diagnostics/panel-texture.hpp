#pragma once
#define GL_GLEXT_PROTOTYPES
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GL/gl.h>
#include <cairo.h>
#include <openvr.h>
#include <cstring>
#include <vector>
#include "../correction/live-meters.hpp"
#include <algorithm>
#include <cmath>

class PanelTexture {
    EGLDisplay display_=EGL_NO_DISPLAY;
    EGLContext context_=EGL_NO_CONTEXT;
    EGLSurface surface_=EGL_NO_SURFACE;
    GLuint texture_=0;
    int width_,height_;
    std::vector<unsigned char> pixels_;
public:
    PanelTexture(int width,int height):width_(width),height_(height),pixels_(width*height*4){}
    ~PanelTexture(){
        if(texture_)glDeleteTextures(1,&texture_);
        if(display_==EGL_NO_DISPLAY)return;
        eglMakeCurrent(display_,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT);
        if(surface_!=EGL_NO_SURFACE)eglDestroySurface(display_,surface_);
        if(context_!=EGL_NO_CONTEXT)eglDestroyContext(display_,context_);
        eglTerminate(display_);
    }
    bool initialize(){
        auto getPlatform=reinterpret_cast<PFNEGLGETPLATFORMDISPLAYEXTPROC>(eglGetProcAddress("eglGetPlatformDisplayEXT"));
        if(getPlatform)display_=getPlatform(EGL_PLATFORM_SURFACELESS_MESA,EGL_DEFAULT_DISPLAY,nullptr);
        if(display_==EGL_NO_DISPLAY||!eglInitialize(display_,nullptr,nullptr)){
            display_=eglGetDisplay(EGL_DEFAULT_DISPLAY);
            if(display_==EGL_NO_DISPLAY||!eglInitialize(display_,nullptr,nullptr))return false;
        }
        if(!eglBindAPI(EGL_OPENGL_API))return false;
        EGLConfig config{};
        EGLint count=0;
        const EGLint attrs[]{EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,EGL_RENDERABLE_TYPE,EGL_OPENGL_BIT,EGL_NONE};
        if(!eglChooseConfig(display_,attrs,&config,1,&count)||!count)return false;
        const EGLint size[]{EGL_WIDTH,1,EGL_HEIGHT,1,EGL_NONE};
        surface_=eglCreatePbufferSurface(display_,config,size);
        context_=eglCreateContext(display_,config,EGL_NO_CONTEXT,nullptr);
        if(surface_==EGL_NO_SURFACE||context_==EGL_NO_CONTEXT||
           !eglMakeCurrent(display_,surface_,surface_,context_))return false;
        glGenTextures(1,&texture_);
        glBindTexture(GL_TEXTURE_2D,texture_);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,width_,height_,0,GL_BGRA,GL_UNSIGNED_BYTE,nullptr);
        return texture_&&glGetError()==GL_NO_ERROR;
    }
    // Partial uploads repaint only the live-meter areas; the rest of the
    // surface (buttons, labels) is unchanged since the last full frame.
    // Page: 0 quick, 1 detail, 2 separation, 3 general (no live meters).
    // Meter rects are unscrolled content coordinates; they are shifted
    // by the current scroll offset and clipped to the page viewport so
    // a partial frame never paints over the fixed header or toast.
    bool update(cairo_surface_t* frame,bool metersOnly=false,int page=0,double scrollY=0){
        cairo_surface_flush(frame);
        const auto* source=cairo_image_surface_get_data(frame);
        const auto stride=cairo_image_surface_get_stride(frame);
        glBindTexture(GL_TEXTURE_2D,texture_);
        auto upload=[&](int x,int y,int w,int h){
            for(int row=0;row<h;++row)
                std::memcpy(pixels_.data()+(h-1-row)*w*4,source+(y+row)*stride+x*4,w*4);
            glTexSubImage2D(GL_TEXTURE_2D,0,x,height_-y-h,w,h,GL_BGRA,GL_UNSIGNED_BYTE,pixels_.data());
        };
        if(metersOnly&&width_==1200&&height_==1170){
            // Viewport per page (guide::scrollViews, duplicated here to
            // keep this header free of the drawing helpers).
            static constexpr double viewY[4]={176,356,332,140};
            static constexpr double viewH[4]={816,732,756,948};
            auto uploadContent=[&](double x,double y,double w,double h){
                double top=y-scrollY,bottom=top+h;
                top=std::max(top,viewY[page]);bottom=std::min(bottom,viewY[page]+viewH[page]);
                if(bottom>top)upload(int(x),int(std::floor(top)),int(w),
                                     int(std::ceil(bottom)-std::floor(top)));
            };
            if(page==0)uploadContent(24,184,1152,392);    // quick meter cards
            else if(page==2)uploadContent(24,668,1152,104); // separation meters
            else if(page==1)uploadContent(24,356,1152,1120); // detail cards
            // General tab has no live meters: nothing to upload.
        }else upload(0,0,width_,height_);
        glFlush();
        return glGetError()==GL_NO_ERROR;
    }
    vr::EVROverlayError submit(vr::IVROverlay& overlay,vr::VROverlayHandle_t panel)const{
        const vr::Texture_t frame{reinterpret_cast<void*>(static_cast<uintptr_t>(texture_)),
                                  vr::TextureType_OpenGL,vr::ColorSpace_Gamma};
        return overlay.SetOverlayTexture(panel,&frame);
    }
};
