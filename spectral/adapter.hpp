// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <array>
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string>
#include <string_view>
#include <sstream>
#include <locale>
namespace alcedo::spectral {
struct Params {
    std::string film = "kodak_portra_400";
    std::string paper = "kodak_portra_endura";
    double film_ev = 0, print_ev = 0;
};
inline bool valid_id(std::string_view s) {
    if (s.empty() || s.size() > 128) return false;
    for (char c : s) if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')) return false;
    return true;
}
inline std::string engine_params(const Params& p) {
    if (!valid_id(p.film) || !valid_id(p.paper) || !std::isfinite(p.film_ev) ||
        !std::isfinite(p.print_ev) || std::abs(p.film_ev)>4 || std::abs(p.print_ev)>4)
        throw std::invalid_argument("invalid spectral parameters");
    std::ostringstream s;
    s.imbue(std::locale::classic());
    s.precision(17);
    s << "{\"film_stock\":\"" << p.film << "\",\"print_stock\":\"" << p.paper
      << "\",\"exposure_compensation_ev\":" << p.film_ev
      << ",\"print_exposure\":" << std::exp2(p.print_ev)
      << ",\"input_color_space\":\"ProPhoto RGB\",\"input_cctf_decoding\":false"
      << ",\"output_color_space\":\"sRGB\",\"output_cctf_encoding\":false"
      << ",\"auto_exposure\":false,\"grain_active\":false,\"halation_active\":false,\"glare_active\":false}";
    return s.str();
}
inline double decode_acescc(double x) {
    if (!std::isfinite(x)) throw std::invalid_argument("nonfinite ACEScc");
    return x < (-15.0+9.72)/17.52 ? (std::exp2(x*17.52-9.72)-std::exp2(-16.0))*2.0 : std::exp2(x*17.52-9.72);
}
// AP1 D60 -> XYZ -> Bradford D50 -> linear ProPhoto. No clipping or display curve.
inline std::array<float,3> input_rgb(std::array<float,3> cc) {
    const double r=decode_acescc(cc[0]), g=decode_acescc(cc[1]), b=decode_acescc(cc[2]);
    return {float(.85616332*r+.02941213*g+.11453180*b),
            float(.05326669*r+.93161502*g+.01507491*b),
            float(-.00732571*r+.01211375*g+.99508424*b)};
}
// Engine output is requested in linear sRGB (Rec.709 primaries).
enum class OutputCurve { Srgb, Gamma22 };
inline float encode_display(float x, OutputCurve curve) {
    if (!std::isfinite(x)) throw std::invalid_argument("nonfinite display sample");
    x = std::clamp(x, 0.0f, 1.0f);
    if (curve == OutputCurve::Gamma22) return std::pow(x, 1.0f/2.2f);
    if (curve != OutputCurve::Srgb) throw std::invalid_argument("unsupported display curve");
    return x <= .0031308f ? 12.92f*x : 1.055f*std::pow(x,1.0f/2.4f)-.055f;
}
}
