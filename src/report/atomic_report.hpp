#pragma once

#include <filesystem>
#include <string_view>

namespace memguard::report {

bool write_report_atomically(const std::filesystem::path& destination, std::string_view contents);

} // namespace memguard::report
