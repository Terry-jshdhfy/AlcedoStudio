#include "engine_bridge.hpp"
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
        return 0;
    } catch(const std::exception& e) { std::cerr<<e.what()<<'\n'; return 1; }
}
