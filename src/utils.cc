#include <array>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unistd.h>
#include "include/utils.hpp"

#if __has_include(<nlohmann/json.hpp>)
#include <nlohmann/json.hpp>
#else
#error "nlohmann/json.hpp is required"
#endif

using json = nlohmann::json;
namespace fs = std::filesystem;

namespace j_utils {

struct Flag {
    std::string_view short_opt;
    std::string_view long_opt;
};

constexpr std::array<Flag, 4> flags{{
    {"-I", "--install"},
    {"-R", "--remove"},
    {"-L", "--list"},
    {"-U", "--update"},
}};

namespace {

fs::path packages_directory() {
    const fs::path current = fs::current_path();
    const fs::path local = current / "packages";
    if (fs::is_directory(local)) {
        return local;
    }

    const fs::path parent = current.parent_path() / "packages";
    if (fs::is_directory(parent)) {
        return parent;
    }
    return local;
}

bool matches_flag(std::string_view argument, std::size_t index) {
    return argument == flags[index].short_opt ||
           argument == flags[index].long_opt;
}

json load_json_file(const fs::path& path) {
    std::ifstream file(path);
    if (!file.is_open()) {
        throw std::runtime_error("Could not open " + path.string());
    }
    return json::parse(file);
}

std::string executable_path(const std::string& package_name) {
    const char* path_variable = std::getenv("PATH");
    if (path_variable != nullptr) {
        std::string paths(path_variable);
        std::size_t start = 0;
        while (start <= paths.size()) {
            const std::size_t separator = paths.find(':', start);
            std::string directory =
                paths.substr(start, separator == std::string::npos
                                       ? std::string::npos
                                       : separator - start);
            if (!directory.empty()) {
                fs::path candidate = fs::path(directory) / package_name;
                if (access(candidate.c_str(), X_OK) == 0 &&
                    fs::is_regular_file(candidate)) {
                    return fs::absolute(candidate).string();
                }
            }
            if (separator == std::string::npos) {
                break;
            }
            start = separator + 1;
        }
    }

    return {};
}

bool record_installed_package(const fs::path& directory,
                              const std::string& package_name,
                              const std::string& executable_name) {
    fs::path executable = fs::absolute(executable_name);
    fs::path installed_file = directory / "installed.json";

    json installed;
    if (fs::exists(installed_file)) {
        try {
            installed = load_json_file(installed_file);
            if (!installed.is_object()) {
                installed = json::object();
            }
        } catch (const std::exception&) {
            installed = json::object();
        }
    } else {
        installed = json::object();
    }

    installed.erase("_comment");
    installed[package_name] = {
        {"dir", executable.parent_path().string()},
        {"exec", executable.filename().string()},
    };

    fs::path temporary = installed_file;
    temporary += ".tmp";
    std::ofstream file(temporary);
    if (!file.is_open()) {
        std::cerr << "Error: Could not update " << installed_file << std::endl;
        return false;
    }
    file << installed.dump(4) << '\n';
    file.close();

    std::error_code error;
    fs::rename(temporary, installed_file, error);
    if (error) {
        fs::remove(temporary);
        std::cerr << "Error: Could not update " << installed_file << ": "
                  << error.message() << std::endl;
        return false;
    }
    return true;
}

bool install_package(const std::string& package_name) {
    try {
        const fs::path directory = packages_directory();
        const json index = load_json_file(directory / "index.json");

        if (!index.contains(package_name)) {
            std::cerr << "Error: Unknown package '" << package_name << "'"
                      << std::endl;
            return false;
        }

        const json& entry = index.at(package_name);
        if (entry.value("blacklisted", false)) {
            std::cerr << "Error: Package '" << package_name
                      << "' is blacklisted" << std::endl;
            return false;
        }

        if (!entry.contains("folder")) {
            throw std::runtime_error("Package index entry has no folder");
        }

        const fs::path package_file =
            directory / entry.at("folder").get<std::string>() /
            (package_name + ".json");
        const json package = load_json_file(package_file);
        const json& commands = package.at("command-sequence");

        for (const std::string command : commands) {
            if (std::system(command.c_str()) != 0) {
                std::cerr << "Error: Command failed: " << command << std::endl;
                return false;
            }
        }

        std::string executable =
            package.value("exec", package_name);
        std::string executable_path_found = executable_path(executable);
        if (executable_path_found.empty() && executable != package_name) {
            executable_path_found = executable_path(package_name);
        }

        if (executable_path_found.empty()) {
            std::cerr << "Error: Installed package '" << package_name
                      << "' has no executable named '" << executable << "'"
                      << std::endl;
            return false;
        }

        if (!record_installed_package(directory, package_name,
                                      executable_path_found)) {
            return false;
        }

        std::cout << "Installed " << package_name << " (" << executable_path_found
                  << ")" << std::endl;
        return true;
    } catch (const std::exception& error) {
        std::cerr << "Error: " << error.what() << std::endl;
        return false;
    }
}

void print_usage() {
    std::cerr
        << "Usage: j2c --install|-I <package>\n"
        << "       j2c --remove|-R <package>\n"
        << "       j2c --list|-L\n"
        << "       j2c --update|-U <package>" << std::endl;
}

} // namespace

int parseargs(int argc, char* argv[]) {
    if (argc < 2) {
        print_usage();
        return 1;
    }

    const std::string_view option = argv[1];
    if (matches_flag(option, 0)) {
        if (argc != 3) {
            print_usage();
            return 1;
        }
        return install_package(argv[2]) ? 0 : 1;
    }

    if (matches_flag(option, 1) || matches_flag(option, 3)) {
        std::cerr << "Error: Remove and update operations are not implemented"
                  << std::endl;
        return 1;
    }

    if (matches_flag(option, 2)) {
        if (argc != 2) {
            print_usage();
            return 1;
        }
        parsejson();
        return 0;
    }

    std::cerr << "Unknown option: " << option << std::endl;
    print_usage();
    return 1;
}

void parsejson() {
    try {
        const json index =
            load_json_file(packages_directory() / "index.json");
        for (const auto& [name, entry] : index.items()) {
            if (!entry.value("blacklisted", false)) {
                std::cout << name << std::endl;
            }
        }
    } catch (const std::exception& error) {
        std::cerr << "Error: " << error.what() << std::endl;
    }
}

} // namespace j_utils
