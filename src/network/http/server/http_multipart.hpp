#pragma once

#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

class UploadedFile;

struct MultipartData
{
    std::unordered_map<std::string, std::string> fields;
    std::unordered_map<std::string, std::vector<std::shared_ptr<UploadedFile>>> files;
};

MultipartData parseMultipart(const std::string &body, const std::string &contentType,
                             std::size_t maxFields = 64, std::size_t maxFiles = 8,
                             std::size_t maxFieldSize = 1024 * 1024);

