#pragma once

namespace memguard::cli {

// Launches a child that explicitly imports the memguard shared library.
[[nodiscard]] int run_command(int argc, char** argv);

} // namespace memguard::cli
