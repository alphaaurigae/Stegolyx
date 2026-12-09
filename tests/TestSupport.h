#ifndef SLX_TEST_SUPPORT_H
#define SLX_TEST_SUPPORT_H

#include <cstdint>
#include <exception>
#include <format>
#include <iostream>
#include <random>
#include <source_location>
#include <span>
#include <string>
#include <string_view>

#include <opencv2/core.hpp>

#include "core/Bytes.h"

namespace slxtest {

struct Runner {
    int failures{0};
    int checks{0};

    void expect(bool condition, std::string_view what, std::source_location where = std::source_location::current()) {
        ++checks;
        if (!condition) {
            ++failures;
            std::cerr << std::format("  FAIL {}:{}: {}\n", where.file_name(), where.line(), what);
        }
    }
};

using TestFn = void (*)(Runner&);

struct TestCase {
    std::string_view name;
    TestFn function;
};

inline int run_all(std::span<const TestCase> cases) {
    int failed_cases = 0;
    int total_checks = 0;
    for (const TestCase& test : cases) {
        Runner runner;
        std::cout << "[ RUN  ] " << test.name << '\n';
        try {
            test.function(runner);
        } catch (const std::exception& e) {
            ++runner.failures;
            std::cerr << "  EXCEPTION: " << e.what() << '\n';
        }
        total_checks += runner.checks;
        if (runner.failures != 0) ++failed_cases;
        std::cout << (runner.failures == 0 ? "[  OK  ] " : "[FAILED] ") << test.name << " (" << runner.checks << " checks)\n";
    }
    std::cout << std::format("{} test case(s), {} check(s), {} failed case(s)\n", cases.size(), total_checks, failed_cases);
    return failed_cases == 0 ? 0 : 1;
}

inline cv::Mat make_image(int rows, int cols, int channels, int depth, std::uint32_t seed) {
    cv::Mat image(rows, cols, CV_MAKETYPE(depth, channels));
    std::mt19937 rng{seed};
    const bool wide = depth == CV_16U;
    for (int y = 0; y < rows; ++y) {
        for (int x = 0; x < cols; ++x) {
            for (int c = 0; c < channels; ++c) {
                const bool noisy = x >= cols / 2;
                const int smooth = ((x * 3 + y * 2 + c * 40) % 200) + 20;
                const int noise = static_cast<int>(rng() % 64U);
                const int value = noisy ? (smooth + noise) % 256 : smooth;
                if (wide) {
                    image.ptr<std::uint16_t>(y)[x * channels + c] = static_cast<std::uint16_t>(value * 256 + static_cast<int>(rng() % 256U));
                } else {
                    image.ptr<std::uint8_t>(y)[x * channels + c] = static_cast<std::uint8_t>(value);
                }
            }
        }
    }
    if (channels == 4) {
        for (int y = 0; y < rows; ++y) {
            for (int x = 0; x < cols; ++x) {
                const bool transparent = y < rows / 4;
                if (wide) image.ptr<std::uint16_t>(y)[x * 4 + 3] = transparent ? 0 : 65535;
                else image.ptr<std::uint8_t>(y)[x * 4 + 3] = transparent ? 0 : 255;
            }
        }
    }
    return image;
}

inline slx::Bytes random_bytes(std::size_t count, std::uint32_t seed) {
    std::mt19937 rng{seed};
    slx::Bytes out(count);
    for (std::uint8_t& byte : out) byte = static_cast<std::uint8_t>(rng());
    return out;
}

inline bool identical(const cv::Mat& a, const cv::Mat& b) {
    return a.size() == b.size() && a.type() == b.type() && cv::norm(a, b, cv::NORM_INF) == 0.0;
}

}

#endif
