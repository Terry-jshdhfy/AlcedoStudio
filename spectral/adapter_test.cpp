#include "adapter.hpp"
#include <fstream>
#include <iostream>
#include <vector>
int main(int argc,char** argv) {
    using namespace alcedo::spectral;
    if(argc!=2) return 2;
    auto encode=[](double v){return float((std::log2(v)+9.72)/17.52);};
    auto neutral=input_rgb({encode(.18),encode(.18),encode(.18)});
    for(float v:neutral) if(std::abs(v-.18)>0.0001) return 3;
    Params p;
    p.film_ev=1; p.print_ev=-1;
    auto json=engine_params(p);
    if(json.find("\"print_exposure\":0.5")==std::string::npos) return 4;
    try { p.film_ev=9; (void)engine_params(p); return 5; } catch(const std::invalid_argument&) {}
    std::ofstream out(std::string(argv[1])+"/params.json"); out<<json; out.close();
    std::ofstream pixels(std::string(argv[1])+"/input.f32",std::ios::binary);
    for(int i=0;i<6;++i) {
        auto rgb=input_rgb({encode(.03+i*.12),encode(.04+i*.10),encode(.05+i*.08)});
        pixels.write(reinterpret_cast<const char*>(rgb.data()),12);
    }
    return out && pixels ? 0 : 6;
}
