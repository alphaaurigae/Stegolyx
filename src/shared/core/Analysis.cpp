#include "core/Analysis.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

#include "core/Carrier.h"

namespace slx {

namespace {

constexpr int max_iterations = 5000;
constexpr double epsilon = 1e-15;
constexpr double tiny = 1e-300;

double log_gamma(double z) noexcept {
    constexpr std::array<double, 9> coefficients{0.99999999999980993,  676.5203681218851,     -1259.1392167224028,
                                                 771.32342877765313,   -176.61502916214059,   12.507343278686905,
                                                 -0.13857109526572012, 9.9843695780195716e-6, 1.5056327351493116e-7};
    constexpr double lanczos_g = 7.0;
    constexpr double half_log_two_pi = 0.91893853320467274178;
    double shift = 0.0;
    while (z < 0.5) {
        shift -= std::log(z);
        z += 1.0;
    }
    z -= 1.0;
    double sum = coefficients[0];
    for (std::size_t i = 1; i < coefficients.size(); ++i) sum += coefficients[i] / (z + static_cast<double>(i));
    const double t = z + lanczos_g + 0.5;
    return (half_log_two_pi + ((z + 0.5) * std::log(t)) - t + std::log(sum)) + shift;
}

double gamma_series(double a, double x) noexcept {
    double term = 1.0 / a;
    double sum = term;
    double ap = a;
    for (int n = 0; n < max_iterations; ++n) {
        ap += 1.0;
        term *= x / ap;
        sum += term;
        if (std::fabs(term) < std::fabs(sum) * epsilon) break;
    }
    return sum * std::exp((-x + (a * std::log(x))) - log_gamma(a));
}

double gamma_continued_fraction(double a, double x) noexcept {
    double b = x + 1.0 - a;
    double c = 1.0 / tiny;
    double d = 1.0 / b;
    double h = d;
    for (int i = 1; i <= max_iterations; ++i) {
        const double an = -static_cast<double>(i) * (static_cast<double>(i) - a);
        b += 2.0;
        d = an * d + b;
        if (std::fabs(d) < tiny) d = tiny;
        c = b + an / c;
        if (std::fabs(c) < tiny) c = tiny;
        d = 1.0 / d;
        const double delta = d * c;
        h *= delta;
        if (std::fabs(delta - 1.0) < epsilon) break;
    }
    return std::exp((-x + (a * std::log(x))) - log_gamma(a)) * h;
}

}

double gamma_q(double a, double x) noexcept {
    if (!(a > 0.0) || x < 0.0) return std::numeric_limits<double>::quiet_NaN();
    if (x == 0.0) return 1.0;
    if (x < a + 1.0) return 1.0 - gamma_series(a, x);
    return gamma_continued_fraction(a, x);
}

double chi_square_survival(double statistic, unsigned degrees_of_freedom) noexcept {
    if (degrees_of_freedom == 0) return std::numeric_limits<double>::quiet_NaN();
    return gamma_q(static_cast<double>(degrees_of_freedom) / 2.0, statistic / 2.0);
}

Result<DiffStats> compare_images(const cv::Mat& cover, const cv::Mat& stego) {
    auto a = wrap_carrier(cover, ChannelOrder::Native);
    if (!a) return std::unexpected{std::move(a.error())};
    auto b = wrap_carrier(stego, ChannelOrder::Native);
    if (!b) return std::unexpected{std::move(b.error())};
    if (cover.rows != stego.rows || cover.cols != stego.cols || cover.type() != stego.type()) {
        return fail(Errc::Argument, "cover and stego images differ in size, depth or channel count");
    }

    DiffStats stats;
    stats.samples = a->samples();
    double squared = 0.0;
    for (std::size_t s = 0; s < stats.samples; ++s) {
        const std::int64_t delta = static_cast<std::int64_t>(a->value(s)) - static_cast<std::int64_t>(b->value(s));
        if (delta != 0) ++stats.changed;
        squared += static_cast<double>(delta * delta);
        stats.max_abs_diff = std::max(stats.max_abs_diff, static_cast<unsigned>(delta < 0 ? -delta : delta));
    }
    stats.changed_ratio = static_cast<double>(stats.changed) / static_cast<double>(stats.samples);
    stats.mse = squared / static_cast<double>(stats.samples);
    const double peak = a->depth_bits() == 8U ? 255.0 : 65535.0;
    stats.psnr = stats.mse == 0.0 ? std::numeric_limits<double>::infinity() : 10.0 * std::log10(peak * peak / stats.mse);
    return stats;
}

Result<std::vector<ChiSquarePoint>> chi_square_scan(const cv::Mat& image, unsigned steps) {
    auto carrier = wrap_carrier(image, ChannelOrder::Native);
    if (!carrier) return std::unexpected{std::move(carrier.error())};
    if (steps == 0) return fail(Errc::Argument, "steps must be positive");

    const std::size_t bins = std::size_t{1} << carrier->depth_bits();
    std::vector<std::uint64_t> histogram(bins, 0);
    std::vector<ChiSquarePoint> points;
    points.reserve(steps);

    std::size_t cursor = 0;
    for (unsigned step = 1; step <= steps; ++step) {
        const std::size_t end = step == steps ? carrier->samples() : carrier->samples() / steps * step;
        for (; cursor < end; ++cursor) ++histogram[carrier->value(cursor)];

        double statistic = 0.0;
        unsigned pairs = 0;
        for (std::size_t v = 0; v + 1 < bins; v += 2) {
            const auto sum = static_cast<double>(histogram[v] + histogram[v + 1]);
            if (sum < 5.0) continue;
            const double expected = sum / 2.0;
            const double d = static_cast<double>(histogram[v]) - expected;
            statistic += d * d / expected;
            ++pairs;
        }

        ChiSquarePoint point;
        point.prefix_fraction = static_cast<double>(end) / static_cast<double>(carrier->samples());
        point.samples = end;
        point.degrees_of_freedom = pairs > 1 ? pairs - 1 : 0;
        point.statistic = statistic;
        point.p_embedded = chi_square_survival(statistic, point.degrees_of_freedom);
        points.push_back(point);
    }
    return points;
}

}
