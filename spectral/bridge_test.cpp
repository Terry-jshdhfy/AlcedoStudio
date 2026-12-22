#include "render_transfer.hpp"
#include <cstring>
struct HostTexture { std::vector<float> pixels; };
struct HostBackend {
    void DownloadTexture2D(const HostTexture& t,std::span<std::byte> out,int&) { if(out.size()!=t.pixels.size()*sizeof(float)) throw std::runtime_error("size"); std::memcpy(out.data(),t.pixels.data(),out.size()); }
    void UploadTexture2D(HostTexture& t,std::span<const std::byte> in,int&) { t.pixels.resize(in.size()/sizeof(float)); std::memcpy(t.pixels.data(),in.data(),in.size()); }
};
#include <iostream>
int main(int argc,char** argv) {
    if(argc!=2) return 2;
    try {
        alcedo::spectral::Engine engine(argv[1]);
        std::vector<float> pixels(16*16*4);
        for(size_t i=0;i<256;++i) {
            float v=float((std::log2(.02+i*.002)+9.72)/17.52);
            pixels[i*4]=pixels[i*4+1]=pixels[i*4+2]=v;
            pixels[i*4+3]=.75f;
        }
        alcedo::spectral::Params p;
        auto a=engine.render(pixels,16,16,p);
        p.print_ev=1;
        auto b=engine.render(pixels,16,16,p);
        if(a.rgba.size()!=pixels.size() || a.rgba==b.rgba) return 3;
        for(size_t i=0;i<256;++i) if(a.rgba[4*i+3]!=.75f) return 4;
        try { engine.render(pixels,15,16,p); return 5; } catch(const std::invalid_argument&) {}
        using namespace alcedo::spectral;
        if(std::abs(encode_display(.18f,OutputCurve::Srgb)-.461356f)>1e-5f) return 6;
        if(std::abs(encode_display(.18f,OutputCurve::Gamma22)-.458656f)>1e-5f) return 7;
        HostBackend backend; HostTexture src{pixels}, dst; int ctx=0;
        render_transfer(backend,src,dst,ctx,engine,p,OutputCurve::Srgb,16,16);
        if(dst.pixels.size()!=b.rgba.size()) return 8;
        for(size_t i=0;i<dst.pixels.size();++i) {
            float expected=i%4==3?b.rgba[i]:encode_display(b.rgba[i],OutputCurve::Srgb);
            if(std::abs(dst.pixels[i]-expected)>1e-5f) return 9;
        }
        return 0;
    } catch(const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }
}
