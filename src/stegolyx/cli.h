#ifndef SLX_CLI_H
#define SLX_CLI_H

#include <iosfwd>
#include <span>
#include <string_view>

namespace slx::cli {

[[nodiscard]] int run(std::span<const std::string_view> args, std::ostream& out, std::ostream& err);

}

#endif
