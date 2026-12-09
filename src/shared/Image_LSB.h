#ifndef IMAGE_LSB_H
#define IMAGE_LSB_H


// mockup ... move along.


#include <algorithm>
#include <cstddef>
#include <cstdint>

#include <opencv2/core.hpp>
#include <opencv2/imgproc.hpp>

#include "core/Carrier.h"

namespace legacy::image_lsb {

inline slx::Result<cv::Mat> prepareForeground(const cv::Mat &fg_img, const cv::Size &size, int channels) {
    if (fg_img.empty()) return slx::fail(slx::Errc::Image, "Cannot open foreground image!");

    cv::Mat converted;
    if (fg_img.depth() == CV_16U) {
        fg_img.convertTo(converted, CV_MAKETYPE(CV_8U, fg_img.channels()), 1.0 / 257.0);
    } else if (fg_img.depth() == CV_8U) {
        converted = fg_img;
    } else {
        return slx::fail(slx::Errc::Unsupported, "foreground image must be 8-bit or 16-bit");
    }

    cv::Mat shaped;
    const int source = converted.channels();
    if (source == 4) {
        cv::cvtColor(converted, shaped, channels == 1 ? cv::COLOR_BGRA2GRAY : cv::COLOR_BGRA2BGR);
    } else if (source == 3) {
        if (channels == 1) cv::cvtColor(converted, shaped, cv::COLOR_BGR2GRAY);
        else shaped = converted;
    } else if (source == 1) {
        if (channels == 1) shaped = converted;
        else cv::cvtColor(converted, shaped, cv::COLOR_GRAY2BGR);
    } else {
        return slx::fail(slx::Errc::Unsupported, "unsupported foreground channel count");
    }

    cv::Mat resized_fg_img;
    if (shaped.size() != size) {
        cv::resize(shaped, resized_fg_img, size, 0.0, 0.0, shaped.size().area() > size.area() ? cv::INTER_AREA : cv::INTER_LINEAR);
    } else {
        resized_fg_img = shaped.clone();
    }
    return resized_fg_img;
}

inline slx::Result<void> embedImageLSB(cv::Mat &bg_img, const cv::Mat &fg_img) {
    auto carrier = slx::wrap_carrier(bg_img, slx::ChannelOrder::Native);
    if (!carrier) return std::unexpected{std::move(carrier.error())};

    const int colorChannels = std::min(bg_img.channels(), 3);
    auto resized_fg_img = prepareForeground(fg_img, bg_img.size(), colorChannels);
    if (!resized_fg_img) return std::unexpected{std::move(resized_fg_img.error())};

    const std::size_t channels = carrier->channels();
    for (int row = 0; row < bg_img.rows; row++) {
        const std::uint8_t *fg_row = resized_fg_img->ptr<std::uint8_t>(row);
        for (int col = 0; col < bg_img.cols; col++) {
            const std::size_t pixel = static_cast<std::size_t>(row) * carrier->cols() + static_cast<std::size_t>(col);
            for (int c = 0; c < colorChannels; c++) {
                const std::uint32_t bit = fg_row[static_cast<std::size_t>(col) * static_cast<std::size_t>(colorChannels) + static_cast<std::size_t>(c)] >> 7U;
                // Clear the LSB of the background
                carrier->set_low(pixel * channels + static_cast<std::size_t>(c), 1, bit);
            }
        }
    }
    return {};
}

inline slx::Result<cv::Mat> extractImageLSB(const cv::Mat &img) {
    auto carrier = slx::wrap_carrier(img, slx::ChannelOrder::Native);
    if (!carrier) return std::unexpected{std::move(carrier.error())};

    const int colorChannels = std::min(img.channels(), 3);
    cv::Mat hidden_img = cv::Mat::zeros(img.size(), CV_MAKETYPE(CV_8U, colorChannels));
    const std::size_t channels = carrier->channels();

    for (int row = 0; row < img.rows; row++) {
        std::uint8_t *hidden_row = hidden_img.ptr<std::uint8_t>(row);
        for (int col = 0; col < img.cols; col++) {
            const std::size_t pixel = static_cast<std::size_t>(row) * carrier->cols() + static_cast<std::size_t>(col);
            for (int c = 0; c < colorChannels; c++) {
                const std::uint32_t bit = carrier->low(pixel * channels + static_cast<std::size_t>(c), 1);
                hidden_row[static_cast<std::size_t>(col) * static_cast<std::size_t>(colorChannels) + static_cast<std::size_t>(c)] =
                    static_cast<std::uint8_t>(bit * 255U);
            }
        }
    }

    return hidden_img;
}

}

#endif
