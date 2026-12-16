#include "kernel/disc.h"

#include <fstream>
#include <iostream>
#include <stdexcept>

namespace fs = std::filesystem;

void List(const kernel::Disc::Entry& directory, const std::string& prefix) {
    for (const auto& entry : directory.children) {
        const auto path = prefix + entry.name;
        if (entry.dir) {
            List(entry, path + '/');
        } else {
            std::cout << entry.offset << '\t' << entry.size << '\t' << path << '\n';
        }
    }
}

int main(int argc, char** argv) {
    if (argc != 2 && argc != 3) {
        std::cerr << "Usage: crimson-disc ISO [destination-default.xbe]\n";
        return 2;
    }
    try {
        kernel::Disc disc;
        std::string error;
        if (!disc.Open(argv[1], error)) {
            throw std::runtime_error(error);
        }
        if (argc == 2) {
            List(*disc.Find(std::vector<std::string>{}), "");
            return 0;
        }

        std::vector<uint8_t> image;
        if (!disc.Load("default.xbe", image) || image.size() < 4 ||
            std::string_view(reinterpret_cast<const char*>(image.data()), 4) != "XBEH") {
            throw std::runtime_error("Cannot read a valid default.xbe from the disc");
        }
        const fs::path output = argv[2];
        std::ofstream file(output, std::ios::binary | std::ios::noreplace);
        if (!file) {
            throw std::runtime_error("Cannot create destination (it must not already exist)");
        }
        file.write(reinterpret_cast<const char*>(image.data()), image.size());
        file.close();
        if (!file) {
            fs::remove(output);
            throw std::runtime_error("Failed to write the extracted XBE");
        }
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
