#ifndef SLX_CORE_ANALYSIS_H
#define SLX_CORE_ANALYSIS_H

#include <cstddef>
#include <vector>

#include <opencv2/core.hpp>

#include "core/Error.h"

namespace slx {

struct DiffStats {
    std::size_t samples{};
    std::size_t changed{};
    double changed_ratio{};
    double mse{};
    double psnr{};
    unsigned max_abs_diff{};
};

struct ChiSquarePoint {
    double prefix_fraction{};
    std::size_t samples{};
    unsigned degrees_of_freedom{};
    double statistic{};
    double p_embedded{};
};

[[nodiscard]] double gamma_q(double a, double x) noexcept;
[[nodiscard]] double chi_square_survival(double statistic, unsigned degrees_of_freedom) noexcept;
[[nodiscard]] Result<DiffStats> compare_images(const cv::Mat& cover, const cv::Mat& stego);
[[nodiscard]] Result<std::vector<ChiSquarePoint>> chi_square_scan(const cv::Mat& image, unsigned steps);

}

#endif
