// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "adapter.hpp"
#include <spektralab/spk_engine.h>
#include <cstdint>
#include <limits>
#include <memory>
#include <span>
#include <vector>
namespace alcedo::spectral {
struct Frame {
    uint32_t width{}, height{};
    std::vector<float> rgba;
};
class Engine {
    using Handle = std::unique_ptr<spk_engine, decltype(&spk_engine_destroy)>;
    Handle engine_;
    static std::runtime_error error(spk_engine* e) {
        const char* s=spk_last_error(e);
        return std::runtime_error(s ? s : "spectral engine failure");
    }
public:
    explicit Engine(const char* resources):engine_(spk_engine_create(resources,nullptr),spk_engine_destroy) {
        if(!engine_) throw error(nullptr);
    }
    void trim_idle() { spk_trim_pool(engine_.get(), 0); }
    // Caller synchronizes GPU readback before calling; one caller per engine.
    Frame render(std::span<const float> acescc_rgba,uint32_t w,uint32_t h,const Params& p) {
        const uint64_t n=uint64_t(w)*h;
        if(!w || !h || n>std::numeric_limits<size_t>::max()/4 || acescc_rgba.size()!=n*4)
            throw std::invalid_argument("invalid spectral frame");
        auto json=engine_params(p);
        std::vector<float> rgb;
        rgb.reserve(size_t(n)*3);
        for(size_t i=0;i<size_t(n);++i) {
            auto v=input_rgb({acescc_rgba[4*i],acescc_rgba[4*i+1],acescc_rgba[4*i+2]});
            rgb.insert(rgb.end(),v.begin(),v.end());
        }
        spk_image image{rgb.data(),w,h,3};
        char* reply=nullptr;
        std::unique_ptr<spk_session,decltype(&spk_session_release)> session(
            spk_open(engine_.get(),&image,json.c_str(),&reply),spk_session_release);
        std::unique_ptr<char,decltype(&spk_string_free)> owned(reply,spk_string_free);
        if(!session) throw error(engine_.get());
        std::vector<float>().swap(rgb);
        struct Result { spk_result value{}; ~Result(){spk_result_free(&value);} } result;
        if(spk_render(session.get(),"full",&result.value)!=SPK_OK) throw error(engine_.get());
        const auto& v=result.value;
        if(!v.rgba16 || v.width!=w || v.height!=h || v.row_stride_px<w ||
           uint64_t(v.row_stride_px)*h>std::numeric_limits<size_t>::max()/4)
            throw std::runtime_error("unexpected spectral output layout");
        Frame out{w,h,std::vector<float>(size_t(n)*4)};
        for(size_t y=0;y<h;++y) for(size_t x=0;x<w;++x) {
            const size_t src=(y*v.row_stride_px+x)*4,dst=(y*w+x)*4;
            for(size_t k=0;k<3;++k) out.rgba[dst+k]=v.rgba16[src+k]/65535.0f;
            out.rgba[dst+3]=acescc_rgba[dst+3];
        }
        return out; // linear Rec.709, not yet display encoded
    }
};
}
