#include <cstddef>
#include <iostream>
#include <string_view>
#include <vector>

#include "cli.h"

int main(int argc, char** argv) {
    const std::span<char*> raw{argv, static_cast<std::size_t>(argc)};
    std::vector<std::string_view> args;
    args.reserve(raw.size());
    for (char* argument : raw.subspan(raw.empty() ? 0U : 1U)) args.emplace_back(argument);
    return slx::cli::run(args, std::cout, std::cerr);
}
