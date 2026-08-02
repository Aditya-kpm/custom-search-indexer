#include "e7470.h"
#include <iostream>
#include <string>
#pragma comment(lib, "onnxruntime.lib")

#include "indexer.h"
#include "search.h"

// Unity build includes
#include "indexer.cpp"
#include "search.cpp"

void print_usage() {
    std::cout << "Usage:\n";
    std::cout << "  offline_search index [--out dir] <folder1> [folder2...]\n";
    std::cout << "  offline_search search \"<query>\"\n";
}

int main(int argc, char** argv) {
    if (argc < 3) {
        print_usage();
        return 1;
    }

    std::string command = argv[1];

    if (command == "index") {
        std::string out_dir = "";
        std::vector<std::string> paths;
        for (int i = 2; i < argc; ++i) {
            std::string arg = argv[i];
            if (arg == "--out" && i + 1 < argc) {
                out_dir = argv[i + 1];
                i++;
            } else {
                paths.push_back(arg);
            }
        }
        if (paths.empty()) {
            std::cerr << "Usage: main index [--out dir] <folder1>\n";
            return 1;
        }
        return index_folders(out_dir, paths);
    } else if (command == "search") {
        if (argc < 3) {
            std::cerr << "Usage: main search \"<query>\" [--indices dir1 dir2 ...]\n";
            return 1;
        }
        std::string query = argv[2];
        std::vector<std::string> index_dirs;
        for (int i = 3; i < argc; ++i) {
            std::string arg = argv[i];
            if (arg == "--indices") {
                for (int j = i + 1; j < argc; ++j) {
                    index_dirs.push_back(argv[j]);
                }
                break;
            }
        }
        return search_query(query, index_dirs);
    } else {
        std::cout << "Unknown command: " << command << "\n";
        print_usage();
        return 1;
    }
}
