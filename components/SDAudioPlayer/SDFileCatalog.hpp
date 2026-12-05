#pragma once
#include <string>
#include <vector>
namespace sd_catalog {
struct Folder { std::string path; std::vector<std::string> files; };
std::vector<Folder> scan(const std::string &root);
std::string name(const std::string &path);
std::string extension(const std::string &path);
}
